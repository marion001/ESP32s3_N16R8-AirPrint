<script lang="ts">
  import { onMount, type Component } from 'svelte';
  import { AudioAlerts } from './lib/audio-alerts';
  import ArrowLeft from '@lucide/svelte/icons/arrow-left';
  import Printer from '@lucide/svelte/icons/printer';
  import ScanLine from '@lucide/svelte/icons/scan-line';
  import FolderOpen from '@lucide/svelte/icons/folder-open';
  import Layers from '@lucide/svelte/icons/layers';
  import Sidebar from './components/Sidebar.svelte';
  import Toasts from './components/Toasts.svelte';
  import PrintDialog from './components/PrintDialog.svelte';
  import Viewer from './components/Viewer.svelte';
  import FilePicker from './components/FilePicker.svelte';
  import PrinterView from './views/PrinterView.svelte';
  import FilesView from './views/FilesView.svelte';
  import ProcessView from './views/ProcessView.svelte';
  import { connect, device, onState } from './lib/device.svelte';
  import { loadFiles } from './lib/files.svelte';
  import { loadWork } from './lib/process.svelte';
  import { ui, toast } from './lib/ui.svelte';

  const ROUTES = ['printer', 'scanner', 'files', 'process'] as const;
  type Route = (typeof ROUTES)[number];
  const TITLES: Record<Route, string> = {
    printer: 'Máy in',
    scanner: 'Quét tài liệu',
    files: 'Kho tệp',
    process: 'Biên tập trang',
  };

  const hasScanner = $derived(Boolean(device.scan?.scanner));
  let ScannerComp = $state.raw<Component | null>(null);
  let scanSyncReady = false;

  $effect(() => {
    if (hasScanner && !scanSyncReady) {
      scanSyncReady = true;
      void import('./lib/scan.svelte').then((m) => m.initScanSync());
    }
  });

  $effect(() => {
    if (hasScanner && current === 'scanner' && !ScannerComp) {
      void import('./views/ScannerView.svelte').then((m) => {
        ScannerComp = m.default;
      });
    }
  });

  const dockItems = $derived([
    { id: 'printer' as Route, label: 'In', icon: Printer },
    ...(hasScanner ? [{ id: 'scanner' as Route, label: 'Quét', icon: ScanLine }] : []),
    { id: 'files' as Route, label: 'Tệp', icon: FolderOpen },
    { id: 'process' as Route, label: 'Xử lý', icon: Layers },
  ]);

  let audioEnabled = $state(false);
  let audioPending = $state(false);
  let audioReady = $state(false);
  let nextSound = 0;
  const audioSupported = typeof AudioContext !== 'undefined';
  const alerts = new AudioAlerts(() => localStorage, () => new AudioContext(), (state) => {
    audioEnabled = state.enabled;
    audioReady = state.ready;
    audioPending = state.pending;
    if (!state.ready) nextSound = 0;
  });

  function chime(repeats: number) {
    const ctx = alerts.context;
    if (!audioEnabled || !ctx || ctx.state !== 'running') return;
    let start = Math.max(ctx.currentTime + 0.015, nextSound);
    for (let i = 0; i < repeats; i++) {
      for (const [frequency, delay] of [[880, 0], [660, 0.16]]) {
        const at = start + delay;
        const note = ctx.createOscillator();
        const level = ctx.createGain();
        note.frequency.value = frequency;
        level.gain.setValueAtTime(0, at);
        level.gain.linearRampToValueAtTime(0.14, at + 0.015);
        level.gain.exponentialRampToValueAtTime(0.001, at + 0.2);
        note.connect(level).connect(ctx.destination);
        note.onended = () => {
          note.disconnect();
          level.disconnect();
        };
        note.start(at);
        note.stop(at + 0.21);
      }
      start += 0.55;
    }
    nextSound = start;
  }

  async function toggleAudio() {
    if (audioEnabled) {
      alerts.setEnabled(false);
      return;
    }
    alerts.setEnabled(true);
    if (await alerts.activate()) {
      if (device.printer?.reasons.includes('media-empty-error')) chime(3);
    } else if (audioEnabled) {
      toast('Đã lưu âm báo. Chạm vào trang để trình duyệt cho phép phát tiếng.', 'error');
    }
  }

  onMount(() => {
    const unlock = () => {
      if (audioSupported && audioEnabled && !audioReady) void alerts.activate();
    };
    document.addEventListener('pointerdown', unlock, { capture: true, passive: true });
    document.addEventListener('keydown', unlock, true);
    return () => {
      document.removeEventListener('pointerdown', unlock, true);
      document.removeEventListener('keydown', unlock, true);
      alerts.dispose();
    };
  });

  onMount(() => {
    const unsubscribe = onState(({ printer: before }) => {
      const after = device.printer;
      if (!after) return;
      if (
        after.reasons.includes('other-error') &&
        after.message.startsWith('Máy in bị treo.') &&
        before?.message !== after.message
      )
        toast(after.message, 'error');
      if (!before) return;
      if (after.reasons.includes('media-empty-error') && !before.reasons.includes('media-empty-error')) chime(3);
      for (const job of after.jobs) {
        if (job.state === 'completed' && !before.jobs.some((old) => old.id === job.id && old.state === 'completed'))
          chime(1);
      }
    });
    return unsubscribe;
  });

  let firmware = $state('Đang đọc…');
  onMount(() => {
    fetch('/api/setup/status', { cache: 'no-store' })
      .then((r) => (r.ok ? r.json() : null))
      .then((j) => {
        firmware = j?.firmware || '—';
      })
      .catch(() => {
        firmware = '—';
      });
  });

  let hash = $state(location.hash);
  let narrow = $state(false);

  const route = $derived.by((): Route | null => {
    const r = hash.replace(/^#\/?/, '').split('/')[0];
    if (!(ROUTES as readonly string[]).includes(r)) return null;
    if (r === 'scanner' && !hasScanner) return 'printer';
    return r as Route;
  });
  const current = $derived<Route | null>(route ?? (narrow ? null : 'printer'));

  onMount(() => {
    const mq = matchMedia('(max-width: 760px)');
    narrow = mq.matches;
    mq.addEventListener('change', (e) => (narrow = e.matches));
    const onHash = () => (hash = location.hash);
    addEventListener('hashchange', onHash);
    connect();
    loadFiles();
    loadWork();
    return () => removeEventListener('hashchange', onHash);
  });

  $effect(() => {
    const devName = device.printer?.name?.trim();
    if (devName) {
      document.title = current && current !== 'printer' ? `${devName} · ${TITLES[current]}` : `${devName} · AirPrint ESP`;
    } else {
      document.title = current ? `${TITLES[current]} · AirPrint ESP` : 'AirPrint ESP';
    }
  });
</script>

<div class="app" class:home={narrow && !current}>
  <Sidebar
    {firmware}
    {audioSupported}
    {audioEnabled}
    {audioReady}
    {audioPending}
    {toggleAudio}
    current={current ?? ''}
    home={narrow && !current}
  />
  {#if current}
    <main>
      {#if narrow}
        <header class="topbar">
          <a class="m-back" href="#/" aria-label="Quay lại bảng chọn"><ArrowLeft size={19} /></a>
          <div class="grow ellipsis">
            <span class="m-brand">AIRPRINT ESP</span>
            <h1>{TITLES[current]}</h1>
          </div>
          {#if current === 'printer' && audioSupported}
            <button class="m-audio" class:on={audioEnabled} type="button" onclick={toggleAudio} disabled={audioPending && !audioEnabled}>
              {audioEnabled ? 'Âm báo: Bật' : 'Âm báo: Tắt'}
            </button>
          {/if}
        </header>
        {#if current === 'printer' && audioSupported && audioEnabled && !audioReady}
          <div class="audio-banner small">Đã lưu âm báo · Chạm bất kỳ đâu để kích hoạt tiếng.</div>
        {/if}
      {/if}

      <div class="content">
        {#if current === 'printer'}
          <PrinterView />
        {:else if current === 'scanner' && hasScanner && ScannerComp}
          <ScannerComp />
        {:else if current === 'files'}
          <FilesView />
        {:else}
          <ProcessView />
        {/if}
      </div>

      <footer class="copyright">
        <span class="credit-line">
          <b class="brand-foot">AIRPRINT ESP</b> · Phiên Bản: <span class="mono">{firmware}</span> · code by:
          <a href="https://www.facebook.com/TWFyaW9uMDAx" target="_blank" rel="noopener noreferrer">Vũ Tuyển</a>
          ·
          <a class="src-link" href="https://github.com/marion001/ESP32s3_N16R8-AirPrint" target="_blank" rel="noopener noreferrer">GitHub Source</a>
        </span>
        <span class="foot-links">
          <a href="/setup">Wi-Fi</a> · <a href="/network">Địa chỉ IP</a> · <a href="/update">OTA GitHub</a> · <a href="/diagnostics">Nhật ký</a>
        </span>
      </footer>

      {#if narrow}
        <nav class="mobile-dock" style:grid-template-columns={`repeat(${dockItems.length}, 1fr)`} aria-label="Điều hướng nhanh">
          {#each dockItems as d (d.id)}
            {@const Icon = d.icon}
            <a href={'#/' + d.id} class:on={current === d.id}>
              <Icon size={18} />
              <span>{d.label}</span>
            </a>
          {/each}
        </nav>
      {/if}
    </main>
  {/if}
</div>

{#if ui.printFile}
  <PrintDialog file={ui.printFile} onclose={() => (ui.printFile = null)} />
{/if}
{#if ui.viewFile}
  <Viewer file={ui.viewFile} onclose={() => (ui.viewFile = null)} />
{/if}
{#if ui.picker}
  <FilePicker {...ui.picker} onclose={() => (ui.picker = null)} />
{/if}
<Toasts />

<style>
  .app {
    display: flex;
    flex-direction: column;
    min-height: 100%;
  }
  main {
    min-width: 0;
    flex: 1;
    display: flex;
    flex-direction: column;
  }
  .content {
    width: 100%;
    max-width: 1120px;
    margin: 0 auto;
    padding: 20px 24px 36px;
    flex: 1;
  }
  .copyright {
    display: flex;
    flex-wrap: wrap;
    justify-content: space-between;
    align-items: center;
    gap: 10px;
    max-width: 1120px;
    width: 100%;
    margin: 0 auto;
    padding: 16px 24px 28px;
    border-top: 1px solid var(--border);
    color: var(--muted);
    font-size: 0.8rem;
  }
  .brand-foot {
    color: var(--text);
  }
  .credit-line a {
    color: var(--accent);
    text-decoration: none;
    font-weight: 600;
  }
  .credit-line .src-link {
    color: var(--accent-2);
  }
  .credit-line a:hover,
  .foot-links a:hover {
    text-decoration: underline;
    color: var(--accent);
  }
  .foot-links a {
    color: var(--muted);
    text-decoration: none;
    font-weight: 600;
  }
  .topbar {
    position: sticky;
    top: 0;
    z-index: 20;
    display: flex;
    align-items: center;
    gap: 10px;
    padding: 10px 14px;
    padding-top: max(10px, env(safe-area-inset-top));
    background: rgba(7, 11, 20, 0.88);
    backdrop-filter: blur(18px);
    -webkit-backdrop-filter: blur(18px);
    border-bottom: 1px solid var(--border);
  }
  .m-back {
    display: grid;
    place-items: center;
    width: 34px;
    height: 34px;
    border-radius: 10px;
    background: rgba(30, 41, 59, 0.72);
    border: 1px solid var(--border);
    color: var(--text);
    text-decoration: none;
    flex: none;
  }
  .m-brand {
    display: block;
    font-size: 0.66rem;
    font-weight: 700;
    letter-spacing: 0.12em;
    color: var(--accent);
  }
  .topbar h1 {
    font-size: 1.02rem;
    line-height: 1.2;
  }
  .m-audio {
    border: 1px solid var(--border);
    background: rgba(30, 41, 59, 0.72);
    color: var(--muted);
    border-radius: 9px;
    padding: 6px 10px;
    font-size: 0.78rem;
    font-weight: 600;
    cursor: pointer;
  }
  .m-audio.on {
    border-color: rgba(56, 189, 248, 0.45);
    background: var(--accent-soft);
    color: var(--accent);
  }
  .audio-banner {
    background: var(--warn-soft);
    color: var(--warn);
    padding: 8px 14px;
    font-weight: 600;
    border-bottom: 1px solid var(--border);
  }
  .mobile-dock {
    position: sticky;
    bottom: 0;
    z-index: 20;
    display: grid;
    background: rgba(7, 11, 20, 0.92);
    backdrop-filter: blur(18px);
    -webkit-backdrop-filter: blur(18px);
    border-top: 1px solid var(--border);
    padding: 7px 10px calc(7px + env(safe-area-inset-bottom));
    gap: 6px;
  }
  .mobile-dock a {
    display: grid;
    justify-items: center;
    gap: 3px;
    padding: 7px 4px;
    border-radius: 11px;
    color: var(--muted);
    text-decoration: none;
    font-size: 0.72rem;
    font-weight: 600;
  }
  .mobile-dock a.on {
    background: var(--accent-grad);
    color: #fff;
    box-shadow: 0 4px 16px -3px rgba(6, 182, 212, 0.5);
  }
  @media (max-width: 760px) {
    .app:not(.home) :global(.sidebar) {
      display: none;
    }
    .content {
      padding: 16px 14px 24px;
    }
    .copyright {
      padding: 14px 14px 18px;
    }
  }
</style>
