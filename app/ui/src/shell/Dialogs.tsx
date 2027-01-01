// The dialogs opened from menus and keys, one for one from the approved mockups: 05 Connect, 07 Calibrate,
// 10 Export, plus About and Keyboard shortcuts. All use the Modal frame (focus, Tab trap, Enter, Esc).
import { voltText } from './livevolt';
import { useEffect, useState, useRef } from 'preact/hooks';
import { copyText } from '@/state/clip';
import { signal } from '@preact/signals';
import { dialog, closeDialog, showToast, openDialog, activity, themeId } from '@/state/ui';
import { unit, faultList, ext, why, send, readOne, V_MAX, noSet, losses } from '@/state/unit';
import { parseNum } from '@/state/scpi';
import { link, start, readout, SPS, counters } from '@/state/stream';
import { tabs, activeTab, MAGIC } from '@/state/capture';
import { csvTime, zeroOf } from '@/state/clock';
import { lostAt } from '@/state/pyramid';
import { headerNow, marksOf } from '@/state/marks';
import { captureKind, NO_CURRENT } from '@/state/gapkind';
import { cutOff, readOff } from '@/state/outlog';
import { markCells } from '@/state/markmath';
import { headerBytes } from '@/state/headbytes';
import { headLen } from '@/state/cropmath';
import { blockAt, csvHeadOn, csvSettings, setCsvHead } from '@/state/csvhead';
import { Dialog } from './Modal';
import { Palette } from './Palette';
import { RecReport } from './RecReport';
import { Reopen } from './Reopen';
import { Firmware } from './Firmware';
import { CurCalDialog } from './CurCal';
import { zeroCurrent, canZero, zeroWhy, zeroBusy, twoZeros } from '@/state/zero';
import { KeyEditor } from './KeyEditor';
import { WhatsNew } from './WhatsNew';
import { AgentAccess } from './AgentAccess';
import { crashLog } from '@/state/reopen';
import { lineCells, lineHeads } from '@/state/logicrun';
import { eachSample } from '@/state/everysample';
import { loadEngine } from '@/engine/wasm';
import { reviewCursors } from './Review';
import { Ico } from './icons';
import { count, eng, num } from './format';
import { viewOnly, setViewOnly } from '@/state/viewonly';
import { lossText } from '@/state/unitinfo';
import { loadCap, loadOnly } from '@/state/alone';
import { desk, isDesktop, saveBytes, textWriter } from '@/link/desktop';
import { linkName } from '@/link/name';

export function Dialogs() {
  switch (dialog.value) {
    case 'palette': return <Palette />;
    case 'about': return <About />;
    case 'keys': return <KeyEditor />;
    case 'news': return <WhatsNew />;
    case 'agents': return <AgentAccess />;
    case 'connect': return <Connect />;
    case 'calibrate': return <Calibrate />;
    case 'curcal': return <CurCalDialog />;
    case 'export': return <Export />;
    case 'crash': return <CrashPrompt />;
    case 'report': return <ReportProblem />;
    case 'recreport': return <RecReport />;
    case 'reopen': return <Reopen />;
    case 'firmware': return <Firmware />;
    default: return null;
  }
}

/* ---------- About (gap 24): app_info from the desktop app, the rest from the page ---------- */
interface AppInfo { app: string; version: string; engine: string; webview: string; tauri: string; os: string; configDir: string; logFile: string; recordings: string; unit: string | null }
let infoCache: Promise<AppInfo | null> | null = null;
/** app_info once per run: desktop only, null in the browser. */
export function appInfo(): Promise<AppInfo | null> {
  if (!infoCache) infoCache = isDesktop() ? desk<AppInfo>('app_info').catch(() => null) : Promise.resolve(null);
  return infoCache;
}
/** The engine's own version (pa-wasm), read once. */
const engineVer = signal<string | null>(null);
void loadEngine().then(m => { engineVer.value = m.version(); }).catch(() => undefined);
const engineVersion = () => engineVer.value;
/** The .pacap format version: the first line of every recording. */
const FORMAT = MAGIC.trim();

function About() {
  const u = unit.value, l = link.value;
  const [info, setInfo] = useState<AppInfo | null>(null);
  useEffect(() => { void appInfo().then(i => { if (i) setInfo(i); else if (isDesktop()) showToast('About: no app info. Restart the app.', 4000, { kind: 'error' }); }); }, []);
  const row = (k: string, v: string | null | undefined) => (v ? <><span>{k}</span><b class="kvsel">{v}</b></> : null);
  const addr = l ? (l.kind === 'demo' ? 'Demo' : u.address || l.where) : info?.unit ?? null;
  const copy = () => {
    const lines = Array.from(document.querySelectorAll('.about-kv > *')).map(e => e.textContent ?? '');
    let t = ''; for (let i = 0; i + 1 < lines.length; i += 2) t += `${lines[i]}: ${lines[i + 1]}\n`;
    void copyText(t).then(ok => ok && showToast('Copied.', 1500, { kind: 'ok' }));
  };
  return (
    <Dialog title="PowerAnalyzer" width={600} foot={<><span class="fl">Source, measure, stream.</span>
      {__PA_DEVICE__ && <button class="btn2" onClick={() => window.open('./LICENSES.TXT', '_blank', 'noopener')}>Licences</button>}
      <button class="btn2" onClick={copy}>Copy</button><button class="btn2 pri" data-primary onClick={closeDialog}>Close</button></>}>
      <div class="dlg-b"><div class="kv about-kv">
        {row('App', info?.version ?? __PA_VERSION__)}{row('Build', __PA_DEVICE__ ? 'Web app on the unit' : isDesktop() ? 'Desktop' : 'Web')}
        {row('Engine', info?.engine ?? engineVersion())}{row('Recording format', FORMAT)}
        {row('WebView2', info?.webview)}{row('Tauri', info?.tauri)}{row('System', info?.os)}
        {row('Settings folder', info?.configDir)}{row('Log', info?.logFile)}{row('Recordings', info?.recordings)}
        {row('Unit', u.model ? `${u.model}${u.serial ? ` ${u.serial}` : ''}` : 'None')}{row('Unit address', addr)}{row('Firmware', u.firmware || '-')}
      </div></div>
    </Dialog>
  );
}

