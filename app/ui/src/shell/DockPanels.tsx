// Dock tabs from the approved mockups: Hardware (14, SYST:HARD? and SYST:PAN?), Faults (06, SYST:FAUL? as seen this
// session), Activity (every toast and live event), and the Access side of the Console (11). Values the firmware does
// not report are greyed, never made up.
import { useEffect, useState } from 'preact/hooks';
import { copyText } from '@/state/clip';
import { link, events, readout } from '@/state/stream';
import { unit, send, noSet, faultLog, faultList, trips, faultValue, ext, why, locked, canTake, takeControl, pastFaults, limitCount, losses, type FaultSeen } from '@/state/unit';
import { supplyText } from '@/state/unitinfo';
import { activity, openDialog, showToast } from '@/state/ui';
import { showDock } from '@/state/view';
import { agent, agentMode, agentError, setMode, allowControl, dropAgent, AGENT_URL } from '@/state/agent';
import { drivenElsewhere, DRIVEN, viewOnly } from '@/state/viewonly';
import { desk, isDesktop } from '@/link/desktop';
import { DISTURBED, DISTURBED_TEXT, LIMIT_OFF, WATCHDOG, faultSaid } from '@/state/faultwords';
import { delayText, limitDelay } from '@/state/atlimit';
import { clearFault } from './coreCommands';
import { showMoment, canShow } from './FaultMark';
import { eng } from './format';

/* ---------- Hardware: bit order of ScpiBoard.cpp hardware() ---------- */
const HWBITS = ['Buck enable', 'Buck power good', 'LDO enable', 'Output relay', 'Discharge relay', 'Discharge FET', 'Range forced',
  '2.5 V reference', '24 V good', 'USB-C PD good', 'USB-B cable', 'Charge pump', '200 Ω bypass', '2 Ω bypass', 'Current limit set',
  'Power limit', 'Remote sense', 'Sense leads used', 'Auto discharge', 'Sampling'];
const RN = ['LOW', 'MID', 'HIGH'];
const HW_MS = 100;

interface Hw { bits: number; vin: number; pump: number; pan: number[] | null; at: number }

