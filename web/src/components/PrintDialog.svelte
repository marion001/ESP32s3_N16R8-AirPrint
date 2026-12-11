<script lang="ts">
  import { onDestroy } from 'svelte';
  import Printer from '@lucide/svelte/icons/printer';
  import ChevronLeft from '@lucide/svelte/icons/chevron-left';
  import ChevronRight from '@lucide/svelte/icons/chevron-right';
  import Minus from '@lucide/svelte/icons/minus';
  import Plus from '@lucide/svelte/icons/plus';
  import LoaderCircle from '@lucide/svelte/icons/loader-circle';
  import RotateCcw from '@lucide/svelte/icons/rotate-ccw';
  import Modal from './Modal.svelte';
  import { device, inkSummary } from '../lib/device.svelte';
  import { fileSource, type StoredFile } from '../lib/files.svelte';
  import {
    defaultPaper,
    MM,
    PAPERS,
    parseRanges,
    place,
    placeInRect,
    printableArea,
    type Fit,
    type Orientation,
    type PaperId,
  } from '../lib/layout';
  import {
    applyToneToImageData,
    buildToneLut,
    nupSheets,
    nupSlotRect,
    selectPages,
    type MarginMode,
    type NupCount,
    type PageSubset,
  } from '../lib/print-options';
  import { batchPrintPlan, renderJob, sendJob, type PrintOptions } from '../lib/print';
  import { whiteCanvas, type Source } from '../lib/source';
  import { toast } from '../lib/ui.svelte';

  let { file, onclose }: { file: StoredFile; onclose: () => void } = $props();

  const saved = (() => {
    try {
      return JSON.parse(localStorage.getItem('printSettings.v3') || localStorage.getItem('printSettings.v2') || '{}');
    } catch {
      return {};
    }
  })();

  let src = $state.raw<Source | null>(null);
  let loadError = $state('');
  let copies = $state(1);
  let range = $state('');
  let subset = $state<PageSubset>('all');
  let reverse = $state(false);
  let paper = $state<PaperId>(saved.paper in PAPERS ? saved.paper : defaultPaper());
  let orientation = $state<Orientation>('auto');
  // svelte-ignore state_referenced_locally
  let fit = $state<Fit>(file.source === 'scan' && file.dpi ? 'actual' : 'fit');
  let marginMode = $state<MarginMode>(saved.marginMode === 'wide' || saved.marginMode === 'narrow' ? saved.marginMode : 'normal');
  let nup = $state<NupCount>(1);
  let border = $state(false);
  let darkness = $state<number>(typeof saved.darkness === 'number' ? saved.darkness : 0);
  let contrast = $state<number>(typeof saved.contrast === 'number' ? saved.contrast : 0);
  let gray = $state<boolean>(true);

  const p = $derived(device.printer);
  const isCanon = $derived(/LBP\d{4}/i.test(p?.model || ''));
  let dpi = $state<300 | 600>(!device.printer || /LBP\d{4}|TSPL|ZPL|EPL2|CPCL|EZPL|Brother QL|ESC\/POS|ESC\/P|PCL3/i.test(device.printer.model) || saved.dpi === 300 ? 300 : 600);
  let sheetIdx = $state(0);
  let previewEl: HTMLDivElement;

  type Phase = 'setup' | 'render' | 'send' | 'finish';
  let phase = $state<Phase>('setup');
  let frac = $state(0);
  let detail = $state('');
  let abort: AbortController | null = null;
  let closed = false;

  $effect(() => {
    if (dpi === 300 && p && !isCanon && !p.resolutions?.includes(300)) dpi = 600;
  });

  const paperOptions = $derived(
    (Object.keys(PAPERS) as PaperId[]).filter((id) =>
      device.printer?.papers ? device.printer.papers.includes(PAPERS[id].pwg) : id === 'a4' || id === 'letter',
    ),
  );
  const standardPapers = $derived(paperOptions.filter((id) => PAPERS[id].group === 'standard'));
  const envelopePapers = $derived(paperOptions.filter((id) => PAPERS[id].group === 'envelope'));
  const thermalPapers = $derived(paperOptions.filter((id) => PAPERS[id].group === 'thermal'));

  $effect(() => {
    if (phase === 'setup' && paperOptions.length && !paperOptions.includes(paper)) paper = paperOptions[0] ?? defaultPaper();
  });

  // svelte-ignore state_referenced_locally
  fileSource(file).then(
    (s) => (src = s),
    (e) => (loadError = (e as Error).message),
  );

  const count = $derived(src?.pages.length ?? file.pages ?? 1);
  const parsedRange = $derived(parseRanges(range, count));
  const selected = $derived(parsedRange ? selectPages(parsedRange, subset, reverse) : null);
  const sheets = $derived(selected ? nupSheets(selected, nup) : []);
  const totalSheets = $derived(sheets.length * copies);

  const blocker = $derived.by(() => {
    if (!device.online) return 'Không kết nối được với mạch ESP32.';
    if (!p?.connected) return 'Chưa cắm máy in vào cổng USB.';
    if ((p.jobLimit ?? 1) > 1) {
      if ((p.jobCount ?? 0) >= (p.jobLimit ?? 1)) return 'Hàng đợi đã đầy. Hãy thử lại khi có lệnh hoàn tất.';
    } else if (p.state === 'processing') {
      return 'Máy in đang xử lý một lệnh khác.';
    }
    if (device.scan?.state === 'scanning') return 'Máy đang bận quét tài liệu.';
    return '';
  });

  $effect(() => {
    try {
      localStorage.setItem(
        'printSettings.v3',
        JSON.stringify({ paper, gray, marginMode, darkness, contrast, dpi: isCanon ? saved.dpi : dpi }),
      );
    } catch {
      /* private mode */
    }
  });

  $effect(() => {
    const maxIdx = Math.max(0, sheets.length - 1);
    if (sheetIdx > maxIdx) sheetIdx = maxIdx;
  });

  // Live preview of the current physical sheet (including N-up, borders, margins, and tone LUT)
  let previewToken = 0;
  $effect(() => {
    const s = src;
    const sheetPages = sheets[sheetIdx] ?? (count > 0 ? [0] : []);
    const opts = { paper, fit, orientation, marginMode, nup, border, darkness, contrast, gray, sheetPages };
    if (!s || !previewEl || !sheetPages.length) return;
    const token = ++previewToken;
    const P = PAPERS[opts.paper];
    const box = previewEl.getBoundingClientRect();
    const scale = Math.min((box.width || 300) / P.w, (box.height || 420) / P.h) * Math.min(2, devicePixelRatio || 1);
    const c = whiteCanvas(P.w * scale, P.h * scale);
    const area = printableArea(opts.paper, opts.marginMode);
    const gap = 4 * MM;

    (async () => {
      const ctx = c.getContext('2d', { willReadFrequently: true })!;
      for (let slot = 0; slot < opts.sheetPages.length; slot++) {
        const pageIndex = opts.sheetPages[slot];
        const ps = s.pages[pageIndex];
        if (!ps) continue;
        const rect = opts.nup > 1 ? nupSlotRect(slot, opts.nup, area, gap) : null;
        const pl = rect
          ? placeInRect(ps.w, ps.h, rect, opts.fit === 'actual' ? 'fit' : opts.fit, opts.orientation)
          : place(ps.w, ps.h, opts.paper, opts.fit, opts.orientation, opts.marginMode);

        ctx.save();
        if (rect) {
          ctx.beginPath();
          ctx.rect(rect.x * scale, rect.y * scale, rect.w * scale, rect.h * scale);
          ctx.clip();
        }
        await s.draw(c, pageIndex, pl.rot, pl.scale * scale, pl.x * scale, pl.y * scale);
        ctx.restore();
        if (token !== previewToken) return;

        if (opts.border) {
          const bx = (rect ? rect.x : pl.x) * scale;
          const by = (rect ? rect.y : pl.y) * scale;
          const bw = (rect ? rect.w : pl.w) * scale;
          const bh = (rect ? rect.h : pl.h) * scale;
          ctx.setTransform(1, 0, 0, 1, 0, 0);
          ctx.strokeStyle = 'rgba(24, 29, 27, 0.55)';
          ctx.lineWidth = Math.max(1, scale * 0.6);
          ctx.strokeRect(bx + 0.5, by + 0.5, bw - 1, bh - 1);
        }
      }

      if (token !== previewToken) return;
      const lut = buildToneLut(opts.darkness, opts.contrast);
      if (opts.gray) {
        ctx.setTransform(1, 0, 0, 1, 0, 0);
        ctx.globalCompositeOperation = 'saturation';
        ctx.fillStyle = '#000';
        ctx.fillRect(0, 0, c.width, c.height);
        ctx.globalCompositeOperation = 'source-over';
      }
      if (lut) {
        const img = ctx.getImageData(0, 0, c.width, c.height);
        applyToneToImageData(img.data, lut);
        ctx.putImageData(img, 0, 0);
      }
      c.className = 'sheet';
      previewEl.querySelector('canvas')?.remove();
      previewEl.prepend(c);
    })();
  });

  async function print() {
    if (!src || !selected?.length) return;
    // Batch by physical sheets (each batch up to 4 sheets = 4 * nup source pages)
    const sheetLimit = 4 * nup;
    const batches =
      nup === 1
        ? batchPrintPlan(selected, copies)
        : (() => {
            const out: { pages: number[]; copies: number }[] = [];
            for (let c = 0; c < copies; c++) {
              for (let i = 0; i < selected.length; i += sheetLimit) {
                out.push({ pages: selected.slice(i, i + sheetLimit), copies: 1 });
              }
            }
            return out;
          })();

    abort = new AbortController();
    const signal = abort.signal;
    const name = file.name;
    let lastResult = { jobId: 0, queued: false };
    try {
      for (let b = 0; b < batches.length; b++) {
        const batch = batches[b];
        const prefix = batches.length > 1 ? `Lô ${b + 1}/${batches.length} · ` : '';
        const o: PrintOptions = {
          paper,
          fit,
          orientation,
          pages: batch.pages,
          copies: batch.copies,
          gray,
          dpi,
          nup,
          border,
          marginMode,
          darkness,
          contrast,
        };
        phase = 'render';
        frac = 0;
        const doc = await renderJob(
          src,
          o,
          (done, total) => {
            frac = done / total;
            detail = `${prefix}Đang dựng tờ ${Math.min(total, Math.floor(done) + 1)} / ${total}`;
          },
          signal,
        );
        phase = 'send';
        frac = 0;
        detail = `${prefix}Đang gửi sang máy in…`;
        for (let attempt = 0; ; attempt++) {
          try {
            lastResult = await sendJob(
              doc,
              batches.length > 1 ? `${name} (${b + 1}/${batches.length})` : name,
              (f) => {
                frac = f;
                if (f >= 1) {
                  phase = 'finish';
                  detail = `${prefix}Đang hoàn tất trang cuối…`;
                }
              },
              signal,
            );
            break;
          } catch (e) {
            const msg = (e as Error).message || '';
            const busy = /busy|full/i.test(msg);
            if (!busy || batches.length === 1 || attempt >= 30 || signal.aborted) throw e;
            detail = `${prefix}Đang chờ máy in nhận lô tiếp theo…`;
            await new Promise((r, rej) => {
              const t = setTimeout(r, 2000);
              signal.addEventListener(
                'abort',
                () => {
                  clearTimeout(t);
                  rej(new DOMException('canceled', 'AbortError'));
                },
                { once: true },
              );
            });
          }
        }
      }
      if (lastResult.queued) toast(`Đã xếp hàng lệnh #${lastResult.jobId}: ${name}`, 'ok');
      else toast(`Đã in ${totalSheets} tờ (${name})`, 'ok');
      if (!closed) onclose();
    } catch (e) {
      if ((e as Error).name === 'AbortError') {
        toast('Đã hủy lệnh in');
      } else {
        toast(`In thất bại: ${(e as Error).message}`, 'error', [], 9000);
      }
      phase = 'setup';
    } finally {
      abort = null;
    }
  }

  function close() {
    closed = true;
    if (phase === 'render') abort?.abort();
    onclose();
  }

  onDestroy(() => {
    closed = true;
  });

  const marginStyle = $derived.by(() => {
    const P = PAPERS[paper];
    const area = printableArea(paper, marginMode);
    const right = P.w - area.x - area.w;
    const bottom = P.h - area.y - area.h;
    return `left:${(area.x / P.w) * 100}%;right:${(right / P.w) * 100}%;top:${(area.y / P.h) * 100}%;bottom:${(bottom / P.h) * 100}%`;
  });