/* ---------- Crash prompt (gap 13): a run that did not close and left nothing to reopen (Reopen.tsx asks for the rest) ---------- */
function CrashPrompt() {
  const log = crashLog.value;
  if (!log) return null;
  return (
    <Dialog title="PowerAnalyzer did not close" width={600} foot={<><span class="fl">Log: {log.split(/[\\/]/).pop()}</span><button class="btn2 pri" data-primary onClick={closeDialog}>Close</button></>}>
      <div class="dlg-b"><p class="lead" style="margin-bottom:0">The last run ended without closing. No recording was running.</p></div>
    </Dialog>
  );
}

/* ---------- Report a problem: Copy and the issue page only, nothing is sent (no report service yet) ---------- */
const ISSUES = 'https://github.com/arwidcool/PowerAnalyzer/issues/new';
function ReportProblem() {
  const [desc, setDesc] = useState('');
  const [info, setInfo] = useState<AppInfo | null>(null);
  useEffect(() => { void appInfo().then(setInfo); }, []);
  const u = unit.value, l = link.value, c = counters.value;
  const errs = activity.value.filter(a => a.kind === 'error').slice(-10).map(a => `${new Date(a.at).toTimeString().slice(0, 8)} ${a.text}`);
  const diag = [
    `App ${info?.version ?? __PA_VERSION__} ${__PA_DEVICE__ ? 'web app on the unit' : isDesktop() ? 'desktop' : 'web'}, engine ${info?.engine ?? engineVersion() ?? '-'}, format ${FORMAT}`,
    info ? `WebView2 ${info.webview}, Tauri ${info.tauri}, ${info.os}` : `Browser ${navigator.userAgent}`,
    `Screen ${innerWidth}x${innerHeight} at ${devicePixelRatio}, theme ${themeId.value}`,
    `Unit ${l ? (l.kind === 'demo' ? 'demo' : `${u.model ?? '-'} ${u.serial ?? ''}, firmware ${u.firmware || '-'}, ${l.kind}`) : 'none'}`,
    `Faults ${faultList.value.map(f => f.name).join(', ') || 'none'}, lost ${c.lost}, skipped ${c.drop}, not measured ${c.blank}`,
    `Unit's count ${!losses.value ? 'not known' : losses.value.length ? lossText(losses.value) : 'none lost'}`,
    ...(errs.length ? ['Recent errors:', ...errs] : []),
    ...(info ? [`Log ${info.logFile}`] : []),
  ].join('\n');
  const text = `${desc.trim() || '(No description)'}\n\n${diag}`;
  const copy = async (quiet = false) => {
    const ok = await copyText(text); if (ok && !quiet) showToast('Report copied. Nothing was sent.', 2500, { kind: 'ok' }); return ok;
  };
  const open = async () => {
    const q = `title=${encodeURIComponent(desc.trim().split('\n')[0].slice(0, 80) || 'Problem')}&body=${encodeURIComponent(text)}`;
    const url = q.length < 7000 ? `${ISSUES}?${q}` : ISSUES;
    if (url === ISSUES) await copy(true);
    // With noopener a browser returns null even when the page opened, so the opener is cut afterwards instead.
    if (isDesktop()) {
      try { await desk('open_issue', { url }); }
      catch (e) { await copy(true); showToast(`Not opened: ${(e as Error).message ?? e}. Report copied.`, 8000, { kind: 'error' }); return; }
    }
    const w = isDesktop() ? window : window.open(url, '_blank');
    if (w && w !== window) w.opener = null;
    if (!w) { await copy(true); showToast(`Browser refused. Report copied: paste it at ${ISSUES}`, 8000, { kind: 'error' }); return; }
    showToast(url === ISSUES ? 'Report copied. Paste it on the issue page.' : 'Issue page opened. Press Submit there.', 5000);
  };
  return (
    <Dialog title="Report a problem" width={700} foot={<>
      <span class="fl">Nothing is sent from here.</span>
      <button class="btn2" onClick={closeDialog}>Close</button>
      <button class="btn2" onClick={() => void open()}>Open issue page</button>
      <button class="btn2 pri" data-primary onClick={() => void copy()}>Copy report</button></>}>
      <div class="dlg-b">
        <p class="lead">What happened, and what you expected.</p>
        <textarea class="input rp-desc" rows={4} value={desc} aria-label="What happened" onInput={e => setDesc((e.target as HTMLTextAreaElement).value)} />
        <div class="lab" style="margin:14px 0 6px">The report</div>
        <textarea class="input rp-text" readOnly rows={9} value={text} aria-label="The report" onFocus={e => (e.target as HTMLTextAreaElement).select()} />
      </div>
    </Dialog>
  );
}

