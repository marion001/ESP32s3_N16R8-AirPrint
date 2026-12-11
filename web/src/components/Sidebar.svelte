<script lang="ts">
  import Printer from '@lucide/svelte/icons/printer';
  import ScanLine from '@lucide/svelte/icons/scan-line';
  import FolderOpen from '@lucide/svelte/icons/folder-open';
  import Layers from '@lucide/svelte/icons/layers';
  import ChevronRight from '@lucide/svelte/icons/chevron-right';
  import { device } from '../lib/device.svelte';
  import { files } from '../lib/files.svelte';
  import { work } from '../lib/process.svelte';
  import { scanProgress } from '../lib/scan.svelte';

  let { current, home, firmware = 'Đang đọc…', audioSupported, audioEnabled, audioReady, audioPending, toggleAudio }:
    { current: string; home: boolean; firmware?: string; audioSupported: boolean;
      audioEnabled: boolean; audioReady: boolean; audioPending: boolean; toggleAudio: () => void } = $props();

  const printerLine = $derived.by(() => {
    const p = device.printer;
    if (!device.loaded) return 'Connecting…';
    if (!p) return 'Unavailable';
    if (!p.connected) return p.reasons.includes('other-error') ? p.message : 'Chưa cắm máy in';
    const job = p.jobs.find((j) => j.id === p.active);
    if (job && job.state === 'processing') return `Printing · page ${job.pages + 1}`;
    if (device.scan?.state === 'scanning') return 'Busy scanning';
    const low = p.supplies.find((s) => s.level >= 0 && s.level <= 10);
    if (p.reasons.some((r) => r.endsWith('-error'))) return p.message;
    return low ? `Ready · ${low.name} ink low` : 'Ready';
  });

  const scanLine = $derived.by(() => {
    const s = device.scan;
    if (!device.loaded) return 'Connecting…';
    if (!s || !s.scanner) return 'No scanner';
    if (s.state === 'scanning') return s.lines ? `Scanning · ${Math.round(scanProgress(s) * 100)}%` : 'Warming up…';
    return 'Ready';
  });

  const items = $derived([
    { id: 'printer', label: 'Trang in', icon: Printer, line: printerLine, desc: 'Trạng thái, lệnh in và gửi tệp nhanh' },
    { id: 'scanner', label: 'Quét tài liệu', icon: ScanLine, line: scanLine, desc: 'Quét ảnh và tài liệu từ máy quét' },
    {
      id: 'files',
      label: 'Tệp của bạn',
      icon: FolderOpen,
      line: files.loaded ? `${files.list.length} file${files.list.length === 1 ? '' : 's'}` : '…',
      desc: 'Quản lý bản tải lên và bản quét đã lưu',
    },
    {
      id: 'process',
      label: 'Xử lý tài liệu',
      icon: Layers,
      line: work.items.length ? `${work.items.length} page${work.items.length === 1 ? '' : 's'}` : 'Empty',
      desc: 'Xoay, cắt viền, ghép giấy tờ, xuất PDF',
    },
  ]);

  const tone = $derived.by(() => {
    const p = device.printer;
    if (!device.online) return 'err';
    if (!p?.connected) return 'warn';
    if (p.state === 'processing' || device.scan?.state === 'scanning') return 'busy';
    return 'ok';
  });
</script>