</script>

<Modal title="In: {file.name}" onclose={close} wide>
  <div class="layout">
    <div class="left">
      <div class="preview-meta mono">
        <span>{PAPERS[paper].name} · {PAPERS[paper].mm}</span>
        <span>{dpi} DPI</span>
      </div>
      <div class="preview" bind:this={previewEl} style:aspect-ratio={`${PAPERS[paper].w} / ${PAPERS[paper].h}`}>
        <div class="margins" style={marginStyle}></div>
        {#if !src && !loadError}<div class="loading"><LoaderCircle class="spin" /></div>{/if}
        {#if loadError}<div class="loading err">{loadError}</div>{/if}
      </div>
      {#if sheets.length > 1}
        <div class="pager row">
          <button class="icon-btn" onclick={() => sheetIdx--} disabled={sheetIdx === 0} aria-label="Tờ trước"><ChevronLeft /></button>
          <span class="small mono">Tờ {sheetIdx + 1} / {sheets.length}</span>
          <button class="icon-btn" onclick={() => sheetIdx++} disabled={sheetIdx >= sheets.length - 1} aria-label="Tờ sau"><ChevronRight /></button>
        </div>
      {/if}
      <p class="small muted center">
        Viền nét đứt là vùng in khả dụng.
        {#if selected}
          <br /><span class="mono">{selected.length} trang nguồn → {totalSheets} tờ giấy</span>
        {/if}
      </p>
    </div>

    <div class="opts">
      {#if phase !== 'setup'}
        <div class="progress card card-pad">
          <div class="row"><LoaderCircle size={18} class="spin" /><b>{detail}</b></div>
          <div class="bar"><div style:width={`${Math.max(2, frac * 100)}%`}></div></div>
          <p class="small muted">
            {#if phase === 'render'}
              Trình duyệt đang dựng trang và nén dữ liệu in…
            {:else}
              Máy in vừa nhận vừa in. Bạn có thể ẩn cửa sổ này và theo dõi trên Máy in.
            {/if}
          </p>
          <button class="btn danger" onclick={() => abort?.abort()}>Hủy</button>
        </div>
      {/if}

      <fieldset disabled={phase !== 'setup'}>
        <div class="two-col">
          <div class="field">
            <span class="label">Số bản in</span>
            <div class="stepper">
              <button class="icon-btn" onclick={() => (copies = Math.max(1, copies - 1))} aria-label="Giảm"><Minus size={16} /></button>
              <input class="input mono" type="number" min="1" max="99" bind:value={copies} aria-label="Số bản in" />
              <button class="icon-btn" onclick={() => (copies = Math.min(99, copies + 1))} aria-label="Tăng"><Plus size={16} /></button>
            </div>
          </div>

          <div class="field">
            <span class="label">Chất lượng (DPI)</span>
            <div class="seg">
              {#if p?.resolutions?.includes(300) || isCanon}
                <button class:on={dpi === 300} onclick={() => (dpi = 300)}>Nhanh 300</button>
              {/if}
              <button class:on={dpi === 600} onclick={() => (dpi = 600)}>Nét 600</button>
            </div>
          </div>
        </div>

        {#if count > 1}
          <div class="field">
            <span class="label">Trang cần in &amp; In 2 mặt thủ công</span>
            <input class="input" placeholder="Tất cả {count} trang, hoặc vd: 1-3, 5" bind:value={range} />
            {#if !parsedRange}
              <span class="err small">Nhập từ trang 1 đến {count}, ví dụ "1-3, 5"</span>
            {:else if !selected?.length}
              <span class="err small">Không có trang nào khớp bộ lọc đang chọn.</span>
            {/if}
            <div class="row wrap subset-row">
              <div class="seg">
                <button class:on={subset === 'all'} onclick={() => (subset = 'all')}>Tất cả</button>
                <button class:on={subset === 'odd'} onclick={() => (subset = 'odd')}>Trang lẻ</button>
                <button class:on={subset === 'even'} onclick={() => (subset = 'even')}>Trang chẵn</button>
              </div>
              <button class="toggle-chip" class:on={reverse} type="button" onclick={() => (reverse = !reverse)}>
                Đảo ngược thứ tự
              </button>
            </div>
          </div>
        {/if}

        <div class="field">
          <span class="label">Khổ giấy ({paperOptions.length} lựa chọn)</span>
          {#if standardPapers.length}
            <div class="paper-group">
              <span class="grp-tag mono">KHỔ VĂN PHÒNG</span>
              <div class="paper-grid">
                {#each standardPapers as id (id)}
                  <button type="button" class="paper-btn" class:on={paper === id} onclick={() => (paper = id)}>
                    <span class="pname">{PAPERS[id].name}</span>
                    <span class="pmm mono">{PAPERS[id].mm}</span>
                  </button>
                {/each}
              </div>
            </div>
          {/if}
          {#if envelopePapers.length}
            <div class="paper-group">
              <span class="grp-tag mono">PHONG BÌ &amp; THẺ</span>
              <div class="paper-grid">
                {#each envelopePapers as id (id)}
                  <button type="button" class="paper-btn" class:on={paper === id} onclick={() => (paper = id)}>
                    <span class="pname">{PAPERS[id].name}</span>
                    <span class="pmm mono">{PAPERS[id].mm}</span>
                  </button>
                {/each}
              </div>
            </div>
          {/if}
          {#if thermalPapers.length}
            <div class="paper-group">
              <span class="grp-tag mono">TEM NHÃN &amp; HÓA ĐƠN NHIỆT</span>
              <div class="paper-grid">
                {#each thermalPapers as id (id)}
                  <button type="button" class="paper-btn" class:on={paper === id} onclick={() => (paper = id)}>
                    <span class="pname">{PAPERS[id].name}</span>
                    <span class="pmm mono">{PAPERS[id].mm}</span>
                  </button>
                {/each}
              </div>
            </div>
          {/if}
          {#if PAPERS[paper].note}
            <p class="paper-note small">{PAPERS[paper].note}</p>
          {/if}
        </div>

        <div class="field">
          <span class="label">Ghép nhiều trang trên 1 tờ (N-up)</span>
          <div class="row wrap">
            <div class="seg">
              <button class:on={nup === 1} onclick={() => (nup = 1)}>1 trang/tờ</button>
              <button class:on={nup === 2} onclick={() => (nup = 2)}>2 trang/tờ</button>
              <button class:on={nup === 4} onclick={() => (nup = 4)}>4 trang/tờ</button>
            </div>
            <button class="toggle-chip" class:on={border} type="button" onclick={() => (border = !border)}>
              Kẻ khung viền
            </button>
          </div>
        </div>

        <div class="two-col">
          <div class="field">
            <span class="label">Tỉ lệ nội dung</span>
            <div class="seg">
              <button class:on={fit === 'fit'} onclick={() => (fit = 'fit')}>Vừa lề</button>
              <button class:on={fit === 'fill'} onclick={() => (fit = 'fill')}>Phủ kín</button>
              <button class:on={fit === 'actual'} onclick={() => (fit = 'actual')} disabled={nup > 1}>1:1</button>
            </div>
          </div>

          <div class="field">
            <span class="label">Hướng trang</span>
            <div class="seg">
              <button class:on={orientation === 'auto'} onclick={() => (orientation = 'auto')}>Tự động</button>
              <button class:on={orientation === 'portrait'} onclick={() => (orientation = 'portrait')}>Dọc</button>
              <button class:on={orientation === 'landscape'} onclick={() => (orientation = 'landscape')}>Ngang</button>
            </div>
          </div>
        </div>

        <div class="field">
          <span class="label">Chế độ lề giấy</span>
          <div class="seg">
            <button class:on={marginMode === 'normal'} onclick={() => (marginMode = 'normal')}>Chuẩn</button>
            <button class:on={marginMode === 'narrow'} onclick={() => (marginMode = 'narrow')}>Sát lề</button>
            <button class:on={marginMode === 'wide'} onclick={() => (marginMode = 'wide')}>Rộng (+8 mm đóng gáy)</button>
          </div>
        </div>

        <div class="field tone-box">
          <div class="row">
            <span class="label grow">Độ đậm mực &amp; tương phản (hữu ích cho bản scan mờ)</span>
            {#if darkness !== 0 || contrast !== 0}
              <button
                type="button"
                class="reset-tone"
                onclick={() => {
                  darkness = 0;
                  contrast = 0;
                }}
              >
                <RotateCcw size={12} /> Mặc định
              </button>
            {/if}
          </div>
          <label class="slider-row">
            <span class="small">Độ đậm</span>
            <input type="range" min="-30" max="30" step="2" bind:value={darkness} />
            <span class="mono val">{darkness > 0 ? '+' + darkness : darkness}</span>
          </label>
          <label class="slider-row">
            <span class="small">Tương phản</span>
            <input type="range" min="-30" max="30" step="2" bind:value={contrast} />
            <span class="mono val">{contrast > 0 ? '+' + contrast : contrast}</span>
          </label>
        </div>
      </fieldset>
    </div>
  </div>

  {#snippet footer()}
    <div class="grow small">
      {#if blocker}
        <span class="err">{blocker}</span>
      {:else}
        <span class="muted">{p?.name} · {PAPERS[paper].name} · {dpi} dpi · {inkSummary(p)}</span>
      {/if}
    </div>
    <button class="btn" onclick={close}>{phase === 'setup' ? 'Đóng' : 'Ẩn cửa sổ'}</button>
    <button class="btn primary" onclick={print} disabled={!src || !selected?.length || !!blocker || phase !== 'setup'}>
      <Printer size={17} /> In {totalSheets > 1 ? `${totalSheets} tờ` : 'ngay'}
    </button>
  {/snippet}
</Modal>

<style>
  .layout {
    display: grid;
    grid-template-columns: 0.95fr 1.15fr;
    gap: 22px;
    padding: 20px;
  }
  .left {
    display: grid;
    gap: 10px;
    align-content: start;
    justify-items: center;
    background: rgba(2, 6, 23, 0.68);
    border: 1px solid var(--border);
    border-radius: var(--radius);
    padding: 18px;
  }
  .preview-meta {
    width: 100%;
    display: flex;
    justify-content: space-between;
    font-size: 0.72rem;
    font-weight: 700;
    color: var(--muted);
  }
  .preview {
    position: relative;
    width: 100%;
    max-width: 340px;
    max-height: 58vh;
    background: var(--paper);
    border: 1px solid rgba(24, 29, 27, 0.18);
    box-shadow: 0 6px 22px rgba(24, 29, 27, 0.14);
  }
  .preview :global(canvas.sheet) {
    display: block;
    width: 100%;
    height: 100%;
  }
  .margins {
    position: absolute;
    border: 1px dashed rgba(14, 165, 233, 0.7);
    pointer-events: none;
  }
  .loading {
    position: absolute;
    inset: 0;
    display: grid;
    place-items: center;
    color: #888;
    padding: 20px;
    text-align: center;
  }
  .pager {
    justify-content: center;
  }
  .center {
    text-align: center;
  }
  .opts {
    display: grid;
    gap: 14px;
    align-content: start;
  }
  fieldset {
    border: 0;
    margin: 0;
    padding: 0;
    display: grid;
    gap: 14px;
    min-width: 0;
  }
  fieldset:disabled {
    opacity: 0.55;
  }
  .two-col {
    display: grid;
    grid-template-columns: 1fr 1fr;
    gap: 12px;
  }
  .stepper {
    display: flex;
    align-items: center;
    gap: 4px;
  }
  .stepper .input {
    width: 66px;
    text-align: center;
    font-weight: 700;
  }
  .subset-row {
    margin-top: 4px;
  }
  .toggle-chip {
    border: 1px solid var(--border);
    background: rgba(30, 41, 59, 0.6);
    color: var(--muted);
    padding: 7px 12px;
    border-radius: 9px;
    font-size: 0.84rem;
    font-weight: 600;
    cursor: pointer;
    transition: background 0.14s, color 0.14s, border-color 0.14s;
  }
  .toggle-chip.on {
    background: var(--accent-grad);
    border-color: rgba(56, 189, 248, 0.45);
    color: #fff;
  }
  .paper-group {
    display: grid;
    gap: 5px;
    margin-top: 2px;
  }
  .grp-tag {
    font-size: 0.68rem;
    font-weight: 700;
    letter-spacing: 0.08em;
    color: var(--muted);
  }
  .paper-grid {
    display: grid;
    grid-template-columns: repeat(auto-fill, minmax(112px, 1fr));
    gap: 6px;
  }
  .paper-btn {
    display: grid;
    gap: 1px;
    text-align: left;
    padding: 8px 10px;
    border-radius: 10px;
    border: 1px solid var(--border);
    background: rgba(30, 41, 59, 0.55);
    color: var(--text);
    cursor: pointer;
    transition: border-color 0.14s, background 0.14s, box-shadow 0.14s;
  }
  .paper-btn:hover {
    border-color: var(--accent);
    background: rgba(30, 41, 59, 0.85);
  }
  .paper-btn.on {
    background: var(--accent-grad);
    border-color: rgba(56, 189, 248, 0.45);
    color: #fff;
    box-shadow: 0 6px 16px -4px rgba(6, 182, 212, 0.5);
  }
  .pname {
    font-weight: 700;
    font-size: 0.83rem;
  }
  .pmm {
    font-size: 0.7rem;
    color: var(--muted);
  }
  .paper-btn.on .pmm {
    color: rgba(255, 255, 255, 0.85);
  }
  .paper-note {
    margin-top: 4px;
    padding: 8px 10px;
    border-radius: 8px;
    background: var(--warn-soft);
    color: var(--warn);
    font-weight: 600;
  }
  .tone-box {
    padding: 12px 14px;
    border-radius: 10px;
    background: var(--surface-2);
    border: 1px solid var(--border);
  }
  .reset-tone {
    display: inline-flex;
    align-items: center;
    gap: 4px;
    border: 1px solid var(--border-strong);
    background: var(--surface);
    padding: 3px 8px;
    border-radius: 6px;
    font-size: 0.72rem;
    font-weight: 700;
    cursor: pointer;
  }
  .slider-row {
    display: grid;
    grid-template-columns: 78px 1fr 38px;
    align-items: center;
    gap: 10px;
  }
  .slider-row input[type='range'] {
    accent-color: var(--accent);
    width: 100%;
  }
  .val {
    text-align: right;
    font-size: 0.8rem;
    font-weight: 700;
  }
  .progress {
    display: grid;
    gap: 10px;
    border-color: var(--accent);
  }
  .progress .btn {
    justify-self: start;
  }
  @media (max-width: 820px) {
    .layout {
      grid-template-columns: 1fr;
      padding: 14px;
      gap: 16px;
    }
    .two-col {
      grid-template-columns: 1fr;
    }
    .preview {
      max-width: 230px;
    }
  }
</style>