/* ---------- 05 Connect ---------- */
const UNITS_KEY = 'pa.units', AUTO_KEY = 'pa.connect.auto';
interface Known { addr: string; name: string; fw: string }
type Seen = 'Found' | 'No answer';
function known(): Known[] { try { const v = JSON.parse(localStorage.getItem(UNITS_KEY) || '[]'); return Array.isArray(v) ? v.filter(k => typeof k?.addr === 'string').map(k => ({ addr: k.addr, name: String(k.name ?? ''), fw: String(k.fw ?? '') })) : []; } catch { return []; } }
function remember(k: Known) { try { localStorage.setItem(UNITS_KEY, JSON.stringify([k, ...known().filter(x => x.addr !== k.addr)].slice(0, 8))); } catch { /* session only */ } }
export const autoConnect = () => { try { return localStorage.getItem(AUTO_KEY) !== '0'; } catch { return true; } };
/** The unit to open at start: the last one connected, when "Connect to the last unit at start" is on. */
export const lastUnit = () => (autoConnect() ? known()[0]?.addr : undefined);

function Connect() {
  const l = link.value, u = unit.value;
  const [list, setList] = useState<Known[]>(() => {
    const k = known();
    const here = __PA_DEVICE__ ? [{ addr: location.host, name: 'This unit', fw: '' }] : [];
    return [...here, ...k.filter(x => x.addr !== location.host)];
  });
  const cur = l && l.kind !== 'demo' ? l.where : l?.kind === 'demo' ? 'demo' : '';
  const [sel, setSel] = useState<string>(cur || list[0]?.addr || 'demo');
  const [addr, setAddr] = useState('');
  const [auto, setAuto] = useState(autoConnect());
  const [busy, setBusy] = useState(false);
  const [view, setView] = useState(viewOnly.value);
  const [scan, setScan] = useState(false);
  const [seen, setSeen] = useState<Record<string, Seen>>({});
  const rescan = async () => {
    setScan(true);
    try {
      const f = await desk<{ addr: string; name: string; fw: string | null }[]>('scan_units', { skip: l?.where ?? null });
      setSeen(Object.fromEntries(f.map(x => [x.addr, x.fw ? 'Found' : 'No answer'])));
      setList(l => [...l.map(k => ({ ...k, name: f.find(x => x.addr === k.addr)?.name ?? k.name, fw: f.find(x => x.addr === k.addr)?.fw ?? k.fw })), ...f.filter(x => !l.some(k => k.addr === x.addr)).map(x => ({ ...x, fw: x.fw ?? '' }))]);
      if (f[0] && sel === 'demo') setSel(f[0].addr);
      showToast(f.length ? `${f.length} ${f.length === 1 ? 'unit' : 'units'} found.` : 'No unit found. Check the cable.', 4000, { kind: f.length ? 'ok' : 'error' });
    } catch (e) { showToast(`Scan failed: ${(e as Error).message ?? e}`, 6000, { kind: 'error' }); }
    setScan(false);
  };
  const add = () => {
    const a = addr.trim(); if (!a) return;
    if (!/^[\w.-]+(:\d+)?$/.test(a)) { showToast('Address not valid. Type an IP address or name.local.', 4000, { kind: 'error' }); return; }
    if (!list.some(x => x.addr === a)) setList([...list, { addr: a, name: 'PowerAnalyzer', fw: '' }]);
    setSel(a); setAddr('');
  };
  /** A unit takes a page from itself only, so another unit's own page opens in place of this one. */
  const goPage = async () => {
    setBusy(true);
    const ok = await fetch(`http://${sel}/`, { mode: 'no-cors', signal: AbortSignal.timeout(5000) }).then(() => true, () => false);
    setBusy(false);
    if (!ok) { showToast(`No link to ${sel}. Check the address and the cable.`, 6000, { kind: 'error' }); return; }
    location.assign(`http://${sel}/${view ? '?view' : ''}`);
  };
  const go = async () => {
    if (__PA_DEVICE__ && sel !== 'demo' && sel !== location.host && sel !== cur) return goPage();
    setBusy(true);
    try { localStorage.setItem(AUTO_KEY, auto ? '1' : '0'); } catch { /* session only */ }
    setViewOnly(view);
    const ok = await start(sel);
    setBusy(false);
    if (!ok) { showToast(`No link to ${sel === 'demo' ? 'the demo' : sel}. Check the address and the cable.`, 6000, { kind: 'error' }); return; }
    const { refresh, startPoll } = await import('@/state/unit');
    await refresh(); startPoll();
    const v = unit.value;
    if (sel !== 'demo') remember({ addr: sel, name: v.model ? `${v.model}${v.serial ? ` ${v.serial}` : ''}` : 'PowerAnalyzer', fw: v.firmware });
    showToast(`Connected to ${sel === 'demo' ? 'the demo' : sel}.`, 2500, { kind: 'ok' });
    closeDialog();
  };
  const visaHost = sel === 'demo' ? '' : sel.replace(/:\d+$/, '');
  const row = (k: Known | { addr: 'demo'; name: string; fw: string }) => {
    const isCur = k.addr === cur, on = sel === k.addr;
    return (
      <div key={k.addr} class={`devrow ${on ? 'sel' : ''}`} role="radio" aria-checked={on} tabIndex={0} style="cursor:pointer"
        onClick={() => setSel(k.addr)} onDblClick={() => { setSel(k.addr); void go(); }} onKeyDown={e => { if (e.key === ' ') { e.preventDefault(); setSel(k.addr); } }}>
        <span class={`radio ${on ? 'on' : ''}`}></span>
        <span><span class="nm">{isCur && u.model ? `${u.model}${u.serial ? ` ${u.serial}` : ''}` : k.name}</span><br />
          <span class="mut">{k.addr === 'demo' ? 'Made-up data, no unit' : (isCur ? u.firmware : k.fw) ? `Firmware ${isCur ? u.firmware : k.fw}` : 'Not read yet'}</span></span>
        <span>{k.addr === 'demo' ? 'None' : linkName(k.addr)}</span>
        <span class="mono">{k.addr === 'demo' ? '-' : k.addr}</span>
        <span>{isCur ? <><span class="dot"></span> Connected</> : seen[k.addr] === 'Found' ? <><span class="dot"></span> Found</> : seen[k.addr] ? <span class="dot2" title="Found, but its SCPI port did not answer.">{seen[k.addr]}</span> : <span class="mut">-</span>}</span>
      </div>
    );
  };
  return (
    <Dialog title="Connect" width={860} busy={busy} foot={<>
      <span class="fl">Output stays off on connect.</span>
      {isDesktop() && <button class="btn2" disabled={busy || scan} onClick={() => void rescan()}>{scan ? 'Scanning' : 'Scan again'}</button>}
      <button class="btn2" onClick={closeDialog} disabled={busy}>Cancel</button>
      <button class="btn2 pri" data-primary onClick={() => void go()} disabled={busy}>{busy ? 'Connecting' : 'Connect'}</button></>}>
      <div class="dlg-b" style="overflow:auto"><p class="lead">Units used before and found on this network.</p>
        <div class="devrow" style="font-size:10px;letter-spacing:.14em;color:var(--muted);text-transform:uppercase;font-weight:500"><span></span><span>Instrument</span><span>Link</span><span>Address</span><span>State</span></div>
        <div role="radiogroup" aria-label="Instruments">
          {list.map(row)}
          {row({ addr: 'demo', name: 'Demo', fw: '' })}
        </div>
        <div style="display:grid;grid-template-columns:1fr 1fr;gap:18px;margin-top:16px">
          <div><div class="lab" style="margin-bottom:6px">Address</div><div style="display:flex;gap:8px">
            <input class="input" style="flex:1" placeholder="IP address or name.local" value={addr} aria-label="Address"
              onInput={e => setAddr((e.target as HTMLInputElement).value)} onKeyDown={e => { if (e.key === 'Enter' && addr.trim()) { e.preventDefault(); add(); } }} />
            <button class="btn2 sm" style="height:30px" onClick={add}>Add</button></div></div>
          <div><div class="lab" style="margin-bottom:6px">VISA resource</div><div class="codebox">
            <span>{visaHost ? `TCPIP::${visaHost}::hislip0::INSTR` : '-'}</span>
            <button class="mini-btn" disabled={!visaHost} title={visaHost ? undefined : 'No unit.'} onClick={() => void copyText(`TCPIP::${visaHost}::hislip0::INSTR`).then(ok => ok && showToast('Copied.', 1500, { kind: 'ok' }))}>Copy</button></div></div>
        </div>
        <div style="display:flex;gap:18px;margin-top:14px;font-size:12px;align-items:center">
          <label style="display:inline-flex;gap:8px;align-items:center;cursor:pointer"><span class={`check ${auto ? 'on' : ''}`} role="checkbox" aria-label="Connect to the last unit at start" aria-checked={auto} tabIndex={0}
            onClick={() => setAuto(!auto)} onKeyDown={e => { if (e.key === ' ') { e.preventDefault(); setAuto(!auto); } }}></span>Connect to the last unit at start</label>
          <label style="display:inline-flex;gap:8px;align-items:center;margin-left:14px;cursor:pointer"><span class={`check ${view ? 'on' : ''}`} role="checkbox" aria-checked={view} aria-label="View only" tabIndex={0}
            onClick={() => setView(!view)} onKeyDown={e => { if (e.key === ' ') { e.preventDefault(); setView(!view); } }}></span>View only</label>
        </div>
      </div>
    </Dialog>
  );
}