export function HardwarePanel() {
  const [hw, setHw] = useState<Hw | null>(null);
  const [err, setErr] = useState<string | null>(null);
  const l = link.value;
  useEffect(() => {
    if (!l) { setHw(null); return; }
    let alive = true, busy = false, n = 0;
    const read = async () => {
      if (busy || !alive) return; busy = true;
      try {
        const [b, vin, pump] = (await l.scpi('SYST:HARD?')).split(',').map(s => parseInt(s, 10));
        let pan: number[] | null = null;
        if (n++ % 10 === 0) { try { pan = (await l.scpi('SYST:PAN?')).split(',').map(s => parseInt(s, 10)); } catch { pan = null; } }
        if (!alive) return;
        if (!isFinite(b)) throw new Error('SYST:HARD? gave no bits.');
        setHw(h => ({ bits: b, vin, pump, pan: pan ?? h?.pan ?? null, at: Date.now() })); setErr(null);
      } catch (e) { if (alive) setErr((e as Error).message); }
      finally { busy = false; }
    };
    void read();
    const t = setInterval(read, HW_MS);
    return () => { alive = false; clearInterval(t); };
  }, [l]);
  const mv = (x: number | undefined) => (x && isFinite(x) ? `${(x / 1000).toFixed(2)} V` : '-');
  const pan = hw?.pan;
  return (
    <div class="hwdock">
      <div class="hwgrid">{HWBITS.map((n, i) => {
        const v = hw ? (hw.bits >> i) & 1 : null;
        return <div class="hwb" key={n}><span class={`dot ${v ? '' : 'off'}`}></span><span class="n">{i}</span><span>{n}</span><b class={v === null ? 'mut' : ''}>{v === null ? '-' : v ? 'On' : 'Off'}</b></div>;
      })}</div>
      <div class="hwside">
        {err && <div class="banner warn" style="margin:-12px -18px 10px"><b>Not read</b>{err}</div>}
        <div class="kv">
          {!losses.value?.length ? <><span title="Since connecting">Samples lost</span><b title={losses.value ? undefined : why('-')}>{losses.value ? 'None' : '-'}</b></>
            : losses.value.map(x => <><span title="Samples lost since connecting">Lost, {x.why.replace(/^(No|Unit)/, m => m.toLowerCase())}</span><b class="err">{x.n.toLocaleString('en')}</b></>)}
          <span>Input</span><b title={why('SUPPLY')}>{why('SUPPLY') ? '-' : supplyText(ext.value['SYST:POW:SOUR']).split(',')[0]}</b>
          <span>Input voltage</span><b>{mv(hw?.vin)}</b>
          <span>Charge pump</span><b>{mv(hw?.pump)}</b>
          <span>Auto-range</span><b>{unit.value.rangeAuto === null ? '-' : unit.value.rangeAuto ? 'On' : 'Off'}</b>
          <span>Range now</span><b>{RN[readout.value.range] ?? '-'}</b>
          <span>Front panel</span><b>{!pan ? '-' : pan[0] ? 'Linked' : 'Not linked'}</b>
          <span>Fan</span><b>{!pan || !isFinite(pan[3]) ? '-' : `${pan[3]} rpm`}</b>
          <span>Logic port</span><b title={why('LOGIC')}>{why('LOGIC') || !ext.value['DIG:ENAB'] ? '-' : ext.value['DIG:ENAB'] === '1' ? 'On' : 'Off'}</b>
          <span>Trigger port</span><b title={why('TRIG')}>{why('TRIG') ? '-' : ({ OFF: 'Off', IN: 'In', OUT: 'Out' } as Record<string, string>)[ext.value['TRIG:PORT'] ?? ''] ?? '-'}</b>
          <span title="Since connecting">Current limited</span><b title={why('LIMITS')}>{!limitCount.value ? '-' : limitCount.value.n ? `${limitCount.value.n} time${limitCount.value.n === 1 ? '' : 's'}, ${eng(limitCount.value.s, 's', 3)}` : 'No'}</b>
        </div>
      </div>
    </div>
  );
}
export const hardwareRight = () => <><span class="lab">Read</span><b class="tab">every {HW_MS} ms</b></>;

/* ---------- Faults ---------- */
const clock = (t: number) => { const d = new Date(t); return `${d.toTimeString().slice(0, 8)}.${String(d.getMilliseconds()).padStart(3, '0')}`; };
/** The unit gives whole seconds. */
const dayClock = (t: number) => { const d = new Date(t), s = d.toTimeString().slice(0, 8); return d.toDateString() === new Date().toDateString() ? s : `${d.getFullYear()}-${String(d.getMonth() + 1).padStart(2, '0')}-${String(d.getDate()).padStart(2, '0')} ${s}`; };
const valueOf = (f: FaultSeen) => { const x = faultValue(f); return x ? eng(x.v, x.u, 4) : '-'; };
export function FaultsPanel() {
  const log = [...faultLog.value].reverse(), past = pastFaults.value;
  return (
    <div style="flex:1;padding:10px 18px;overflow:auto">
      <table class="meas"><tbody>
        <tr><th>Time</th><th>Code</th><th>Fault</th><th>Value</th><th>Output</th><th>State</th></tr>
        {log.map((f, i) => (
          <tr key={i} class={f.cleared === null ? 'sel' : ''} style={canShow(f) ? 'cursor:pointer' : ''} title={canShow(f) ? 'Show the moment' : undefined} onClick={() => showMoment(f)}>
            <td>{clock(f.at)}</td><td>{f.code}</td><td style="text-align:left;padding-left:18px">{f.name}</td><td title="Highest sample at the trip">{valueOf(f)}</td><td>{f.code === DISTURBED ? '-' : f.off ? 'Off' : 'On'}</td>
            <td style={f.cleared === null ? 'color:var(--danger)' : ''} class={f.cleared === null ? '' : 'mut'}>{f.cleared === null ? 'Live' : 'Cleared'}</td>
          </tr>
        ))}
        {!log.length && <tr><td colSpan={6} class="mut" style="text-align:left">{link.value ? 'No faults this session.' : 'No instrument.'}</td></tr>}
      </tbody></table>
      <div style="margin-top:10px;color:var(--muted);font-size:12px">Faults seen since the app started.</div>
      {link.value && <><div class="lab" style="margin:18px 0 4px">Kept by the unit</div>
        <table class="meas"><tbody>
          {!!past?.length && <tr><th>Time</th><th>Code</th><th style="text-align:left;padding-left:18px">Fault</th></tr>}
          {past?.map((f, i) => <tr key={i} title={`Raw value ${f.value}`}><td>{f.at === null ? 'Before restart' : dayClock(f.at)}</td><td>{f.code}</td><td style="text-align:left;padding-left:18px">{f.name}</td></tr>)}
          {!past?.length && <tr><td class="mut" style="text-align:left">{why('FAULTLOG') ?? (past ? 'No faults.' : 'Not read.')}</td></tr>}
        </tbody></table></>}
    </div>
  );
}
export function faultsRight() {
  const copy = () => {
    const t = faultLog.value.map(f => `${clock(f.at)}\t${f.code}\t${f.name}\t${valueOf(f)}\t${f.cleared === null ? 'Live' : 'Cleared'}`).join('\n');
    void copyText(t).then(ok => ok && showToast('Faults copied.', 1500, { kind: 'ok' }));
  };
  return <><button class="dtool" disabled={!faultLog.value.length} title={faultLog.value.length ? undefined : 'No faults.'} onClick={copy}>Copy</button>
    <button class="dtool" disabled={!faultList.value.length || !!locked.value} title={faultList.value.length ? locked.value : 'No faults.'} onClick={() => void clearFault()}>Clear all</button></>;
}