<nav class="sidebar" class:home aria-label="Điều hướng chính">
  <div class="nav-inner">
    <div class="brand">
      <div class="logo"><Printer size={20} strokeWidth={2} /></div>
      <div class="grow">
        <div class="name ellipsis">AirPrint ESP</div>
        <div class="model ellipsis">{device.printer?.name || 'Trạm in không dây'}</div>
      </div>
      {#if !home}
        <span class="pill {tone} mobile-hide">
          <span class="dot"></span>
          {device.online ? (tone === 'busy' ? 'Working' : tone === 'warn' ? 'No printer' : 'Online') : 'Reconnecting…'}
        </span>
      {/if}
    </div>

    {#if home}
      <p class="hello">Chọn chức năng</p>
    {/if}

    <ul class="tabs">
      {#each items as it (it.id)}
        {@const Icon = it.icon}
        <li>
          <a href={'#/' + it.id} class:on={current === it.id} aria-current={current === it.id ? 'page' : undefined}>
            <span class="ic"><Icon size={home ? 22 : 17} /></span>
            <span class="txt">
              <span class="label">{it.label}</span>
              {#if home}
                <span class="line ellipsis">{it.desc}</span>
                <span class="status ellipsis">{it.line}</span>
              {/if}
            </span>
            {#if home}<ChevronRight size={18} class="chev" />{/if}
          </a>
        </li>
      {/each}
    </ul>

    <div class="utils">
      <a class="util" href="/setup">Wi-Fi</a>
      <a class="util" href="/network">IP</a>
      <a class="util" href="/update">Cập nhật</a>
      <a class="util" href="/diagnostics">Nhật ký</a>
      {#if audioSupported}
        <button class="util audio-btn" class:active={audioEnabled} type="button" onclick={toggleAudio} disabled={audioPending && !audioEnabled}>
          {audioEnabled ? 'Tắt âm báo' : 'Bật âm báo'}
        </button>
      {/if}
    </div>

    {#if audioSupported && audioEnabled && !audioReady}
      <p class="muted small audio-note">Đã lưu âm báo · Chạm vào trang để kích hoạt tiếng.</p>
    {/if}

    {#if home}
      <div class="foot">
        <p class="muted small">AirPrint ESP · Firmware {firmware}</p>
        <span class="pill {tone}">
          <span class="dot"></span>
          {device.online ? (tone === 'busy' ? 'Working' : tone === 'warn' ? 'No printer' : 'Online') : 'Reconnecting…'}
        </span>
      </div>
    {/if}
  </div>
</nav>

<style>
  .sidebar {
    position: sticky;
    top: 0;
    z-index: 20;
    background: rgba(255, 255, 255, 0.88);
    backdrop-filter: blur(14px);
    -webkit-backdrop-filter: blur(14px);
    border-bottom: 1px solid var(--border);
  }
  .nav-inner {
    max-width: 1120px;
    margin: 0 auto;
    padding: 12px 24px;
    display: flex;
    align-items: center;
    gap: 18px;
    flex-wrap: wrap;
  }
  .brand {
    display: flex;
    align-items: center;
    gap: 11px;
    min-width: 0;
  }
  .logo {
    display: grid;
    place-items: center;
    width: 38px;
    height: 38px;
    border-radius: 11px;
    background: linear-gradient(135deg, #2563eb, #1e40af);
    color: #fff;
    flex: none;
    box-shadow: 0 4px 12px rgba(37, 99, 235, 0.28);
  }
  .name {
    font-weight: 800;
    font-size: 0.98rem;
    letter-spacing: -0.02em;
  }
  .model {
    font-size: 0.76rem;
    color: var(--muted);
  }
  .tabs {
    list-style: none;
    margin: 0;
    padding: 4px;
    display: flex;
    align-items: center;
    gap: 4px;
    background: var(--surface-2);
    border: 1px solid var(--border);
    border-radius: 12px;
  }
  .tabs a {
    display: inline-flex;
    align-items: center;
    gap: 7px;
    padding: 7px 13px;
    border-radius: 9px;
    color: var(--muted);
    text-decoration: none;
    font-weight: 600;
    font-size: 0.88rem;
    transition: background 0.14s, color 0.14s, box-shadow 0.14s;
  }
  .tabs a:hover {
    color: var(--text);
  }
  .tabs a.on {
    background: var(--surface);
    color: var(--accent);
    box-shadow: 0 1px 3px rgba(24, 24, 27, 0.08);
  }
  .ic {
    display: grid;
    place-items: center;
    flex: none;
  }
  .utils {
    margin-left: auto;
    display: flex;
    align-items: center;
    gap: 6px;
    flex-wrap: wrap;
  }
  .util {
    display: inline-flex;
    align-items: center;
    padding: 6px 11px;
    border-radius: 8px;
    border: 1px solid var(--border);
    background: var(--surface);
    color: var(--muted);
    text-decoration: none;
    font-size: 0.82rem;
    font-weight: 600;
    cursor: pointer;
    transition: border-color 0.14s, color 0.14s, background 0.14s;
  }
  .util:hover {
    border-color: var(--border-strong);
    color: var(--text);
    background: var(--surface-2);
  }
  .audio-btn.active {
    border-color: rgba(37, 99, 235, 0.3);
    background: var(--accent-soft);
    color: var(--accent);
  }
  .audio-note {
    flex-basis: 100%;
    text-align: right;
  }

  /* Mobile home screen */
  .home {
    position: static;
    border-bottom: 0;
    background: transparent;
    backdrop-filter: none;
    flex: 1;
  }
  .home .nav-inner {
    flex-direction: column;
    align-items: stretch;
    gap: 14px;
    padding: 22px 16px 32px;
    padding-top: max(22px, env(safe-area-inset-top));
  }
  .home .brand {
    padding-bottom: 4px;
  }
  .home .name {
    font-size: 1.15rem;
  }
  .hello {
    font-size: 1.35rem;
    font-weight: 800;
    letter-spacing: -0.025em;
    margin: 4px 2px 2px;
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
    background: var(--surface);
    border: 1px solid var(--border);
    box-shadow: var(--shadow);
    border-radius: var(--radius);
    padding: 15px;
    gap: 14px;
    color: var(--text);
  }
  .home .ic {
    width: 44px;
    height: 44px;
    border-radius: 12px;
    background: var(--accent-soft);
    color: var(--accent);
  }
  .txt {
    display: grid;
    min-width: 0;
    flex: 1;
  }
  .home .label {
    font-size: 1.02rem;
    font-weight: 700;
  }
  .line {
    font-size: 0.82rem;
    color: var(--muted);
    font-weight: 450;
  }
  .status {
    font-size: 0.8rem;
    font-weight: 700;
    color: var(--accent);
    margin-top: 2px;
  }
  .home :global(.chev) {
    color: var(--muted);
    flex: none;
  }
  .home .utils {
    margin-left: 0;
    display: grid;
    grid-template-columns: repeat(2, 1fr);
    gap: 8px;
    margin-top: 4px;
  }
  .home .util {
    justify-content: center;
    padding: 11px 12px;
    font-size: 0.88rem;
  }
  .home .audio-note {
    text-align: left;
  }
  .foot {
    margin-top: 8px;
    display: flex;
    justify-content: space-between;
    align-items: center;
    gap: 10px;
    padding-top: 12px;
    border-top: 1px solid var(--border);
  }
  @media (min-width: 761px) {
    .hello {
      display: none;
    }
  }
  @media (max-width: 1020px) {
    .utils {
      margin-left: 0;
    }
  }
</style>
