<script lang="ts">
  import Printer from '@lucide/svelte/icons/printer';
  import ScanLine from '@lucide/svelte/icons/scan-line';
  import FolderOpen from '@lucide/svelte/icons/folder-open';
  import Layers from '@lucide/svelte/icons/layers';
  import ChevronRight from '@lucide/svelte/icons/chevron-right';
  import Volume2 from '@lucide/svelte/icons/volume-2';
  import VolumeX from '@lucide/svelte/icons/volume-x';
  import { device } from '../lib/device.svelte';
  import { files } from '../lib/files.svelte';
  import { work } from '../lib/process.svelte';

  let {
    current,
    home,
    firmware = '…',
    audioSupported,
    audioEnabled,
    audioReady,
    audioPending,
    toggleAudio,
  }: {
    current: string;
    home: boolean;
    firmware?: string;
    audioSupported: boolean;
    audioEnabled: boolean;
    audioReady: boolean;
    audioPending: boolean;
    toggleAudio: () => void;
  } = $props();

  const hasScanner = $derived(Boolean(device.scan?.scanner));

  const printerLine = $derived.by(() => {
    const p = device.printer;
    if (!device.loaded) return 'Đang kết nối…';
    if (!p) return 'Không sẵn sàng';
    if (!p.connected) return p.reasons.includes('other-error') ? p.message : 'Chưa cắm USB';
    const job = p.jobs.find((j) => j.id === p.active);
    if (job && job.state === 'processing') return `Đang in · trang ${job.pages + 1}`;
    if (device.scan?.state === 'scanning') return 'Đang quét';
    const low = p.supplies.find((s) => s.level >= 0 && s.level <= 10);
    if (p.reasons.some((r) => r.endsWith('-error'))) return p.message;
    return low ? `Sẵn sàng · ${low.name} sắp hết` : 'Sẵn sàng in';
  });

  const scanLine = $derived.by(() => {
    const s = device.scan;
    if (!s || !s.scanner) return '';
    if (s.state === 'scanning') return s.lines ? 'Đang quét…' : 'Đang khởi động…';
    return 'Sẵn sàng';
  });

  const items = $derived([
    { id: 'printer', label: 'Máy in', icon: Printer, line: printerLine, desc: 'Điều khiển lệnh in, thả tệp & in trang thử' },
    ...(hasScanner
      ? [{ id: 'scanner', label: 'Quét tài liệu', icon: ScanLine, line: scanLine, desc: 'Quét từ máy quét gắn USB' }]
      : []),
    {
      id: 'files',
      label: 'Kho tệp',
      icon: FolderOpen,
      badge: files.loaded && files.list.length ? String(files.list.length) : '',
      line: files.loaded ? `${files.list.length} tệp` : '…',
      desc: 'Quản lý PDF và ảnh lưu trên trình duyệt',
    },
    {
      id: 'process',
      label: 'Biên tập',
      icon: Layers,
      badge: work.items.length ? String(work.items.length) : '',
      line: work.items.length ? `${work.items.length} trang` : 'Trống',
      desc: 'Xoay, cắt viền, ghép CCCD/thẻ, xuất PDF',
    },
  ]);

  const tone = $derived.by(() => {
    const p = device.printer;
    if (!device.online) return 'err';
    if (!p?.connected) return 'warn';
    if (p.state === 'processing' || device.scan?.state === 'scanning') return 'busy';
    return 'ok';
  });

  const toneText = $derived(
    !device.online ? 'Mất kết nối' : tone === 'busy' ? 'Đang hoạt động' : tone === 'warn' ? 'Chưa cắm USB' : 'Sẵn sàng',
  );

  function reloadPage(e: MouseEvent) {
    e.preventDefault();
    if (location.pathname !== '/' || location.hash) {
      history.replaceState(null, '', '/');
    }
    location.reload();
  }
</script>

