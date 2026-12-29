<script lang="ts">
  import { onDestroy } from 'svelte';
  import Wifi from '@lucide/svelte/icons/wifi';
  import Network from '@lucide/svelte/icons/network';
  import CloudDownload from '@lucide/svelte/icons/cloud-download';
  import Terminal from '@lucide/svelte/icons/terminal';
  import RefreshCw from '@lucide/svelte/icons/refresh-cw';
  import Download from '@lucide/svelte/icons/download';
  import LoaderCircle from '@lucide/svelte/icons/loader-circle';
  import Trash2 from '@lucide/svelte/icons/trash-2';
  import { locale, localizeServerMessage, t } from '../lib/i18n.svelte';
  import { toast } from '../lib/ui.svelte';

  export type SystemTab = 'setup' | 'network' | 'update' | 'diagnostics';
  let { tab }: { tab: SystemTab } = $props();

  let mesh = $state<{ connected: boolean; ssid: string; bssid?: string; channel?: number; rssi: number; mesh: boolean; meshState: string } | null>(null);
  let meshSaving = $state(false);
  let meshSeq = 0;
  async function loadMesh() {
    const seq = ++meshSeq;
    try {
      const r = await fetch('/api/wifi-signal', { cache: 'no-store' });
      if (!r.ok) return;
      const data = await r.json();
      if (seq === meshSeq && typeof data.mesh === 'boolean') mesh = data;
    } catch { /* Reassociation may briefly interrupt the network. */ }
  }

  async function meshCommand(action: 'on' | 'off' | 'scan') {
    meshSaving = true;
    try {
      const r = await fetch('/api/wifi-mesh', {
        method: 'POST', headers: {'Content-Type':'application/json'}, body: JSON.stringify({ action }),
      });
      if (!r.ok) throw new Error(r.status === 409 ? t('meshBusy') : t('meshError'));
      await loadMesh();
    } catch (e) { toast((e as Error).message, 'error'); }
    finally { meshSaving = false; }
  }

  // --- Wi-Fi Setup state ---
  let wifiStatus = $state<{ connected: boolean; ap: boolean; busy: boolean; pending: boolean; ip: string; ap_name: string } | null>(null);
  let networks = $state<{ ssid: string; rssi: number; channel: number }[]>([]);
  let scanningWifi = $state(false);
  let ssid = $state('');
  let password = $state('');
  let savingWifi = $state(false);
  let wifiMsg = $state('');
  let wifiResultUrl = $state('');

  // --- Network IP state ---
  let netData = $state<{ mode: 'dhcp' | 'static'; ip: string; mask: string; gateway: string; dns: string; current: string } | null>(null);
  let netMode = $state<'dhcp' | 'static'>('dhcp');
  let savingNet = $state(false);
  let netMsg = $state('');

  // --- OTA Update state ---
  let ota = $state<{
    current: string;
    latest: string;
    profile: string;
    model: string;
    auto: boolean;
    state: string;
    message: string;
    notes: string;
    busy: boolean;
    progress: number;
    available: boolean;
  } | null>(null);
  let otaWorking = $state(false);

  // --- Diagnostics Logs state ---
  let logText = $state('');
  let logStatus = $state('');
  let logAuto = $state(true);
  let logBusy = $state(false);

  let timer: ReturnType<typeof setInterval> | null = null;

  function stopTimer() {
    if (timer) {
      clearInterval(timer);
      timer = null;
    }
  }

  async function loadWifiStatus() {
    try {
      const r = await fetch('/api/setup/status', { cache: 'no-store' });
      if (r.ok) wifiStatus = await r.json();
    } catch {
      /* offline */
    }
  }

  async function scanWifi() {
    if (scanningWifi) return;
    scanningWifi = true;
    wifiMsg = '';
    try {
      const r = await fetch('/api/setup/scan', { cache: 'no-store' });
      const j = await r.json();
      if (!r.ok) throw new Error(j.message || `HTTP ${r.status}`);
      networks = Array.isArray(j.networks) ? j.networks : [];
    } catch (e) {
      wifiMsg = localizeServerMessage((e as Error).message);
      toast(wifiMsg, 'error');
    } finally {
      scanningWifi = false;
    }
  }

  async function submitWifi(e: Event) {
    e.preventDefault();
    if (!ssid.trim() || savingWifi) return;
    savingWifi = true;
    wifiMsg = '';
    wifiResultUrl = '';
    try {
      const r = await fetch('/api/setup', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ ssid: ssid.trim(), password, mode: 'dhcp' }),
      });
      const j = await r.json();
      if (!r.ok) throw new Error(j.message || `HTTP ${r.status}`);
      wifiMsg = localizeServerMessage(j.message || t('sysWifiConnecting'));
      password = '';
      toast(wifiMsg, 'ok');
    } catch (e) {
      wifiMsg = localizeServerMessage((e as Error).message);
      toast(wifiMsg, 'error');
    } finally {
      savingWifi = false;
    }
  }

  async function handoverWifi() {
    if (!confirm(t('sysWifiHandoverConfirm'))) return;
    try {
      const r = await fetch('/api/setup/handover', { method: 'POST' });
      const j = await r.json();
      if (!r.ok) throw new Error(j.message || `HTTP ${r.status}`);
      const msg = localizeServerMessage(j.message || t('sysOk'));
      toast(msg, 'ok');
      wifiMsg = j.message ? msg : '';
    } catch (e) {
      toast(localizeServerMessage((e as Error).message), 'error');
    }
  }

  async function loadNetwork() {
    try {
      const r = await fetch('/api/network', { cache: 'no-store' });
      if (r.ok) {
        const j = await r.json();
        netData = j;
        netMode = j.mode === 'static' ? 'static' : 'dhcp';
      }
    } catch {
      /* offline */
    }
  }

  async function saveNetwork(e: Event) {
    e.preventDefault();
    if (savingNet) return;
    savingNet = true;
    netMsg = '';
    try {
      const r = await fetch('/api/network', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ mode: netMode }),
      });
      const j = await r.json();
      if (!r.ok) throw new Error(j.message || `HTTP ${r.status}`);
      netMsg = localizeServerMessage(j.message || t('sysSaved'));
      toast(netMsg, 'ok');
    } catch (e) {
      netMsg = localizeServerMessage((e as Error).message);
      toast(netMsg, 'error');
    } finally {
      savingNet = false;
    }
  }

  async function loadOta() {
    try {
      const r = await fetch('/api/update', { cache: 'no-store' });
      if (r.ok) ota = await r.json();
    } catch {
      /* offline */
    }
  }

  async function otaAction(payload: Record<string, unknown>) {
    if (otaWorking) return;
    otaWorking = true;
    try {
      const r = await fetch('/api/update', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(payload),
      });
      const j = await r.json();
      if (!r.ok) throw new Error(j.message || `HTTP ${r.status}`);
      toast(localizeServerMessage(j.message || t('sysOk')), 'ok');
      await loadOta();
    } catch (e) {
      toast(localizeServerMessage((e as Error).message), 'error');
    } finally {
      otaWorking = false;
    }
  }

  async function loadLogs() {
    if (logBusy) return;
    logBusy = true;
    try {
      const r = await fetch('/diagnostics.txt', { cache: 'no-store' });
      if (!r.ok) throw new Error(`HTTP ${r.status}`);
      logText = await r.text();
      logStatus = t('sysLogsUpdated', {
        time: new Date().toLocaleTimeString(locale()),
      });
    } catch (e) {
      logStatus = t('sysLogsErr', { err: (e as Error).message });
    } finally {
      logBusy = false;
    }
  }

  $effect(() => {
    stopTimer();
    const cur = tab;
    if (cur === 'setup') {
      void loadWifiStatus().then(() => {
        if (!networks.length) void scanWifi();
      });
      void loadMesh();
      timer = setInterval(() => { void loadWifiStatus(); void loadMesh(); }, 4000);
    } else if (cur === 'network') {
      void loadNetwork();
    } else if (cur === 'update') {
      void loadOta();
      timer = setInterval(() => void loadOta(), 2500);
    } else if (cur === 'diagnostics') {
      void loadLogs();
      timer = setInterval(() => {
        if (logAuto) void loadLogs();
      }, 3000);
    }
  });

  onDestroy(stopTimer);