/* ---------- Activity: toasts and live events, newest first ---------- */
export function ActivityPanel() {
  const rows = [...activity.value.map(a => ({ at: a.at, text: a.text, warn: a.kind === 'error' || a.kind === 'warn' })),
    ...events.value.map(e => ({ at: e.at, text: e.text, warn: !!e.warn }))].sort((a, b) => b.at - a.at).slice(0, 300);
  return (
    <div class="con" style="overflow:auto">
      {rows.map((r, i) => <div key={i} class={r.warn ? 'e' : 'a'}><span class="m">{clock(r.at)}  </span>{r.text}</div>)}
      {!rows.length && <div class="m">Nothing yet.</div>}
    </div>
  );
}

/* ---------- Console: Access side (11) ---------- */
export function AccessSide() {
  const u = unit.value, host = (link.value && link.value.kind !== 'demo' ? (u.address || link.value.where) : '').replace(/:\d+$/, '');
  const [dir, setDir] = useState('');
  useEffect(() => { if (isDesktop()) void desk<{ clients?: string }>('app_info').then(i => setDir(i?.clients ?? '')).catch(() => { /* no path shown */ }); }, []);
  const no = isDesktop() ? undefined : 'Needs the desktop app.', on = !no && agentMode.value !== 'off', a = agent.value;
  const copy = (s: string) => void copyText(s).then(ok => ok && showToast('Copied.', 1500, { kind: 'ok' }));
  return (
    <div style="width:380px;border-left:1px solid var(--rule);padding:12px 16px;flex:none;overflow:auto">
      <div class="lab" style="margin-bottom:8px;display:flex;align-items:center">Access
        <button class={`tog ${on ? 'on' : ''}`} style="margin-left:auto;border:0;padding:0" role="switch" aria-checked={on} aria-label="Agent port" disabled={!!no} title={no ?? 'Agent port on or off.'} onClick={() => void setMode(on ? 'off' : 'read')}></button></div>
      <div class="kv">
        <span title={no}>Agent port</span><b class={on ? 'mono' : 'mut'} style="font-weight:500" title={no ?? agentError.value ?? undefined}>{on ? AGENT_URL : no ? '-' : 'Off'}</b>
        <span>SCPI</span><b class="mono" style="font-weight:500">{host ? `${host}:5025` : '-'}</b>
        <span>VISA</span><b class="mono" style="font-weight:500">{host ? `TCPIP::${host}::hislip0::INSTR` : '-'}</b>
        <span>Python</span><b>{dir ? <button class="mini-btn" title={`${dir}\\poweranalyzer.py`} onClick={() => copy(`${dir}\\poweranalyzer.py`)}>Copy path</button> : <span class="mut" title={no}>-</span>}</b>
        <span>Command line</span><b>{dir ? <button class="mini-btn" title="pa capture 10s" onClick={() => copy(`"${dir}\\pa.cmd" capture 10s`)}>Copy command</button> : <span class="mut" title={no}>-</span>}</b>
        <span>Agents may</span><b><button class="mini-btn" title="Agent access" onClick={() => openDialog('agents')}>{!on ? 'Off' : agentMode.value === 'control' ? 'Control' : 'Read only'}</button></b>
      </div>
    </div>
  );
}

