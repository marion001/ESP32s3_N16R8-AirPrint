<script lang="ts">
  import { onMount } from 'svelte';
  import { device } from '../lib/device.svelte';
  import { wifiSignal } from '../lib/wifi-signal';
  import { i18n, t } from '../lib/i18n.svelte';
  let connected = $state<boolean | null>(null);
  let rssi = $state<unknown>(null);
  let ssid = $state('');
  let failed = $state(false);
  const signal = $derived(wifiSignal(connected, rssi));
  const signalLabel = $derived.by(() => {
    void i18n.lang;
    if (connected === false) return t('wifiDisconnected');
    if (signal.rssi === null) return t('wifiReading');
    if (signal.bars >= 4) return t('wifiStrong');
    if (signal.bars === 3) return t('wifiGood');
    if (signal.bars === 2) return t('wifiFair');
    return t('wifiWeak');
  });
  const printing = $derived(device.printer?.state === 'processing');

  onMount(() => {
    let stopped = false;
    let pending = false;
    let timer: ReturnType<typeof setTimeout>;
    let controller: AbortController | undefined;
    async function poll() {
      if (stopped || pending) return;
      clearTimeout(timer);
      if (!document.hidden && device.printer?.state !== 'processing') {
        pending = true;
        controller = new AbortController();
        const timeout = setTimeout(() => controller?.abort(), 4000);
        try {
          const response = await fetch('/api/wifi-signal', { cache: 'no-store', signal: controller.signal });
          if (!response.ok) throw new Error('Signal unavailable');
          const data = await response.json();
          if (!stopped) {
            connected = typeof data.connected === 'boolean' ? data.connected : null;
            rssi = data.rssi;
            ssid = typeof data.ssid === 'string' ? data.ssid : '';
            failed = false;
          }
        } catch {
          if (!stopped) {
            connected = null;
            rssi = null;
            ssid = '';
            failed = true;
          }
        } finally {
          clearTimeout(timeout);
          pending = false;
        }
      }
      if (!stopped) timer = setTimeout(poll, 15000);
    }
    const visible = () => {
      if (!document.hidden) void poll();
    };
    document.addEventListener('visibilitychange', visible);
    void poll();
    return () => {
      stopped = true;
      clearTimeout(timer);
      controller?.abort();
      document.removeEventListener('visibilitychange', visible);
    };
  });
</script>

<section class="card wifi-meter" class:weak={signal.weak} aria-label={t('wifiKicker')}>
  <div class="meter-head">
    <span class="kicker">{t('wifiKicker')}</span>
    <a class="cfg" href="#/setup">{t('wifiChange')}</a>
  </div>
  <div class="meter-row">
    <span class="bars" aria-hidden="true">
      {#each [1, 2, 3, 4] as bar}
        <span class:active={bar <= signal.bars} style:height={5 + bar * 4 + 'px'}></span>
      {/each}
    </span>
    <div class="grow">
      <div class="lbl-row">
        <span class="lbl">{signalLabel}</span>
        {#if ssid}<span class="ssid ellipsis" title={ssid}>{ssid}</span>{/if}
      </div>
      <div class="sub mono">
        {#if signal.rssi !== null}{t('wifiBars', { rssi: signal.rssi, bars: signal.bars })}{:else if failed}{t('wifiRetry')}{:else}{t('wifiMeasuring')}{/if}
      </div>
    </div>
  </div>
  {#if signal.weak}
    <p class="warn-note">{t('wifiWeakWarn')}</p>
  {:else if printing && signal.rssi !== null}
    <p class="hint-note">{t('wifiPausedHint')}</p>
  {/if}
</section>

<style>
  .wifi-meter {
    padding: 15px 16px;
    display: grid;
    gap: 10px;
    align-content: start;
  }
  .meter-head {
    display: flex;
    justify-content: space-between;
    align-items: center;
    gap: 8px;
  }
  .kicker {
    font-size: 0.68rem;
    font-weight: 700;
    letter-spacing: 0.08em;
    color: var(--muted);
  }
  .meter-row {
    display: flex;
    align-items: center;
    gap: 12px;
  }
  .bars {
    display: inline-flex;
    gap: 3px;
    align-items: flex-end;
    height: 22px;
    flex: none;
  }
  .bars span {
    display: block;
    width: 5px;
    border-radius: 99px;
    background: rgba(148, 163, 184, 0.22);
  }
  .bars span.active {
    background: linear-gradient(180deg, #34d399, #06b6d4);
    box-shadow: 0 0 8px rgba(52, 211, 153, 0.4);
  }
  .lbl-row {
    display: flex;
    align-items: center;
    gap: 7px;
    flex-wrap: wrap;
  }
  .lbl {
    font-weight: 700;
    font-size: 0.94rem;
    color: var(--ok);
    line-height: 1.2;
  }
  .ssid {
    font-size: 0.78rem;
    font-weight: 600;
    color: var(--text);
    padding: 2px 8px;
    border-radius: 999px;
    background: rgba(56, 189, 248, 0.14);
    border: 1px solid rgba(56, 189, 248, 0.28);
    max-width: 100%;
  }
  .sub {
    font-size: 0.78rem;
    color: var(--muted);
    margin-top: 2px;
  }
  .cfg {
    font-size: 0.75rem;
    font-weight: 600;
    text-decoration: none;
    padding: 4px 10px;
    border-radius: 8px;
    background: rgba(30, 41, 59, 0.75);
    border: 1px solid var(--border);
    color: var(--accent);
    white-space: nowrap;
  }
  .cfg:hover {
    border-color: rgba(56, 189, 248, 0.45);
    color: #fff;
  }
  .weak {
    border-color: rgba(251, 191, 36, 0.45);
  }
  .weak .lbl {
    color: var(--warn);
  }
  .weak .bars span.active {
    background: var(--warn);
    box-shadow: 0 0 8px rgba(251, 191, 36, 0.45);
  }
  .warn-note {
    font-size: 0.8rem;
    color: var(--warn);
  }
  .hint-note {
    font-size: 0.76rem;
    color: var(--muted);
  }
</style>