</script>

{#if tab === 'setup'}
  <div class="sys-wrap">
    <div class="sys-head">
      <span class="kicker mono">{t('sysWifiKicker')}</span>
      <h1><Wifi size={22} /> {t('sysWifiTitle')}</h1>
      <p class="muted small">{t('sysWifiDesc')}</p>
    </div>

    {#if wifiStatus}
      <div class="card card-pad info-strip">
        <span class="pill {wifiStatus.connected ? 'ok' : 'warn'}">
          <span class="dot"></span>
          {wifiStatus.connected
            ? t('sysWifiStatusConnected', { ip: wifiStatus.ip || '…' })
            : t('sysWifiStatusAp', { ap: wifiStatus.ap_name || 'AirPrint-ESP' })}
        </span>
      </div>
    {/if}

    {#if mesh}
      {@const running = ['pending','scanning','switching'].includes(mesh.meshState)}
      <section class="card card-pad form-grid">
        <h2>Wi-Fi Mesh</h2>
        {#if mesh.connected && mesh.bssid}
          <div class="row wrap small">
            <strong>{mesh.ssid}</strong>
            <span class="mono">BSSID {mesh.bssid}</span>
            <span>{t('meshChannel')} {mesh.channel}</span>
            <span>{mesh.rssi} dBm</span>
          </div>
        {/if}
        <label class="row wrap">
          <input type="checkbox" checked={mesh.mesh} disabled={meshSaving || running}
            onchange={(e) => { const on = e.currentTarget.checked; e.currentTarget.checked = !on; void meshCommand(on ? 'on' : 'off'); }} />
          {t('meshAuto')}
        </label>
        <p class="small muted">{t('meshHint')}</p>
        <div class="row wrap">
          <button type="button" class="btn" onclick={() => meshCommand('scan')}
            disabled={!mesh.connected || running || meshSaving || scanningWifi || wifiStatus?.busy || wifiStatus?.pending}>
            <RefreshCw size={16} /> {t('meshFind')}
          </button>
          <span class="small" role="status">
            {running ? t('meshRunning') : mesh.meshState === 'stay' ? t('meshStay') :
             mesh.meshState === 'connected' ? t('meshDone') : mesh.meshState === 'busy' ? t('meshBusy') :
             mesh.meshState === 'error' ? t('meshError') : ''}
          </span>
        </div>
      </section>
    {/if}

    <form class="card card-pad form-grid" onsubmit={submitWifi}>
      <div class="row wrap">
        <button class="btn" type="button" onclick={scanWifi} disabled={scanningWifi || wifiStatus?.busy}>
          {#if scanningWifi}<LoaderCircle size={16} class="spin" />{:else}<RefreshCw size={16} />{/if}
          {scanningWifi ? t('sysWifiScanning') : t('sysWifiScan')}
        </button>
      </div>

      {#if networks.length}
        <label class="field">
          <span class="label">{t('sysWifiPick')}</span>
          <select
            class="input"
            onchange={(e) => {
              const v = (e.currentTarget as HTMLSelectElement).value;
              if (v) ssid = v;
            }}
          >
            <option value="">{t('sysWifiPickPlaceholder')}</option>
            {#each networks as n (n.ssid)}
              <option value={n.ssid}>{n.ssid} ({n.rssi} dBm · {t('sysWifiChannel', { n: n.channel })})</option>
            {/each}
          </select>
        </label>
      {/if}

      <label class="field">
        <span class="label">{t('sysWifiSsid')}</span>
        <input class="input" bind:value={ssid} maxlength="32" autocomplete="off" required />
      </label>

      <label class="field">
        <span class="label">{t('sysWifiPass')}</span>
        <input class="input" type="password" bind:value={password} maxlength="63" autocomplete="new-password" />
      </label>

      {#if wifiMsg}
        <p class="status-box small">{wifiMsg}</p>
      {/if}
      {#if wifiResultUrl}
        <p class="small"><a href={wifiResultUrl}>{wifiResultUrl}</a></p>
      {/if}

      <div>
        <button class="btn primary" type="submit" disabled={savingWifi || !ssid.trim() || wifiStatus?.busy}>
          {#if savingWifi}<LoaderCircle size={16} class="spin" />{/if}
          {t('sysWifiSave')}
        </button>
      </div>
    </form>

    <details class="card card-pad danger-card">
      <summary>{t('sysWifiHandoverTitle')}</summary>
      <p class="muted small" style="margin:8px 0 12px">{t('sysWifiHandoverDesc')}</p>
      <button class="btn danger" type="button" onclick={handoverWifi}>
        <Trash2 size={15} /> {t('sysWifiHandoverBtn')}
      </button>
    </details>
  </div>
{:else if tab === 'network'}
  <div class="sys-wrap">
    <div class="sys-head">
      <span class="kicker mono">{t('sysNetKicker')}</span>
      <h1><Network size={22} /> {t('sysNetTitle')}</h1>
      <p class="muted small">{t('sysNetDesc')}</p>
    </div>

    <form class="card card-pad form-grid" onsubmit={saveNetwork}>
      {#if netData}
        <div class="kv-grid">
          <div class="kv"><span class="muted small">{t('sysNetCurIp')}</span><b class="mono">{netData.current || '—'}</b></div>
          <div class="kv"><span class="muted small">{t('sysNetMask')}</span><b class="mono">{netData.mask || '—'}</b></div>
          <div class="kv"><span class="muted small">{t('sysNetGateway')}</span><b class="mono">{netData.gateway || '—'}</b></div>
          <div class="kv"><span class="muted small">DNS</span><b class="mono">{netData.dns || '—'}</b></div>
        </div>
      {/if}

      <label class="field">
        <span class="label">{t('sysNetMode')}</span>
        <select class="input" bind:value={netMode}>
          <option value="dhcp">{t('sysNetDhcp')}</option>
          <option value="static">{t('sysNetStatic')}</option>
        </select>
      </label>

      {#if netMsg}
        <p class="status-box small">{netMsg}</p>
      {/if}

      <div>
        <button class="btn primary" type="submit" disabled={savingNet || (netMode === 'static' && !netData?.current)}>
          {#if savingNet}<LoaderCircle size={16} class="spin" />{/if}
          {t('sysNetSave')}
        </button>
      </div>
    </form>
  </div>
{:else if tab === 'update'}
  <div class="sys-wrap">
    <div class="sys-head">
      <span class="kicker mono">{t('sysOtaKicker')}</span>
      <h1><CloudDownload size={22} /> {t('sysOtaTitle')}</h1>
      <p class="muted small">{t('sysOtaDesc')}</p>
    </div>

    <section class="card card-pad form-grid">
      {#if ota}
        <div class="kv-grid">
          <div class="kv"><span class="muted small">{t('sysOtaCurVer')}</span><b class="mono">{ota.current}</b></div>
          <div class="kv">
            <span class="muted small">{t('sysOtaLatestVer')}</span>
            <b class="mono">{ota.latest || '—'}</b>
          </div>
          <div class="kv"><span class="muted small">{t('sysOtaProfile')}</span><b class="mono">{ota.profile} / {ota.model}</b></div>
        </div>

        <label class="row check-row">
          <input
            type="checkbox"
            checked={ota.auto}
            disabled={otaWorking}
            onchange={(e) => otaAction({ action: 'auto', enabled: (e.currentTarget as HTMLInputElement).checked })}
          />
          <span class="small">{t('sysOtaAuto')}</span>
        </label>

        {#if ota.busy || ota.progress > 0}
          <div class="bar"><div style:width={`${Math.max(4, ota.progress)}%`}></div></div>
        {/if}

        {#if ota.message}
          <p class="status-box small">{localizeServerMessage(ota.message)}</p>
        {/if}
        {#if ota.notes}
          <p class="muted small">{ota.notes}</p>
        {/if}

        <div class="row wrap">
          <button class="btn" type="button" onclick={() => otaAction({ action: 'check' })} disabled={otaWorking || ota.busy}>
            {#if ota.busy}<LoaderCircle size={16} class="spin" />{:else}<RefreshCw size={16} />{/if}
            {t('sysOtaCheck')}
          </button>
          <button
            class="btn primary"
            type="button"
            onclick={() => otaAction({ action: 'install' })}
            disabled={otaWorking || ota.busy || !ota.available}
          >
            <CloudDownload size={16} />
            {ota.available ? t('sysOtaInstall') : t('sysOtaUpToDate')}
          </button>
        </div>
      {:else}
        <p class="muted small">{t('stConnecting')}</p>
      {/if}
    </section>
  </div>
{:else}
  <div class="sys-wrap wide">
    <div class="sys-head">
      <span class="kicker mono">{t('sysLogsKicker')}</span>
      <h1><Terminal size={22} /> {t('sysLogsTitle')}</h1>
      <p class="muted small">{t('sysLogsDesc')}</p>
    </div>

    <section class="card card-pad form-grid">
      <div class="row wrap">
        <button class="btn primary" type="button" onclick={loadLogs} disabled={logBusy}>
          {#if logBusy}<LoaderCircle size={16} class="spin" />{:else}<RefreshCw size={16} />{/if}
          {t('sysLogsRefresh')}
        </button>
        <a class="btn" href="/diagnostics.txt" download="printserver-log.txt">
          <Download size={16} /> {t('sysLogsDownload')}
        </a>
        <a class="btn ghost" href="/diagnostics/coredump" download="printserver-crash.elf">
          <Download size={16} /> {t('sysLogsCrash')}
        </a>
        <span class="grow"></span>
        <label class="row check-row small muted">
          <input type="checkbox" bind:checked={logAuto} />
          <span>{t('sysLogsAuto')}</span>
        </label>
      </div>

      {#if logStatus}
        <div class="small muted mono">{logStatus}</div>
      {/if}

      <pre class="log-pre mono">{logText || '…'}</pre>
    </section>
  </div>
{/if}

<style>
  .sys-wrap {
    max-width: 760px;
    margin: 0 auto;
    display: grid;
    gap: 16px;
  }
  .sys-wrap.wide {
    max-width: 100%;
  }
  .sys-head h1 {
    display: flex;
    align-items: center;
    gap: 10px;
    font-size: clamp(1.35rem, 2.6vw, 1.75rem);
    margin: 2px 0 4px;
    background: linear-gradient(90deg, #fff 0%, #bae6fd 100%);
    background-clip: text;
    -webkit-background-clip: text;
    color: transparent;
  }
  .kicker {
    display: inline-block;
    font-size: 0.7rem;
    font-weight: 700;
    letter-spacing: 0.1em;
    color: var(--accent);
  }
  .form-grid {
    display: grid;
    gap: 14px;
  }
  .info-strip {
    padding: 12px 16px;
  }
  .kv-grid {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(150px, 1fr));
    gap: 10px;
  }
  .kv {
    display: grid;
    gap: 3px;
    padding: 10px 12px;
    border-radius: 10px;
    background: rgba(2, 6, 23, 0.55);
    border: 1px solid var(--border);
  }
  .status-box {
    padding: 11px 13px;
    border-radius: 11px;
    background: rgba(56, 189, 248, 0.12);
    border: 1px solid rgba(56, 189, 248, 0.35);
    color: #bae6fd;
    font-weight: 600;
  }
  .check-row {
    gap: 8px;
    cursor: pointer;
  }
  .check-row input[type='checkbox'] {
    width: 16px;
    height: 16px;
    accent-color: var(--accent);
  }
  .danger-card summary {
    cursor: pointer;
    font-weight: 700;
  }
  .log-pre {
    margin: 0;
    padding: 14px;
    border-radius: 12px;
    background: rgba(2, 6, 23, 0.85);
    border: 1px solid var(--border);
    color: #cbd5e1;
    font-size: 0.78rem;
    line-height: 1.5;
    max-height: 62vh;
    overflow: auto;
    white-space: pre-wrap;
    word-break: break-word;
  }
</style>