/* ---------- 07 Calibrate: the flow is shown, the steps the firmware has no command for are greyed ---------- */
const CAL_ITEMS = [
  { id: 'vset', name: 'Voltage set', points: 2, current: false }, { id: 'ldo', name: 'LDO sense', points: 2, current: false },
  { id: 'ads0', name: 'Voltage input A', points: 1, current: false }, { id: 'ads1', name: 'Voltage input B', points: 1, current: false },
  { id: 'low', name: 'Current LOW', points: 2, current: true }, { id: 'mid', name: 'Current MID', points: 2, current: true },
  { id: 'high', name: 'Current HIGH', points: 2, current: true }, { id: 'iset', name: 'Current limit', points: 5, current: true },
];

function Calibrate() {
  const l = link.value, u = unit.value, r = readout.value;
  const old = why('CAL'), no = noSet('CAL');
  // CAL:STAT?: state (0 idle, 1 reads, 2 waits for the meter, 3 one point in), item, point, reading, unsaved, date, zero points.
  const f = (old ? '' : ext.value['CAL:STAT'] ?? '').split(',');
  const state = Number(f[0]), item = (f[1] ?? '').toLowerCase(), point = Number(f[2]), reading = Number(f[3]), unsaved = f[4] === '1';
  const date = Number(f[5]), zeros = Number(f[6]);
  const [pick, setPick] = useState(0);
  const [done, setDone] = useState<Record<string, number>>({});
  const [meter, setMeter] = useState('');
  const [zeroed, setZeroed] = useState(false);
  const [took, setTook] = useState(false);
  useEffect(() => { if (old) return; const t = setInterval(() => void readOne('CAL:STAT'), 500); return () => clearInterval(t); }, [old]);
  const it = CAL_ITEMS[pick], got = done[it.id] ?? 0;
  const busy = state === 1, waits = state === 2 && item === it.id;
  const next = item === it.id && state === 3 ? point + 1 : got >= it.points ? 1 : got + 1;
  const value = parseNum(meter, -V_MAX, V_MAX, NaN);
  const ready = !!l && u.output === true && faultList.value.length === 0;
  const take = () => { setTook(true); return send(`CAL:POIN ${it.id.toUpperCase()},${next}`); };
  const total = CAL_ITEMS.reduce((n, c) => n + c.points, 0), have = CAL_ITEMS.reduce((n, c) => n + Math.min(c.points, done[c.id] ?? 0), 0);
  // Error of the point while it waits, of the reading shown otherwise: that is the check after the points.
  const shown = waits ? reading : it.current ? r.amps : r.volts, err = value === null || !isFinite(value) || !l ? NaN : shown - value;
  const give = async () => {
    if (value === null || !(await send(`CAL:POIN ${it.id.toUpperCase()},${point},${value}`))) return;
    setMeter(''); setDone(d => ({ ...d, [it.id]: point }));
    if (point >= it.points && pick < CAL_ITEMS.length - 1) setPick(pick + 1);
  };
  const stop = async () => { if (!no && (unsaved || state > 0)) await send('CAL:ABOR'); await off(); closeDialog(); };
  /** After points were taken the output goes off, as the window says. */
  const off = async () => { if (took && unit.peek().output) await send('OUTP OFF'); };
  const unitOfIt = it.current ? 'A' : 'V';
  return (
    <Dialog title="Calibrate" width={900} foot={<>
      <span class="fl">{no ?? (unsaved ? 'Not saved yet.' : 'The output turns off at the end.')}</span>
      <button class="btn2" onClick={() => void stop()}>Stop</button>
      <button class="btn2" disabled={!!no || !unsaved} title={no || (unsaved ? undefined : 'Nothing to save.')} onClick={async () => { if (await send('CAL:SAVE')) { await off(); closeDialog(); } }}>Save</button>
      {waits ? <button class="btn2 pri" disabled={!!no || value === null} title={no} onClick={() => void give()}>Next point</button>
        : <button class="btn2 pri" disabled={!!no || !ready || busy} title={no || (busy ? 'Reading.' : ready ? undefined : 'Not ready.')} onClick={() => void take()}>{busy ? 'Reading' : 'Take point'}</button>}</>}>
      <div class="dlg-b" style="display:grid;grid-template-columns:1fr 300px;gap:24px">
        <div><p class="lead">Current and voltage, with a reference meter in series with a load.</p>
          <div class="steps">
            <div class={`step ${zeroed ? 'done' : ''}`}><span class="n">1</span><span><span class="t">Auto-zero, all ranges</span><br /><span class="d">Output off, relay open.</span></span>
              <span class={`st ${zeroed ? 'ok' : 'mut'}`}>{zeroed ? 'Done' : <button class="mini-btn" disabled={!canZero() || u.output !== false} title={zeroWhy() || (u.output !== false ? 'Turn the output off first.' : undefined)} onClick={() => void zeroCurrent(twoZeros()).then(ok => ok && setZeroed(true))}>{zeroBusy.value ? 'Zeroing' : 'Zero'}</button>}</span></div>
            <div class={`step ${ready ? 'done' : ''}`}><span class="n">2</span><span><span class="t">Output on, faults clear</span><br /><span class="d">{!l ? 'No instrument.' : ready ? 'Output on, no fault.' : u.output ? 'Clear the fault.' : 'Turn the output on.'}</span></span><span class={`st ${ready ? 'ok' : 'mut'}`}>{ready ? 'Done' : 'To do'}</span></div>
            {CAL_ITEMS.map((c, i) => {
              const n = done[c.id] ?? 0;
              return (
                <div class={`step pick ${n >= c.points ? 'done' : ''} ${no ? 'dis' : ''} ${i === pick ? 'on' : ''}`} key={c.id} role="button" tabIndex={0} title={no} onClick={() => setPick(i)}
                  onKeyDown={e => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); setPick(i); } }}>
                  <span class="n">{i + 3}</span><span><span class="t">{c.name}</span></span><span class={`st ${n >= c.points ? 'ok' : 'mut'}`}>{n} of {c.points}</span></div>
              );
            })}
            <div class={`step ${have === total && !unsaved ? 'done' : ''}`}><span class="n">{CAL_ITEMS.length + 3}</span><span><span class="t">Save to the unit</span></span><span class={`st ${unsaved ? '' : 'mut'}`}>{unsaved ? 'Not saved' : 'To do'}</span></div>
          </div>
          <div class="calbar" role="progressbar" aria-label="Points" aria-valuemin={0} aria-valuemax={total} aria-valuenow={have}><i style={`width:${have / total * 100}%`}></i></div></div>
        <div><div class="lab" style="margin-bottom:8px">{it.name}, point {waits || busy ? point : next}</div>
          <table class="meas"><tbody><tr><th></th><th>Unit</th></tr>
            <tr><td class="mut">Current</td><td>{l ? eng(r.amps, 'A', 6) : '-'}</td></tr>
            <tr><td class="mut">Voltage</td><td>{l ? voltText(r.volts, 6) : '-'}</td></tr>
            <tr><td class="mut">Point reading</td><td>{waits ? eng(reading, unitOfIt, 6) : '-'}</td></tr></tbody></table>
          <label class="frow" style="margin-top:12px"><span>Meter reading</span><span class="fld" title={no}><input value={meter} disabled={!l} placeholder={unitOfIt} aria-label="Meter reading"
            onInput={e => setMeter((e.target as HTMLInputElement).value)} onKeyDown={e => { if (e.key === 'Enter' && waits) void give(); }} /></span></label>
          <div class="kv" style="margin-top:10px"><span>Error</span><b>{isFinite(err) ? `${err > 0 ? '+' : ''}${eng(err, unitOfIt, 3)}${value ? `, ${err > 0 ? '+' : ''}${Math.round(err / Math.abs(value) * 1e6)} ppm` : ''}` : '-'}</b></div>
          <div class="lab" style="margin:16px 0 8px">Stored calibration</div>
          <div class="kv" title={no}><span>Date</span><b>{date > 0 ? `${String(date).slice(0, 4)}-${String(date).slice(4, 6)}-${String(date).slice(6)}` : '-'}</b><span>Zero table</span><b>{isFinite(zeros) ? `${zeros} points` : '-'}</b></div></div>
      </div>
    </Dialog>
  );
}

