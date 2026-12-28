<script lang="ts">
  import WifiSignal from '../components/WifiSignal.svelte';
  import Printer from '@lucide/svelte/icons/printer';
  import Upload from '@lucide/svelte/icons/upload';
  import FolderOpen from '@lucide/svelte/icons/folder-open';
  import Lightbulb from '@lucide/svelte/icons/lightbulb';
  import CircleStop from '@lucide/svelte/icons/circle-stop';
  import CircleAlert from '@lucide/svelte/icons/circle-alert';
  import Copy from '@lucide/svelte/icons/copy';
  import Check from '@lucide/svelte/icons/check';
  import FileText from '@lucide/svelte/icons/file-text';
  import LoaderCircle from '@lucide/svelte/icons/loader-circle';
  import Pencil from '@lucide/svelte/icons/pencil';
  import RotateCw from '@lucide/svelte/icons/rotate-cw';
  import { device, type Job, type Supply } from '../lib/device.svelte';
  import { cancelJob, identifyPrinter, statusOk, statusText } from '../lib/ipp';
  import { addFile, formatSize, isSupported } from '../lib/files.svelte';
  import { PAPERS, paperName, type PaperId } from '../lib/layout';
  import { sendJob } from '../lib/print';
  import { renderTestSheet } from '../lib/test-sheet';
  import { openPrint, pickFiles, toast } from '../lib/ui.svelte';
  import { i18n, localizeServerMessage, t } from '../lib/i18n.svelte';

  const p = $derived(device.printer);
  const active = $derived(p?.jobs.find((j) => j.id === p.active && (j.state === 'processing' || j.state === 'pending')));
  let input: HTMLInputElement;
  let dragging = $state(false);
  let copied = $state(false);
  let copiedRaw = $state(false);
  let testing = $state(false);
  let rebooting = $state(false);
  let jobFilter = $state<'all' | 'active' | 'done'>('all');
  let editingName = $state(false);
  let nameDraft = $state('');
  let savingName = $state(false);
  const nameBytes = $derived(new TextEncoder().encode(nameDraft.trim()).length);

  function startRename() {
    nameDraft = p?.name || '';
    editingName = true;
  }

  async function saveRename(reset = false) {
    if (savingName) return;
    const value = reset ? '' : nameDraft.trim();
    if (!reset && !value) return toast(t('renameErrEmpty'), 'error');
    if (new TextEncoder().encode(value).length > 48) return toast(t('renameErrLen'), 'error');
    savingName = true;
    try {
      const r = await fetch('/api/printer-name', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ name: value }),
      });
      const j = await r.json();
      if (!r.ok) throw new Error(localizeServerMessage(j.message || `HTTP ${r.status}`));
      toast(localizeServerMessage(j.message || t('renameOk')), 'ok');
      editingName = false;
    } catch (e) {
      toast(t('renameFail', { err: (e as Error).message }), 'error');
    } finally {
      savingName = false;
    }
  }

  const status = $derived.by(() => {
    void i18n.lang;
    if (!device.loaded) return { text: t('stConnecting'), tone: '' };
    if (!p) return { text: t('stNotReady'), tone: 'err' };
    if (p.reasons.some((r) => r.endsWith('-error'))) return { text: localizeServerMessage(p.message), tone: 'err' };
    if (!p.connected) return { text: t('stNoPrinter'), tone: 'warn' };
    if (p.state === 'processing') return { text: t('stPrinting'), tone: 'busy' };
    if (device.scan?.state === 'scanning') return { text: t('stScanning'), tone: 'busy' };
    return { text: t('stReady'), tone: 'ok' };
  });

  const hostAddr = $derived(location.hostname || 'esp32.local');
  const ippUrl = $derived(`http://${hostAddr}:631/ipp/print`);
  const rawAddr = $derived(`${hostAddr}:9100`);
  const isCapt = $derived(/LBP\d{4}/i.test(p?.model || ''));

  const supportedPapers = $derived.by(() => {
    const ids = Object.keys(PAPERS) as PaperId[];
    const pick = (id: PaperId) => ({
      id,
      name: paperName(id, i18n.lang),
      mm: PAPERS[id].mm,
      pwg: PAPERS[id].pwg,
      group: PAPERS[id].group,
    });
    if (!p?.papers?.length) return ids.slice(0, 4).map(pick);
    return ids.filter((id) => p.papers!.includes(PAPERS[id].pwg)).map(pick);
  });

  const sessionPages = $derived(
    (p?.jobs ?? []).reduce((sum, j) => sum + (j.state === 'completed' ? j.pages : 0), 0),
  );

  const filteredJobs = $derived.by(() => {
    const list = p?.jobs ?? [];
    if (jobFilter === 'active') return list.filter((j) => j.state === 'processing' || j.state === 'pending');
    if (jobFilter === 'done') return list.filter((j) => j.state === 'completed');
    return list;
  });

  function reasonText(r: string): string {
    void i18n.lang;
    const map: Record<string, string> = {
      'marker-supply-low-warning': t('rLowInk'),
      'marker-supply-empty-error': t('rEmptyInk'),
      'media-empty-error': t('rNoPaper'),
      'media-jam-error': t('rJam'),
      'cover-open-error': t('rCover'),
      'offline-report': t('rOffline'),
      'other-error': t('rOther'),
    };
    return map[r] || r.replace(/-(error|warning|report)$/, '').replace(/-/g, ' ');
  }

  function inkColor(s: Supply): string {
    const cs = s.color.match(/#[0-9a-f]{6}/gi) || ['#2b312e'];
    return cs.length > 1 ? `linear-gradient(90deg, ${cs.join(', ')})` : cs[0];
  }

  const LED_GUIDE = $derived(
    i18n.lang === 'zh'
      ? [
          { color: '#fbbf24', anim: '', title: '黄灯常亮', desc: '等待中 — OTG 接口尚未连接受支持的 USB 打印机。' },
          { color: '#34d399', anim: '', title: '绿灯常亮', desc: '已识别打印机，可接收打印任务。' },
          { color: '#34d399', anim: 'blink', title: '绿灯闪烁', desc: '正在打印文档、RAW 9100 数据或测试页（250 ms/次）。' },
          { color: '#38bdf8', anim: 'fast', title: '蓝灯闪 5 次', desc: '响应网页上的“闪烁 LED”按钮以识别主板。' },
          { color: '#f87171', anim: 'fast', title: '红灯快闪', desc: '按 BOOT 键打印测试页时出现临时错误。' },
          { color: '#ef4444', anim: 'fault', title: '红灯闪 5 次 → 停 2 秒', desc: 'USB/CAPT 故障需要恢复：重启打印机或重新插拔 USB 线。' },
        ]
      : i18n.lang === 'en'
      ? [
          { color: '#fbbf24', anim: '', title: 'Solid Yellow', desc: 'Waiting — no supported USB printer attached to OTG port.' },
          { color: '#34d399', anim: '', title: 'Solid Green', desc: 'Printer detected and ready to accept print jobs.' },
          { color: '#34d399', anim: 'blink', title: 'Blinking Green', desc: 'Printing a document, RAW 9100 stream, or test page (250 ms).' },
          { color: '#38bdf8', anim: 'fast', title: '5× Blue Flashes', desc: 'Response to Identify / Blink LED from the Web UI.' },
          { color: '#f87171', anim: 'fast', title: 'Fast Red Blink', desc: 'Temporary error during BOOT button test page.' },
          { color: '#ef4444', anim: 'fault', title: '5× Red → 2s Pause', desc: 'USB/CAPT recovery needed: power-cycle printer or replug USB cable.' },
        ]
      : [
          { color: '#fbbf24', anim: '', title: 'Vàng sáng đứng', desc: 'Đang chờ — chưa cắm máy in hỗ trợ vào cổng USB OTG.' },
          { color: '#34d399', anim: '', title: 'Xanh lá sáng đứng', desc: 'Đã nhận máy in và sẵn sàng nhận lệnh in.' },
          { color: '#34d399', anim: 'blink', title: 'Xanh lá nháy đều', desc: 'Đang in tài liệu, RAW 9100 hoặc trang kiểm tra (250 ms/nhịp).' },
          { color: '#38bdf8', anim: 'fast', title: 'Xanh dương nháy 5 lần', desc: 'Phản hồi khi bấm nút Nháy LED trên Web UI để nhận diện mạch.' },
          { color: '#f87171', anim: 'fast', title: 'Đỏ nháy nhanh', desc: 'Lỗi tạm thời khi in trang kiểm tra bằng nút BOOT.' },
          { color: '#ef4444', anim: 'fault', title: 'Đỏ nháy 5 lần → nghỉ 2s', desc: 'Lỗi USB/CAPT cần khôi phục: tắt bật lại máy in hoặc rút cắm lại cáp USB.' },
        ],
  );

  const BTN_GUIDE = $derived(
    i18n.lang === 'zh'
      ? [
          { key: '短按 1 次', desc: '立即打印测试页（带扫描功能的机型会快速扫描）。' },
          { key: '双击 2 次', desc: '所有机型打印测试页（未连接打印机时执行空跑测试）。' },
          { key: '按住 2 秒', desc: '取消当前打印或扫描任务。' },
          { key: '按住 5 秒', desc: '开启 AirPrint-ESP-XXXX 配网热点并允许清除 Wi-Fi（有效期 2 分钟）。' },
          { key: '按住 10 秒', desc: '恢复动态 IP（DHCP）并重启（保留已保存的 Wi-Fi）。' },
          { key: '按住 BOOT + RST', desc: '通过 COM 口刷写固件时进入手动下载模式。' },
        ]
      : i18n.lang === 'en'
      ? [
          { key: '1× Short Press', desc: 'Print a test page (or quick scan on scanner-equipped models).' },
          { key: '2× Double Press', desc: 'Print a test page on any model (or dry-run when unplugged).' },
          { key: 'Hold 2 sec', desc: 'Cancel the active print or scan job.' },
          { key: 'Hold 5 sec', desc: 'Open AirPrint-ESP-XXXX setup AP & unlock Wi-Fi reset (valid 2 min).' },
          { key: 'Hold 10 sec', desc: 'Restore DHCP and reboot (keeps saved Wi-Fi credentials).' },
          { key: 'Hold BOOT + RST', desc: 'Enter manual USB Download Mode for flashing firmware.' },
        ]
      : [
          { key: 'Nhấn nhanh 1 lần', desc: 'In trang kiểm tra ngay (trên máy đa năng có scan: quét nhanh).' },
          { key: 'Nhấn đúp 2 lần', desc: 'In trang kiểm tra cho mọi dòng máy (hoặc chạy thử nếu chưa cắm máy).' },
          { key: 'Giữ 2 giây', desc: 'Hủy lệnh in hoặc lệnh quét đang chạy.' },
          { key: 'Giữ 5 giây', desc: 'Mở Wi-Fi thiết lập AirPrint-ESP-XXXX & cho phép xóa Wi-Fi (hiệu lực 2 phút).' },
          { key: 'Giữ 10 giây', desc: 'Khôi phục IP động (DHCP) và khởi động lại (vẫn giữ Wi-Fi đã lưu).' },
          { key: 'Giữ BOOT + RST', desc: 'Vào chế độ Download Mode thủ công khi nạp firmware qua cổng COM.' },
        ],
  );

  function jobStateMeta(st: Job['state']): [string, string] {
    void i18n.lang;
    const map: Record<Job['state'], [string, string]> = {
      pending: [t('jsPending'), 'busy'],
      held: [t('jsHeld'), 'warn'],
      processing: [t('jsProcessing'), 'busy'],
      completed: [t('jsCompleted'), 'ok'],
      canceled: [t('jsCanceled'), ''],
      aborted: [t('jsAborted'), 'err'],
    };
    return map[st] || [st, ''];
  }

  function ago(ts: number): string {
    if (ts < 1.6e9) return '';
    const s = Math.max(0, Date.now() / 1000 - ts);
    if (s < 60) return t('justNow');
    if (s < 3600) return t('minsAgo', { n: Math.round(s / 60) });
    if (s < 86400) return t('hoursAgo', { n: Math.round(s / 3600) });
    return t('daysAgo', { n: Math.round(s / 86400) });
  }

  async function handleFile(file: File | undefined) {
    if (!file) return;
    if (!isSupported(file.type, file.name)) return toast(t('errOnlyPdfImg'), 'error');
    try {
      const f = await addFile({ name: file.name, blob: file, source: 'upload' });
      openPrint(f);
    } catch (err) {
      toast(t('errOpenFile', { name: file.name, err: (err as Error).message }), 'error');
    }
  }

  async function chooseFile() {
    const [f] = await pickFiles(t('pickToPrint'), false);
    if (f) openPrint(f);
  }

  async function upload(e: Event) {
    const list = (e.target as HTMLInputElement).files;
    const file = list?.[0];
    (e.target as HTMLInputElement).value = '';
    await handleFile(file);
  }

  function onDrop(e: DragEvent) {
    e.preventDefault();
    dragging = false;
    if (!p?.connected) return toast(t('errNoUsb'), 'error');
    const file = e.dataTransfer?.files?.[0];
    void handleFile(file);
  }

  async function copyText(text: string): Promise<boolean> {
    if (window.isSecureContext && navigator.clipboard?.writeText) {
      try {
        await navigator.clipboard.writeText(text);
        return true;
      } catch {
        /* fallback */
      }
    }
    const ta = document.createElement('textarea');
    ta.value = text;
    ta.setAttribute('readonly', '');
    ta.style.position = 'fixed';
    ta.style.top = '0';
    ta.style.left = '-9999px';
    ta.style.opacity = '0';
    document.body.appendChild(ta);
    ta.focus();
    ta.select();
    ta.setSelectionRange(0, text.length);
    let ok = false;
    try {
      ok = document.execCommand('copy');
    } catch {
      ok = false;
    }
    document.body.removeChild(ta);
    return ok;
  }

  async function copyIpp() {
    if (await copyText(ippUrl)) {
      copied = true;
      toast(t('copiedIpp'), 'ok');
      setTimeout(() => (copied = false), 2200);
    } else {
      toast(t('copyFail'), 'error');
    }
  }

  async function copyRaw() {
    if (await copyText(rawAddr)) {
      copiedRaw = true;
      toast(t('copiedRaw'), 'ok');
      setTimeout(() => (copiedRaw = false), 2200);
    } else {
      toast(t('copyFail'), 'error');
    }
  }

  async function printTestPage() {
    if (!p?.connected || testing) return;
    testing = true;
    const ctrl = new AbortController();
    try {
      const dpi: 300 | 600 = p.resolutions?.includes(300) || (p.model || '').includes('LBP2900') ? 300 : 600;
      const doc = await renderTestSheet({
        printerName: p.name,
        model: p.model,
        paper: 'a4',
        dpi,
      });
      const r = await sendJob(doc, 'AirPrint ESP Test Page', () => {}, ctrl.signal);
      toast(r.queued ? t('testQueued', { id: r.jobId }) : t('testSent'), 'ok');
    } catch (e) {
      toast(t('testFail', { err: localizeServerMessage((e as Error).message) }), 'error');
    } finally {
      testing = false;
    }
  }

  async function identify() {
    try {
      await identifyPrinter();
      toast(t('identifyOk'), 'ok');
    } catch (e) {
      toast(t('failedMsg', { err: (e as Error).message }), 'error');
    }
  }

  async function rebootEsp() {
    if (rebooting) return;
    if (!confirm(t('rebootConfirm'))) return;
    rebooting = true;
    try {
      const r = await fetch('/api/reboot', { method: 'POST' });
      const j = await r.json().catch(() => ({}));
      if (!r.ok) throw new Error(localizeServerMessage(j.message || `HTTP ${r.status}`));
      toast(localizeServerMessage(j.message || t('rebootOk')), 'ok');
      setTimeout(() => location.reload(), 7000);
    } catch (e) {
      rebooting = false;
      toast(t('rebootFail', { err: (e as Error).message }), 'error');
    }
  }

  async function cancel(id: number) {
    try {
      const r = await cancelJob(id);
      if (!statusOk(r.status)) throw new Error(localizeServerMessage(statusText(r)));
      toast(t('cancelSent'));
    } catch (e) {
      toast(t('cancelFail', { err: localizeServerMessage((e as Error).message) }), 'error');
    }
  }
</script>

<div class="deck-head">
  <div class="grow">
    <span class="kicker mono">CONSOLE · AIRPRINT ESP</span>
    {#if editingName}
      <form
        class="rename-bar"
        onsubmit={(e) => {
          e.preventDefault();
          void saveRename(false);
        }}
      >
        <input
          class="input rename-input"
          bind:value={nameDraft}
          placeholder={t('renamePlaceholder')}
          maxlength="48"
          aria-label={t('renameTip')}
        />
        <button class="btn primary small-btn" type="submit" disabled={savingName || nameBytes > 48}>{t('renameSave')}</button>
        <button class="btn small-btn" type="button" onclick={() => saveRename(true)} disabled={savingName}>{t('renameDefault')}</button>
        <button class="btn ghost small-btn" type="button" onclick={() => (editingName = false)} disabled={savingName}>{t('renameCancel')}</button>
        <span class="mono small" class:err={nameBytes > 48}>{nameBytes}/48 B</span>
      </form>
      <p class="muted small">{t('renameHelp')}</p>
    {:else}
      <div class="row wrap title-row">
        <h1>{p?.name || t('defaultStation')}</h1>
        <button class="rename-btn" type="button" onclick={startRename} disabled={!device.online} title={t('renameTip')}>
          <Pencil size={13} /> {t('renameBtn')}
        </button>
      </div>
      <p class="muted small">
        {p?.model || t('waitingUsb')}{p?.connected && p.message && p.message !== status.text && localizeServerMessage(p.message) !== status.text ? ` · ${localizeServerMessage(p.message)}` : ''}
      </p>
    {/if}
  </div>
  <span class="pill {status.tone} status-pill"><span class="dot"></span>{status.text}</span>
</div>

{#if p && p.reasons.length}
  <section class="card card-pad alerts">
    {#each p.reasons as r}
      <div class="row">
        <CircleAlert size={18} class={r.endsWith('-error') ? 'err' : 'warn'} />
        <span><b>{reasonText(r)}</b></span>
      </div>
    {/each}
  </section>
{/if}

{#if active}
  <section class="card card-pad active-job">
    <div class="row wrap">
      <div class="grow">
        <span class="mono job-tag">{t('activeJobTag', { id: active.id })}</span>
        <h2 class="ellipsis">{active.name}</h2>
        <p class="muted small mono">
          {active.state === 'pending' ? t('waitingData') : t('pageNum', { n: active.pages + 1 })} · {formatSize(active.bytes)}
          {active.user ? ` · ${active.user}` : ''}
        </p>
      </div>
      <button class="btn danger" onclick={() => cancel(active.id)}><CircleStop size={17} /> {t('cancelJob')}</button>
    </div>
    <div class="bar indeterminate"><div></div></div>
  </section>
{/if}

<section
  class="card drop-deck"
  class:dragging
  aria-label={t('dropTitle')}
  ondragover={(e) => {
    e.preventDefault();
    dragging = true;
  }}
  ondragleave={() => (dragging = false)}
  ondrop={onDrop}
>
  <div class="deck-main">
    <div class="deck-badge">
      <Printer size={30} strokeWidth={1.7} />
    </div>
    <div class="grow">
      <h2>{t('dropTitle')}</h2>
      <p class="muted small">{t('dropDesc')}</p>
      <div class="actions row wrap">
        <button class="btn primary" onclick={() => input.click()} disabled={!p?.connected}>
          <Upload size={16} /> {t('btnPickPrint')}
        </button>
        <button class="btn" onclick={chooseFile} disabled={!p?.connected}>
          <FolderOpen size={16} /> {t('btnSavedFiles')}
        </button>
        <button class="btn" onclick={printTestPage} disabled={!p?.connected || testing}>
          {#if testing}<LoaderCircle size={16} class="spin" />{:else}<FileText size={16} />{/if}
          {t('btnTestPage')}
        </button>
        <button class="btn ghost" onclick={identify} disabled={!device.online}>
          <Lightbulb size={16} /> {t('btnIdentify')}
        </button>
        <button class="btn ghost" onclick={rebootEsp} disabled={!device.online || rebooting} title={t('btnRebootTip')}>
          {#if rebooting}<LoaderCircle size={16} class="spin" />{:else}<RotateCw size={16} />{/if}
          {t('btnReboot')}
        </button>
      </div>
      <input bind:this={input} type="file" accept="application/pdf,image/*" hidden onchange={upload} />
    </div>
  </div>
</section>

<div class="bento-3">
  <WifiSignal />

  <section class="card tile">
    <div class="tile-head">
      <span class="mono tile-kicker">{t('connKicker')}</span>
      <button class="copy-btn" type="button" onclick={copyIpp}>
        {#if copied}<Check size={13} /> {t('copiedBtn')}{:else}<Copy size={13} /> IPP{/if}
      </button>
    </div>
    <div class="ipp-box mono ellipsis" title={ippUrl}>{ippUrl}</div>
    <div class="tile-head" style="margin-top:2px">
      <span class="small muted">{t('rawLabel')}</span>
      <button class="copy-btn" type="button" onclick={copyRaw}>
        {#if copiedRaw}<Check size={13} /> {t('copiedBtn')}{:else}<Copy size={13} /> 9100{/if}
      </button>
    </div>
    <div class="ipp-box raw-box mono ellipsis" title={rawAddr}>{rawAddr}</div>
    <p class="muted small">{isCapt ? t('rawCaptNote') : t('rawHint')}</p>
  </section>

  <section class="card tile stats-tile">
    <span class="mono tile-kicker">{t('statsKicker')}</span>
    <div class="metrics">
      <div>
        <div class="m-val mono">{sessionPages}</div>
        <div class="m-lbl">{t('metricPages')}</div>
      </div>
      <div>
        <div class="m-val mono">{p?.jobCount ?? 0}/{p?.jobLimit ?? 1}</div>
        <div class="m-lbl">{t('metricQueue')}</div>
      </div>
      <div>
        <div class="m-val mono">{supportedPapers.length}</div>
        <div class="m-lbl">{t('metricPapers')}</div>
      </div>
    </div>
  </section>
</div>

<section class="card card-pad papers-card">
  <div class="row wrap papers-head">
    <div>
      <h2>{t('papersTitle')}</h2>
      <p class="muted small">{t('papersDesc')}</p>
    </div>
    <span class="pill mono">{p?.resolutions?.join(' / ') || '300'} DPI · {t('monoTag')}</span>
  </div>
  <div class="paper-chips">
    {#each supportedPapers as sp (sp.pwg)}
      <span class="p-chip" class:env={sp.group === 'envelope'}>
        <b>{sp.name}</b>
        <span class="mono">{sp.mm}</span>
      </span>
    {/each}
  </div>
</section>

<div class="bento-2">
  <section class="card card-pad">
    <div class="row wrap jobs-head">
      <h2>{t('jobsTitle')}</h2>
      <div class="mini-tabs">
        <button class:on={jobFilter === 'all'} onclick={() => (jobFilter = 'all')}>{t('filterAll')}</button>
        <button class:on={jobFilter === 'active'} onclick={() => (jobFilter = 'active')}>{t('filterActive')}</button>
        <button class:on={jobFilter === 'done'} onclick={() => (jobFilter = 'done')}>{t('filterDone')}</button>
      </div>
    </div>

    {#if filteredJobs.length}
      <ul class="jobs">
        {#each filteredJobs as j (j.id)}
          {@const [label, tone] = jobStateMeta(j.state)}
          <li class="row">
            <span class="mono jid">#{j.id}</span>
            <div class="grow">
              <div class="ellipsis jname">{j.name}</div>
              <div class="muted small">
                {[t('pagesCount', { n: j.pages }), ago(j.time), j.user].filter(Boolean).join(' · ')}
              </div>
            </div>
            {#if j.state === 'pending' && j.id !== p?.active}
              <button class="btn small-btn" onclick={() => cancel(j.id)}>{t('btnCancel')}</button>
            {/if}
            <span class="pill {tone}">
              {j.receiving ? t('receiving') : j.queuePosition ? t('queuedPos', { n: j.queuePosition }) : label}
            </span>
          </li>
        {/each}
      </ul>
    {:else}
      <p class="muted small empty-jobs">{t('jobsEmpty')}</p>
    {/if}
  </section>

  <section class="card card-pad">
    <h2>{t('suppliesTitle')}</h2>
    {#if p?.supplies.length}
      <div class="inks">
        {#each p.supplies as s}
          <div class="ink">
            <div class="row"><span class="grow">{s.name}</span><b class="mono">{s.level >= 0 ? s.level + '%' : '—'}</b></div>
            <div class="bar">
              <div style:width={(s.level >= 0 ? s.level : 0) + '%'} style:background={inkColor(s)}></div>
            </div>
          </div>
        {/each}
      </div>
    {:else}
      <p class="muted small">
        {p?.connected ? t('noInkReport') : t('plugUsbHint')}
      </p>
    {/if}

    <div class="tip-box">
      <div class="mono tip-title">{t('duplexTipTitle')}</div>
      <p class="small muted">{t('duplexTipBody')}</p>
    </div>
  </section>
</div>

<section class="card card-pad hw-guide">
  <div class="row wrap papers-head">
    <div>
      <h2>{t('hwTitle')}</h2>
      <p class="muted small">{t('hwSub')}</p>
    </div>
    <span class="pill mono">GPIO48 · BOOT / GPIO4</span>
  </div>

  <div class="guide-grid">
    <div class="guide-col">
      <div class="mono g-head">{t('ledHead')}</div>
      <ul class="led-list">
        {#each LED_GUIDE as item}
          <li>
            <span class="led-swatch {item.anim}" style:background={item.color} style:box-shadow={`0 0 10px ${item.color}`}></span>
            <div>
              <div class="g-title">{item.title}</div>
              <div class="small muted">{item.desc}</div>
            </div>
          </li>
        {/each}
      </ul>
    </div>

    <div class="guide-col">
      <div class="mono g-head">{t('btnHead')}</div>
      <ul class="btn-list">
        {#each BTN_GUIDE as item}
          <li>
            <span class="btn-key mono">{item.key}</span>
            <span class="small muted">{item.desc}</span>
          </li>
        {/each}
      </ul>
    </div>
  </div>
</section>

<style>
  .deck-head {
    display: flex;
    justify-content: space-between;
    align-items: flex-end;
    gap: 14px;
    flex-wrap: wrap;
    margin-bottom: 18px;
  }
  .kicker {
    display: inline-block;
    font-size: 0.7rem;
    font-weight: 700;
    letter-spacing: 0.1em;
    color: var(--accent);
    margin-bottom: 4px;
  }
  .deck-head h1 {
    font-size: clamp(1.45rem, 3vw, 1.95rem);
    line-height: 1.15;
    background: linear-gradient(90deg, #ffffff 0%, #bae6fd 100%);
    background-clip: text;
    -webkit-background-clip: text;
    color: transparent;
  }
  .title-row {
    gap: 10px;
    margin-bottom: 3px;
  }
  .rename-btn {
    display: inline-flex;
    align-items: center;
    gap: 5px;
    padding: 4px 10px;
    border-radius: 8px;
    border: 1px solid rgba(56, 189, 248, 0.3);
    background: rgba(56, 189, 248, 0.12);
    color: var(--accent);
    font-size: 0.76rem;
    font-weight: 600;
    cursor: pointer;
  }
  .rename-btn:hover:not(:disabled) {
    border-color: var(--accent);
    color: #fff;
    background: rgba(56, 189, 248, 0.22);
  }
  .rename-bar {
    display: flex;
    flex-wrap: wrap;
    align-items: center;
    gap: 6px;
    margin: 4px 0 6px;
  }
  .rename-input {
    width: min(300px, 100%);
    height: 36px;
    font-weight: 600;
  }
  .status-pill {
    font-size: 0.84rem;
    padding: 6px 13px;
  }
  .alerts {
    margin-bottom: 16px;
    border-color: rgba(248, 113, 113, 0.45);
    background: rgba(127, 29, 29, 0.28);
    display: grid;
    gap: 8px;
  }
  .alerts :global(.warn) {
    color: var(--warn);
  }
  .alerts :global(.err) {
    color: var(--err);
  }
  .active-job {
    margin-bottom: 16px;
    border-color: var(--accent);
  }
  .job-tag {
    display: inline-block;
    font-size: 0.68rem;
    font-weight: 800;
    color: var(--accent);
    letter-spacing: 0.08em;
  }
  .active-job .bar {
    margin-top: 12px;
  }
  .indeterminate > div {
    width: 35%;
    animation: slide 1.4s ease-in-out infinite;
  }
  @keyframes slide {
    from {
      transform: translateX(-100%);
    }
    to {
      transform: translateX(300%);
    }
  }

  .drop-deck {
    padding: 22px 24px;
    margin-bottom: 16px;
    border: 1px solid rgba(56, 189, 248, 0.3);
    background: linear-gradient(135deg, rgba(15, 23, 42, 0.88) 0%, rgba(30, 27, 75, 0.56) 100%);
    box-shadow: 0 0 42px -16px rgba(56, 189, 248, 0.35), var(--shadow);
    transition: border-color 0.16s, background 0.16s, transform 0.14s, box-shadow 0.16s;
  }
  .drop-deck.dragging {
    border-color: var(--accent);
    background: linear-gradient(135deg, rgba(14, 116, 144, 0.34) 0%, rgba(49, 46, 129, 0.48) 100%);
    box-shadow: 0 0 0 3px var(--accent-soft), 0 0 44px -10px rgba(56, 189, 248, 0.55);
    transform: scale(1.004);
  }
  .deck-main {
    display: flex;
    gap: 18px;
    align-items: center;
  }
  .deck-badge {
    display: grid;
    place-items: center;
    width: 64px;
    height: 64px;
    border-radius: 16px;
    background: var(--accent-grad);
    color: #fff;
    flex: none;
    box-shadow: 0 0 30px -4px rgba(56, 189, 248, 0.55);
  }
  .actions {
    margin-top: 14px;
  }

  .bento-3 {
    display: grid;
    grid-template-columns: repeat(3, minmax(0, 1fr));
    gap: 14px;
    margin-bottom: 16px;
    align-items: stretch;
  }
  .tile {
    padding: 14px 16px;
    display: grid;
    gap: 8px;
    align-content: start;
  }
  .tile-head {
    display: flex;
    justify-content: space-between;
    align-items: center;
    gap: 8px;
  }
  .tile-kicker {
    font-size: 0.68rem;
    font-weight: 800;
    letter-spacing: 0.1em;
    color: var(--muted);
  }
  .copy-btn {
    display: inline-flex;
    align-items: center;
    gap: 4px;
    padding: 4px 10px;
    border-radius: 8px;
    border: 1px solid var(--border);
    background: rgba(30, 41, 59, 0.78);
    color: var(--accent);
    font-size: 0.74rem;
    font-weight: 600;
    cursor: pointer;
  }
  .copy-btn:hover {
    border-color: rgba(56, 189, 248, 0.5);
    color: #fff;
  }
  .ipp-box {
    padding: 8px 11px;
    border-radius: 10px;
    background: rgba(2, 6, 23, 0.72);
    border: 1px solid rgba(148, 163, 184, 0.12);
    color: #7dd3fc;
    font-size: 0.78rem;
  }
  .raw-box {
    color: #a5b4fc;
  }
  .metrics {
    display: grid;
    grid-template-columns: repeat(3, 1fr);
    gap: 8px;
    margin-top: 2px;
  }
  .m-val {
    font-size: 1.3rem;
    font-weight: 800;
    color: var(--text);
    line-height: 1.15;
  }
  .m-lbl {
    font-size: 0.72rem;
    color: var(--muted);
    margin-top: 2px;
  }

  .papers-card {
    margin-bottom: 16px;
  }
  .papers-head {
    justify-content: space-between;
    margin-bottom: 12px;
  }
  .paper-chips {
    display: flex;
    flex-wrap: wrap;
    gap: 7px;
  }
  .p-chip {
    display: inline-flex;
    align-items: center;
    gap: 6px;
    padding: 5px 11px;
    border-radius: 999px;
    border: 1px solid var(--border);
    background: rgba(30, 41, 59, 0.65);
    color: var(--text);
    font-size: 0.8rem;
  }
  .p-chip span {
    font-size: 0.73rem;
    color: var(--muted);
  }
  .p-chip.env {
    background: rgba(99, 102, 241, 0.16);
    border-color: rgba(129, 140, 248, 0.32);
  }

  .bento-2 {
    display: grid;
    grid-template-columns: 1.15fr 0.85fr;
    gap: 16px;
  }
  .jobs-head {
    justify-content: space-between;
    margin-bottom: 12px;
  }
  .mini-tabs {
    display: inline-flex;
    background: var(--surface-2);
    border: 1px solid var(--border);
    border-radius: 8px;
    padding: 2px;
    gap: 2px;
  }
  .mini-tabs button {
    border: 0;
    background: transparent;
    padding: 4px 9px;
    border-radius: 6px;
    font-size: 0.76rem;
    font-weight: 700;
    color: var(--muted);
    cursor: pointer;
  }
  .mini-tabs button.on {
    background: var(--accent-grad);
    color: #fff;
  }
  .jobs {
    list-style: none;
    margin: 0;
    padding: 0;
    display: grid;
  }
  .jobs li {
    padding: 10px 0;
    border-top: 1px solid var(--border);
  }
  .jobs li:first-child {
    border-top: 0;
    padding-top: 0;
  }
  .jid {
    font-size: 0.76rem;
    font-weight: 700;
    color: var(--muted);
    min-width: 28px;
  }
  .jname {
    font-weight: 600;
    font-size: 0.9rem;
  }
  .small-btn {
    min-height: 30px;
    padding: 0 10px;
    font-size: 0.78rem;
  }
  .empty-jobs {
    padding: 12px 0 4px;
  }
  .inks {
    display: grid;
    gap: 12px;
    margin-top: 10px;
  }
  .ink .bar {
    height: 9px;
    margin-top: 5px;
  }
  .tip-box {
    margin-top: 16px;
    padding: 13px 15px;
    border-radius: 12px;
    background: rgba(56, 189, 248, 0.08);
    border: 1px solid rgba(56, 189, 248, 0.22);
  }
  .tip-title {
    font-size: 0.72rem;
    font-weight: 700;
    letter-spacing: 0.06em;
    color: var(--accent);
    margin-bottom: 6px;
  }
  .hw-guide {
    margin-top: 16px;
  }
  .guide-grid {
    display: grid;
    grid-template-columns: 1fr 1fr;
    gap: 16px;
  }
  .guide-col {
    padding: 14px 16px;
    border-radius: 13px;
    background: rgba(2, 6, 23, 0.45);
    border: 1px solid var(--border);
  }
  .g-head {
    font-size: 0.7rem;
    font-weight: 700;
    letter-spacing: 0.08em;
    color: var(--accent);
    margin-bottom: 10px;
  }
  .led-list,
  .btn-list {
    list-style: none;
    margin: 0;
    padding: 0;
    display: grid;
    gap: 10px;
  }
  .led-list li {
    display: flex;
    align-items: flex-start;
    gap: 10px;
  }
  .led-swatch {
    width: 11px;
    height: 11px;
    border-radius: 50%;
    flex: none;
    margin-top: 5px;
  }
  .led-swatch.blink {
    animation: ledBlink 0.7s ease-in-out infinite;
  }
  .led-swatch.fast {
    animation: ledBlink 0.35s ease-in-out infinite;
  }
  .led-swatch.fault {
    animation: ledFault 2.2s linear infinite;
  }
  @keyframes ledBlink {
    0%, 100% { opacity: 1; }
    50% { opacity: 0.18; }
  }
  @keyframes ledFault {
    0%, 12%, 24%, 36%, 48% { opacity: 1; }
    6%, 18%, 30%, 42%, 55%, 100% { opacity: 0.12; }
  }
  .g-title {
    font-weight: 700;
    font-size: 0.86rem;
    color: var(--text);
  }
  .btn-list li {
    display: grid;
    grid-template-columns: 128px 1fr;
    align-items: baseline;
    gap: 10px;
    padding-top: 8px;
    border-top: 1px solid rgba(148, 163, 184, 0.1);
  }
  .btn-list li:first-child {
    padding-top: 0;
    border-top: 0;
  }
  .btn-key {
    display: inline-block;
    font-size: 0.74rem;
    font-weight: 700;
    padding: 3px 8px;
    border-radius: 7px;
    background: rgba(56, 189, 248, 0.12);
    border: 1px solid rgba(56, 189, 248, 0.28);
    color: var(--accent);
    text-align: center;
  }

  @media (max-width: 980px) {
    .bento-3,
    .bento-2,
    .guide-grid {
      grid-template-columns: 1fr;
    }
  }
  @media (max-width: 640px) {
    .btn-list li {
      grid-template-columns: 1fr;
      gap: 4px;
    }
    .deck-main {
      flex-direction: column;
      align-items: flex-start;
    }
    .drop-deck {
      padding: 16px;
    }
  }
</style>