/** The connected agent over the plot (11). Control is the user's to give, for this connection only. */
export function AgentBanner() {
  const a = agent.value;
  if (!a) return null;
  return (
    <div class="banner agent" role="status"><b>{a.name}</b>is connected. {a.control ? 'It can control the unit.' : 'Reading only.'}
      <span class="br"><button class="mini-btn" disabled={!a.control && (viewOnly.value || !link.value)} title={viewOnly.value ? 'View only.' : undefined} onClick={() => allowControl(!a.control)}>{a.control ? 'Stop control' : 'Allow control'}</button>
        <button class="mini-btn" onClick={dropAgent}>Disconnect</button></span></div>
  );
}

/** Another client drives the unit: its settings stay as they are here. */
export function DriverBanner() {
  if (!link.value || !drivenElsewhere.value) return null;
  return (
    <div class="banner warn" role="status"><b>{DRIVEN}</b>{canTake.value ? 'Reading only.' : 'Reading only. Close it to take control.'}
      {canTake.value && <span class="br"><button class="mini-btn" onClick={takeControl}>Take control</button></span>}</div>
  );
}

/** The disturbed state: the unit's 3.3 V drops out. A restart sets it right (firmware board/Disturb). */
export function DisturbedBanner() {
  if (!link.value || !faultList.value.some(f => f.code === DISTURBED)) return null;
  const no = noSet('RESTART') || (unit.value.output !== false ? 'Turn the output off first.' : '');
  return <div class="banner err" role="alert"><b>{DISTURBED_TEXT[0]}</b>{DISTURBED_TEXT[1]}
    <span class="br"><button class="mini-btn pri" disabled={!!no} title={no || undefined} onClick={() => void send('SYST:REB')}>Restart</button></span></div>;
}

/** The fault banner over the plot (06): what tripped, what is off, and what clears it. */
export function FaultBanner() {
  // The unit takes Output on without Clear fault after these two. With the output on again they are no news.
  const f = trips.value.filter(x => unit.value.output !== true || (x.code !== LIMIT_OFF && x.code !== WATCHDOG));
  if (!f.length || !link.value) return null;
  const lim = f.every(x => x.code === LIMIT_OFF), on = unit.value.output === true, a = unit.value.limitA, d = limitDelay.value;
  const last = [...faultLog.value].reverse().find(x => x.cleared === null && x.code !== DISTURBED), x = last && faultValue(last), trip = unit.value.ovp;
  const over = x && x.u === 'V' && trip !== null && x.v > trip ? `Output went to ${x.v.toFixed(2)} V, over the ${trip.toFixed(2)} V trip. ` : '';
  return (
    <div class="banner err" role="alert"><b>{f.map(x => faultSaid(x.code, x.name, !on)).join(', ')}</b>{on ? 'Output is on.' : lim ? `${a === null || d === null ? '' : `${eng(a, 'A', 4)} for ${delayText(d)}. `}Output is off.` : `${over}Output and relay are off.`}
      <span class="br"><button class="mini-btn" disabled={!canShow(last)} title={canShow(last) ? undefined : 'Not in the samples held.'} onClick={() => last && showMoment(last)}>Show the moment</button>
        <button class="mini-btn" onClick={() => showDock('Faults')}>Show faults</button>
        <button class="mini-btn pri" disabled={!!locked.value} title={locked.value} onClick={() => void clearFault()}>Clear fault</button></span></div>
  );
}