<header class="sidebar" class:home aria-label="Điều hướng chính">
  <div class="nav-wrap">
    <div class="nav-glass">
      <a class="brand" href="/" onclick={reloadPage} title="Tải lại trang">
        <div class="mark" aria-hidden="true">
          <Printer size={18} strokeWidth={2.2} />
        </div>
        <div class="grow">
          <div class="brand-name">AirPrint ESP</div>
          <div class="brand-sub ellipsis">{device.printer?.name || 'Canon LBP2900'}</div>
        </div>
      </a>

      {#if home}
        <span class="pill {tone}">
          <span class="dot"></span>{toneText}
        </span>
      {/if}

      <nav class="tabs" aria-label="Chức năng">
        {#each items as it (it.id)}
          {@const Icon = it.icon}
          <a href={'#/' + it.id} class:on={current === it.id} aria-current={current === it.id ? 'page' : undefined}>
            <span class="ic"><Icon size={home ? 21 : 16} /></span>
            <span class="txt">
              <span class="label">
                {it.label}
                {#if !home && it.badge}<span class="cnt">{it.badge}</span>{/if}
              </span>
              {#if home}
                <span class="desc ellipsis">{it.desc}</span>
                <span class="state">{it.line}</span>
              {/if}
            </span>
            {#if home}<ChevronRight size={18} class="chev" />{/if}
          </a>
        {/each}
      </nav>

      <div class="utils">
        <a class="util" href="/setup">Wi-Fi</a>
        <a class="util" href="/network">IP</a>
        <a class="util" href="/update">OTA</a>
        <a class="util" href="/diagnostics">Nhật ký</a>
        {#if audioSupported}
          <button
            class="util audio-btn"
            class:active={audioEnabled}
            type="button"
            onclick={toggleAudio}
            disabled={audioPending && !audioEnabled}
            title={audioEnabled ? 'Tắt âm báo' : 'Bật âm báo hoàn tất'}
          >
            {#if audioEnabled}<Volume2 size={14} />{:else}<VolumeX size={14} />{/if}
            <span>{audioEnabled ? 'Âm: Bật' : 'Âm: Tắt'}</span>
          </button>
        {/if}
      </div>
    </div>

    {#if audioSupported && audioEnabled && !audioReady}
      <p class="audio-note small">Đã lưu âm báo · Chạm bất kỳ đâu trên trang để trình duyệt kích hoạt tiếng.</p>
    {/if}

    {#if home}
      <div class="home-foot">
        <span class="small muted">AIRPRINT ESP · Phiên Bản: <span class="mono">{firmware}</span></span>
        <span class="small muted">
          code by: <a href="https://www.facebook.com/TWFyaW9uMDAx" target="_blank" rel="noopener noreferrer">Vũ Tuyển</a> ·
          <a href="https://github.com/marion001/ESP32s3_N16R8-AirPrint" target="_blank" rel="noopener noreferrer">GitHub</a>
        </span>
      </div>
    {/if}
  </div>
</header>

<style>
  .sidebar {
    position: sticky;
    top: 0;
    z-index: 30;
    padding: 14px 24px 6px;
  }
  .nav-wrap {
    max-width: 1120px;
    margin: 0 auto;
  }
  .nav-glass {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 14px;
    flex-wrap: wrap;
    padding: 9px 14px;
    border-radius: 18px;
    background: rgba(15, 23, 42, 0.78);
    border: 1px solid rgba(148, 163, 184, 0.18);
    backdrop-filter: blur(20px);
    -webkit-backdrop-filter: blur(20px);
    box-shadow: 0 12px 32px -8px rgba(0, 0, 0, 0.55);
  }
  .brand {
    display: flex;
    align-items: center;
    gap: 10px;
    min-width: 0;
    text-decoration: none;
    color: inherit;
  }
  .mark {
    display: grid;
    place-items: center;
    width: 36px;
    height: 36px;
    border-radius: 11px;
    background: var(--accent-grad);
    color: #fff;
    flex: none;
    box-shadow: 0 0 22px -2px rgba(56, 189, 248, 0.55);
  }
  .brand-name {
    font-weight: 800;
    font-size: 0.94rem;
    letter-spacing: -0.02em;
    color: #fff;
    line-height: 1.15;
  }
  .brand-sub {
    font-size: 0.74rem;
    color: var(--muted);
    max-width: 170px;
  }
  .tabs {
    display: inline-flex;
    align-items: center;
    gap: 4px;
    padding: 4px;
    border-radius: 13px;
    background: rgba(2, 6, 23, 0.6);
    border: 1px solid rgba(148, 163, 184, 0.13);
  }
  .tabs a {
    display: inline-flex;
    align-items: center;
    gap: 7px;
    padding: 7px 14px;
    border-radius: 9px;
    color: var(--muted);
    text-decoration: none;
    font-weight: 600;
    font-size: 0.86rem;
    transition: background 0.14s, color 0.14s, box-shadow 0.14s;
  }
  .tabs a:hover {
    color: #fff;
    background: rgba(30, 41, 59, 0.6);
  }
  .tabs a.on {
    background: var(--accent-grad);
    color: #fff;
    box-shadow: 0 4px 16px -3px rgba(6, 182, 212, 0.55);
  }
  .ic {
    display: grid;
    place-items: center;
    flex: none;
  }
  .cnt {
    font-size: 0.72rem;
    padding: 1px 6px;
    border-radius: 999px;
    background: rgba(255, 255, 255, 0.14);
    margin-left: 4px;
  }
  .utils {
    display: flex;
    align-items: center;
    gap: 6px;
    flex-wrap: wrap;
  }
  .util {
    display: inline-flex;
    align-items: center;
    gap: 5px;
    padding: 6px 11px;
    border-radius: 9px;
    border: 1px solid rgba(148, 163, 184, 0.16);
    background: rgba(30, 41, 59, 0.68);
    color: #cbd5e1;
    text-decoration: none;
    font-size: 0.8rem;
    font-weight: 600;
    cursor: pointer;
    transition: border-color 0.14s, color 0.14s, background 0.14s;
  }
  .util:hover {
    border-color: rgba(56, 189, 248, 0.45);
    color: #fff;
    background: rgba(51, 65, 85, 0.78);
  }
  .audio-btn.active {
    border-color: rgba(56, 189, 248, 0.48);
    background: var(--accent-soft);
    color: var(--accent);
  }
  .audio-note {
    color: var(--warn);
    margin-top: 8px;
    text-align: right;
  }

  /* Mobile home launcher */
  .home {
    position: static;
    padding: 18px 14px 28px;
    padding-top: max(18px, env(safe-area-inset-top));
    flex: 1;
  }
  .home .nav-glass {
    flex-direction: column;
    align-items: stretch;
    padding: 16px;
    gap: 14px;
  }
  .home .brand-sub {
    max-width: none;
  }
  .home .tabs {
    flex-direction: column;
    align-items: stretch;
    padding: 0;
    border: 0;
    background: transparent;
    gap: 10px;
  }
  .home .tabs a {
    display: flex;
    padding: 14px;
    border-radius: 14px;
    background: rgba(2, 6, 23, 0.55);
    border: 1px solid rgba(148, 163, 184, 0.16);
    color: var(--text);
    gap: 13px;
  }
  .home .ic {
    width: 42px;
    height: 42px;
    border-radius: 12px;
    background: var(--accent-soft);
    color: var(--accent);
  }
  .txt {
    display: grid;
    min-width: 0;
    flex: 1;
  }
  .desc {
    font-size: 0.8rem;
    color: var(--muted);
    font-weight: 450;
  }
  .state {
    font-size: 0.76rem;
    font-weight: 600;
    color: var(--accent);
    margin-top: 2px;
  }
  .home :global(.chev) {
    color: var(--muted);
    flex: none;
  }
  .home .utils {
    display: grid;
    grid-template-columns: repeat(2, 1fr);
    gap: 8px;
  }
  .home .util {
    justify-content: center;
    padding: 10px;
  }
  .home-foot {
    margin-top: 14px;
    display: grid;
    gap: 4px;
    text-align: center;
  }
  .home-foot a {
    color: var(--accent);
    text-decoration: none;
    font-weight: 600;
  }
</style>