/* ---------- 10 Export ---------- */
type Fmt = 'pacap' | 'csvAll' | 'csvAvg' | 'report';
type Rng = 'whole' | 'shown' | 'ab';
function Export() {
  const tab = tabs.value.find(t => t.id === activeTab.value);
  const [fmt, setFmt] = useState<Fmt>('csvAvg');
  const [rng, setRng] = useState<Rng>('shown');
  const [blk, setBlk] = useState('1');
  const [ch, setCh] = useState({ Current: true, Voltage: true, Power: false, Range: true, Logic: false });
  const [top, setTop] = useState(csvHeadOn());
  const [fixed, setFixed] = useState(true);
  const [busy, setBusy] = useState<string | null>(null);
  const [share, setShare] = useState<number | null>(null);
  const stop = useRef(false);
  if (!tab) return <Dialog title="Export" width={520} foot={<button class="btn2 pri" onClick={closeDialog}>Close</button>}><div class="dlg-b"><p class="lead">Open a recording first.</p></div></Dialog>;
  const cap = tab.cap;
  const cur = reviewCursors.value.id === tab.id ? reviewCursors.value.c : [null, null];
  const ab = cur[0] !== null && cur[1] !== null;
  const span: [number, number] = rng === 'whole' ? [cap.t0, cap.t1] : rng === 'shown' ? tab.view : [Math.min(cur[0]!, cur[1]!), Math.max(cur[0]!, cur[1]!)];
  // Counters: 4 lost on the network, 8 skipped by the unit. 9 not measured: nothing lost.
  const lost = cap.counters[4], skip = cap.counters[8], file = cap.source ?? cap.rowFile;
  const everySample = cap.rate >= SPS || !!cap.source, plain = !fixed && !!cap.source;
  const blockMs = num(blk), blockS = Math.max(1 / cap.rate, blockMs / 1000);
  const rows = cap.source ? Math.max(0, Math.round((span[1] - span[0]) * SPS)) : cap.find(span[1] + 1e-12) - cap.find(span[0]);
  const why: Record<Fmt, string | null> = {
    pacap: !file ? `This tab holds no ${cap.means ? 'file' : 'raw samples'}.` : rng !== 'whole' ? `${cap.means ? 'This' : 'Raw'} export is the whole record.` : null,
    csvAll: !everySample ? 'Not for this recording.' : !isDesktop() && rows * 48 > 1e9 ? 'Over 1 GB. Pick a shorter part.' : null,
    csvAvg: blockMs > 0 ? null : 'Block length must be above 0 ms.',
    report: null,
  };
  const size = (f: Fmt) => f === 'pacap' ? (file ? `${(file.size / 1e6).toFixed(1)} MB` : '-')
    : f === 'csvAll' ? (everySample ? `${(rows * 48 / 1e6).toFixed(1)} MB` : '-') : '';
  const opt = (f: Fmt, nm: string, d: string, right?: preact.ComponentChildren) => {
    const dis = why[f], on = fmt === f;
    return (
      <div class={`devrow ${on ? 'sel' : ''} ${dis ? 'dis' : ''}`} style="grid-template-columns:18px 1fr 120px;cursor:pointer" title={dis ?? undefined}
        role="radio" aria-checked={on} aria-disabled={!!dis || undefined} tabIndex={dis ? -1 : 0} onClick={() => { if (!dis) setFmt(f); }}>
        <span class={`radio ${on ? 'on' : ''}`}></span><span><span class="nm">{nm}</span><br /><span class="mut">{dis ?? d}</span></span><span class="tab">{right ?? size(f)}</span>
      </div>
    );
  };
  const base = `${cap.name}${rng === 'whole' ? '' : `-${(span[0] - zeroOf(tab)).toFixed(3)}s-${(span[1] - zeroOf(tab)).toFixed(3)}s`}`;
  const run = async () => {
    if (why[fmt]) return;
    if (fmt === 'report') { openDialog('recreport'); return; }
    try {
      if (fmt === 'pacap') {
        setBusy('Saving');
        // the header with the note and the marks of now, the samples as they are
        const hl = headLen(new Uint8Array(await file!.slice(0, 65536).arrayBuffer()));
        if (hl < 0) throw new Error('Recording header is damaged.');
        const b = new Uint8Array(await new Blob([headerBytes(headerNow(tab.id, cap)), file!.slice(hl)]).arrayBuffer());
        const n = await saveBytes(b, `${cap.name}.pacap`, { name: 'PowerAnalyzer recording', ext: 'pacap' });
        if (n) { showToast(`Saved ${n}.`, 3000, { kind: 'ok' }); closeDialog(); }
      } else {
        const per = fmt === 'csvAll' ? 0 : blockS, lg = ch.Logic && !!cap.source;
        const tc = csvTime(tab.id), ml = marksOf(tab.id).filter(m => m.t >= span[0] && m.t <= span[1]), mc = ml.length ? markCells(ml) : null;
        const cols = [tc.head, ...(ch.Current ? per ? ['Current mean A', 'Current min A', 'Current max A'] : ['Current A'] : []),
          ...(ch.Voltage ? per ? ['Voltage mean V', 'Voltage min V', 'Voltage max V'] : ['Voltage V'] : []),
          ...(ch.Power ? per ? ['Power mean W'] : ['Power W'] : []), ...(ch.Range ? ['Range'] : []), ...(lg ? lineHeads(per > 0) : []), ...(per ? ['Samples', 'Lost', 'Skipped', 'Not measured'] : []), 'Gap', ...(mc ? ['Mark'] : [])];
        const offs = readOff(cap.header?.outOff);
        const w = await textWriter(`${base}.csv`, (top ? csvSettings(cap.header && offs ? { ...cap.header, outOff: cutOff(offs, span[0] - cap.t0, span[1] - cap.t0) } : cap.header, SPS, per, span[1] - span[0], plain, loadOnly.value && cap.source ? loadCap.value : null, cap.uncorrected) : '') + cols.join(',') + '\n');
        if (!w) return;
        setBusy('Writing'); setShare(0); stop.current = false;
        let out = '', n = 0, ln = '';
        const lines = lg ? lineCells(cap, span[0], span[1], per) : null;
        const i0 = cap.find(span[0]), i1 = cap.find(span[1] + 1e-12);
        const f = (v: number) => (isFinite(v) ? v.toPrecision(7) : '');
        // Blocks: means weighted by each row's valid samples; power is the exact mean of v*i. Gap: samples in gaps. Every sample: the kind of gapkind.ts.
        let b0 = -1, k = 0, nl = 0, ns = 0, nu = 0, sa = 0, sv = 0, sp = 0, amn = Infinity, amx = -Infinity, vmn = Infinity, vmx = -Infinity, rg = -1, gap = 0, tb = 0;
        const flush = () => {
          if (b0 < 0 || (!k && !gap && !nl && !ns && !nu && !mc?.due(tb + per))) return;
          out += [tc.cell(tb), ...(ch.Current ? [f(sa / k), f(amn), f(amx)] : []), ...(ch.Voltage ? [f(sv / k), f(vmn), f(vmx)] : []),
            ...(ch.Power ? [f(sp / k)] : []), ...(ch.Range ? [rg < 0 ? '' : String(rg)] : []), ...(lines ? [ln] : []), String(k), String(nl), String(ns), String(nu), String(gap), ...(mc ? [mc.upTo(tb + per)] : [])].join(',') + '\n';
          n++;
          k = nl = ns = nu = 0; sa = sv = sp = 0; amn = vmn = Infinity; amx = vmx = -Infinity; rg = -1; gap = 0;
        };
        const line = async (c: typeof cap, i: number) => {
          const g = captureKind(c, i);
          if (lines) { const s = lines.of(c.t[i]); ln = lines.at(s) ?? await lines.read(s); }
          out += [tc.cell(c.t[i]), ...(ch.Current ? [g ? '' : f(c.a[i])] : []), ...(ch.Voltage ? [g && g !== NO_CURRENT ? '' : f(c.v[i])] : []),
            ...(ch.Power ? [g ? '' : f(c.p[i])] : []), ...(ch.Range ? [g || c.range[i] < 0 ? '' : String(c.range[i])] : []), ...(lines ? [ln] : []), String(g), ...(mc ? [mc.upTo(c.t[i] + 1 / c.rate)] : [])].join(',') + '\n';
          n++;
        };
        // Cancel: the browser saves nothing, the desktop app keeps the rows it has written
        const stopped = async () => { if (isDesktop()) await w.end(); showToast(isDesktop() ? 'Export cancelled. The file is not complete.' : 'Export cancelled.', 4000); };
        const block = async (c: typeof cap, i: number) => {
          const b = blockAt(c.t[i], span[0], per);
          if (b !== b0) { flush(); b0 = b; tb = span[0] + b * per; if (lines) ln = lines.at(b) ?? await lines.read(b); }
          gap += Math.trunc(c.gapN[i]); nl += lostAt(c, i); ns += c.skipN[i]; nu += c.unmeasN[i];
          const nw = c.cnt[i]; if (!(nw > 0)) return; // a block with a lost sample keeps its others
          k += nw; sa += c.a[i] * nw; sv += c.v[i] * nw; sp += c.p[i] * nw;
          amn = Math.min(amn, c.amin[i]); amx = Math.max(amx, c.amax[i]);
          vmn = Math.min(vmn, c.vmin[i]); vmx = Math.max(vmx, c.vmax[i]);
          rg = Math.max(rg, c.range[i]);
        };
        const again = plain || (!per && cap.rate < SPS);
        if (again) {
          await eachSample(cap, span[0], span[1], async c => {
            for (let i = 0; i < c.n; i++) await (per ? block : line)(c, i);
            if (out.length > 1 << 20) { await w.append(out); out = ''; }
            return !stop.current;
          }, setShare, plain);
          if (stop.current) { await stopped(); return; }
        }
        for (let i = again ? i1 : i0; i < i1; i++) {
          await (per ? block : line)(cap, i);
          if (out.length > 1 << 20) { await w.append(out); out = ''; setShare((i - i0) / Math.max(1, i1 - i0)); await new Promise(r => setTimeout(r));
            if (stop.current) { await stopped(); return; }
          }
        }
        if (per) flush();
        if (out) await w.append(out);
        const where = await w.end();
        showToast(`Exported ${n} rows${where ? ` to ${where.split(/[\\/]/).pop()}` : ''}.${lines && !lines.mask() ? ' No logic samples in it.' : ''}`, 4000, { kind: 'ok' });
        closeDialog();
      }
    } catch (e) {
      showToast(`Export failed: ${(e as Error)?.message ?? e}`, 6000, { kind: 'error' });
    } finally { setBusy(null); setShare(null); }
  };
  return (
    <Dialog title="Export" width={780} busy={!!busy} foot={<>
      <span class="fl">Lost samples: {count(lost)}. Skipped: {count(skip)}.</span>
      {share !== null && <><div class="calbar" role="progressbar" aria-label="Export" aria-valuemin={0} aria-valuemax={100} aria-valuenow={Math.round(share * 100)}><i style={`width:${share * 100}%`}></i></div><b class="busy-pct">{Math.round(share * 100)} %</b></>}
      <button class="btn2" onClick={() => { if (busy) stop.current = true; else closeDialog(); }} disabled={!!busy && share === null}>Cancel</button>
      <button class="btn2 pri" data-primary disabled={!!busy || !!why[fmt]} onClick={() => void run()}><Ico n="download" />{busy ?? 'Export'}</button></>}>
      <div class="dlg-b">
        <div class="lab" style="margin-bottom:8px">Format</div>
        <div role="radiogroup" aria-label="Format">
          {cap.means ? opt('pacap', 'Means, .pacap', 'Mean, min and max of every block, no raw samples.') : opt('pacap', 'Raw samples, .pacap', 'Every sample, ranges, loss counts and calibration.')}
          {opt('csvAll', 'CSV, every sample', 'Time, current, voltage, range.')}
          {opt('csvAvg', 'CSV, averaged', 'Mean, min and max per block, cut from the record.',
            <span class="fld" onClick={e => e.stopPropagation()}><input value={blk} aria-label="Block length" onInput={e => setBlk((e.target as HTMLInputElement).value)} /><u>ms</u></span>)}
          {opt('report', 'Report, HTML', 'Whole record: plot, totals, checks, set-up.')}
        </div>
        <div style="display:grid;grid-template-columns:1fr 1fr;gap:18px;margin-top:16px">
          <div><div class="lab" style="margin-bottom:8px">Time</div><div class="seg">
            <button class={rng === 'whole' ? 'on' : ''} onClick={() => setRng('whole')}>Whole record</button>
            <button class={rng === 'shown' ? 'on' : ''} onClick={() => setRng('shown')}>Shown</button>
            <button class={rng === 'ab' ? 'on' : ''} disabled={!ab} title={ab ? undefined : 'Set cursors A and B first.'} onClick={() => setRng('ab')}>A to B</button></div></div>
          <div><div class="lab" style="margin-bottom:8px">Channels</div><div class="chips">
            {(Object.keys(ch) as (keyof typeof ch)[]).map(k => k === 'Logic' && !cap.source ? <span key={k} class="chip" style="color:var(--faint)" title="This tab holds no raw samples.">Logic</span> : <span key={k} class={`chip ${ch[k] ? 'on' : ''}`} role="checkbox" aria-checked={ch[k]} tabIndex={0}
              onClick={() => setCh({ ...ch, [k]: !ch[k] })} onKeyDown={e => { if (e.key === ' ') { e.preventDefault(); setCh({ ...ch, [k]: !ch[k] }); } }}>{k}</span>)}</div></div>
          <div class="frow" style="grid-column:1/-1"><span title="Unit, firmware, start, set voltage, limit, range, calibration, rate and averaging.">Settings at the top</span><button class={`tog ${top ? 'on' : ''}`} aria-label="Settings at the top" aria-pressed={top} disabled={!fmt.startsWith('csv')} title={fmt.startsWith('csv') ? undefined : 'CSV only.'} onClick={() => { setTop(!top); setCsvHead(!top); }}></button></div>
          <div class="frow" style="grid-column:1/-1"><span title={!cap.source ? 'This tab holds no raw samples.' : fmt === 'pacap' ? 'Raw samples are always as measured.' : 'Off: as measured, with the peaks of range changes.'}>Corrected current</span><button class={`tog ${plain ? '' : 'on'}`} aria-label="Corrected current" aria-pressed={!plain} disabled={!cap.source || !(fmt === 'csvAll' || fmt === 'csvAvg')} onClick={() => setFixed(!fixed)}></button></div>
        </div>
      </div>
    </Dialog>
  );
}
