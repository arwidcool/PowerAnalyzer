// Settings dialog, one for one from the approved mockup screens 08 and 15-21 (Output, Protection, Measurement,
// Sampling, Network, Front panel, Storage, System; Service locked). Changes wait as drafts and go to the unit on
// Save, one SCPI command each, then the unit is read back. A row with no firmware command yet is greyed with the
// reason on hover, never a control that does nothing.
import { named } from './named';
import { useEffect, useState } from 'preact/hooks';
import type { ComponentChildren } from 'preact';
import { unit, send, sendAll, sendEach, lastError, ext, has, why, noSet, readOne, rangeEnds, rangeKept } from '@/state/unit';
import { supplyText } from '@/state/unitinfo';
import { showToast } from '@/state/ui';
import { ConfirmBox, confirmBox } from './ConfirmBox';
import { dischargeNow } from './leftCtl';
import { digitsOf } from './digits';
import { link, readout, liveRate, liveAvg, setView, pickRate, readAvg, setReadAvg, VIEW_RATES, VIEW_AVGS } from '@/state/stream';
import { rateName } from './LiveView';
import { READ_STEPS, stepOf, readTime } from '@/state/readavg';
import { roomText, diskRoom } from '@/state/diskroom';
import { recMode, recLength, recRate, setRecRate, recMax } from '@/state/record';
import { REC_RATES } from '@/state/rowfile';
import { isDesktop } from '@/link/desktop';
import { settingsPage } from '@/state/view';
import { span, parseSpan } from './format';
import { Modal } from './Modal';
import { CardFiles } from './CardFiles';
import { exportSettings, importSettings } from './settingsIo';
import { runCommand } from './commands';
import { canZero, zeroWhy, zeroPress, zeroed } from '@/state/zero';
import { ACCENTS, accent, traceSet, resetLook } from '@/state/theme';
import { unitsAh } from '@/state/sel';
import { AT_LIMIT, nearDelay } from '@/state/atlimit';
import { tripShown, tripSend } from '@/state/tripnote';
import { sigFigs, statScope, clickClears, UNITS, fixedUnit, setFixedUnit, clampSig, SIG_DEFAULT } from '@/state/units';

const PAGES = ['Output', 'Protection', 'Measurement', 'Sampling', 'Display', 'Network', 'Front panel', 'Storage', 'System'];
/** SENS:CURR:HIDE: no current value for this long after the output voltage changed. */
const HIDES: Record<string, number> = { Off: 0, '50 ms': 0.05, '100 ms': 0.1, '300 ms': 0.3, '1 s': 1 };

/** A draft change: the SCPI command for the unit, or a local setter. Keyed so a second edit replaces the first. */
type Draft = { key: string; cmd?: string; local?: () => void; v?: string };

const Row = ({ nm, hint, dis, children }: { nm: string; hint: string; dis?: string; children: ComponentChildren }) => (
  <div class="srow" title={dis}><span class="nm" style={dis ? 'color:var(--faint)' : ''}>{nm}</span><span class="hint">{hint}</span><span class="ctl">{children}</span></div>
);
const Grp = ({ t }: { t: string }) => <div class="sgrp">{t}</div>;
const Val = ({ v, mono }: { v: string; mono?: boolean }) => <span class={`val ${mono ? 'mono' : ''}`}>{v}</span>;

/** A whole number as typed: "3.3" or "3,3". Text with anything else in it is not one. */
const trip = (k: 'V' | 'I', v: number | null) => (v === null ? null : tripShown(k, v));
const isNum = (t: string) => t.trim() !== '' && isFinite(Number(t.replace(',', '.')));

/** Number in a display unit. Shows the draft when there is one. */
const endsText = ([a, b]: [number, number], scale: number) => `${+(a * scale).toPrecision(6)} to ${+(b * scale).toPrecision(6)}`;
/** `ends`: lowest and highest value taken. Others are marked, said when the field is left, and never become a change. */
function Num({ value, unit: u, scale = 1, digits, dis, ends, onSet }: { value: number | null; unit: string; scale?: number; digits: number; ends?: [number, number]; dis?: string; onSet?: (v: number) => void }) {
  const shown = value === null ? '' : (value * scale).toFixed(digits);
  const [txt, setTxt] = useState(shown);
  const [edit, setEdit] = useState(false);
  // While the field has focus it holds what is typed: the draft rewrites it only after the focus leaves.
  useEffect(() => { if (!edit) setTxt(shown); }, [shown, edit]);
  const past = (t: string) => { const v = Number(t.replace(',', '.')) / scale; return !!ends && isNum(t) && (v < ends[0] * (1 - 1e-9) || v > ends[1] * (1 + 1e-9)); };
  return (
    <span class={`fld ${edit && past(txt) ? 'bad' : ''}`} title={dis}><input ref={named} value={txt} disabled={!!dis || !onSet} placeholder={dis ? '' : '-'}
      onFocus={() => setEdit(true)}
      onBlur={() => { setEdit(false); if (past(txt)) showToast(`Out of range: ${endsText(ends!, scale)} ${u}.`, 4000, { kind: 'error' }); if (!isNum(txt) || past(txt)) setTxt(shown); }}
      onInput={e => {
        const t = (e.target as HTMLInputElement).value; setTxt(t);
        if (isNum(t) && !past(t) && onSet) onSet(Number(t.replace(',', '.')) / scale);
      }} /><u>{u}</u></span>
  );
}
/** `off`: options that cannot be picked now, with why. */
const Seg = ({ opts, on, dis, onPick, off = {} }: { opts: string[]; on: string | null; dis?: string; onPick?: (o: string) => void; off?: Record<string, string | false> }) => (
  <div class="seg sm" title={dis}>{opts.map(o => <button key={o} class={o === on ? 'on' : ''} disabled={!!dis || !onPick || !!off[o]} title={off[o] || undefined} onClick={() => onPick?.(o)}>{o}</button>)}</div>
);
const Tog = ({ on, dis, onSet }: { on: boolean | null; dis?: string; onSet?: (v: boolean) => void }) => (
  <button ref={named} class={`tog ${on ? 'on' : ''}`} role="switch" aria-checked={!!on} title={dis} disabled={!!dis || !onSet} style="border:0;padding:0" onClick={() => onSet?.(!on)}></button>
);
const Btn = ({ t, dis, run }: { t: string; dis?: string | false; run?: () => void }) => (
  <button class="btn2 sm" disabled={!!dis || !run} title={dis || undefined} onClick={run}>{t}</button>
);

export function Settings() {
  const page = settingsPage.value;
  const [drafts, setDrafts] = useState<Draft[]>([]);
  const [busy, setBusy] = useState(false);
  useEffect(() => { if (!page) setDrafts([]); }, [page]);
  // A refusal belongs to the page it was made on.
  useEffect(() => { lastError.value = null; }, [page]);
  useEffect(() => {
    if (!page) return;
    const k = (e: KeyboardEvent) => { if (e.key === 'Escape') settingsPage.value = null; };
    addEventListener('keydown', k); return () => removeEventListener('keydown', k);
  }, [page]);
  useEffect(() => { if (page !== 'System' || !has('CLOCK')) return; const t = setInterval(() => void readOne('SYST:TIME'), 1000); return () => clearInterval(t); }, [page]);
  const [room, setRoom] = useState<number | string | null>(null);
  useEffect(() => {
    if (page !== 'Sampling') return;
    let on = true;
    void diskRoom().then(r => on && setRoom(r), e => on && setRoom((e as Error).message || 'Not read.'));
    return () => { on = false; };
  }, [page]);
  if (!page) return null;

  const u = unit.value, l = !!link.value, out = u.output === true;
  const noDev = noSet(), noLink = !l ? 'No instrument.' : undefined;
  const draft = (d: Draft) => setDrafts(ds => [...ds.filter(x => x.key !== d.key), d]);
  const pending = (key: string) => drafts.find(d => d.key === key);
  /** Value to show: the draft's, else the unit's. */
  const val = <T,>(key: string, now: T, parse: (cmd: string) => T): T => { const d = pending(key); return d?.cmd ? parse(d.cmd) : now; };
  const numOf = (cmd: string) => parseFloat(cmd.split(' ')[1]);
  const boolOf = (cmd: string) => /ON$/.test(cmd);
  const argOf = (cmd: string) => cmd.slice(cmd.indexOf(' ') + 1).replace(/"/g, '');

  // Rows of one command group: the unit's answer (or the draft), greyed with why when the unit has no such group.
  const x = ext.value;
  const relay = noSet('RELAY'), prot = noSet('PROT'), arange = noSet('ARANGE'), atl = noSet('ATLIMIT'), hide = noSet('HIDE'), lan = noSet('LAN'), panel = noSet('PANEL'), logic = noSet('LOGIC'), trig = noSet('TRIG'), card = noSet('CARD'), clock = noSet('CLOCK'),
    start = noSet('STARTZERO'), again = noSet('RESTART'), factory = noSet('FACTORY');
  const xs = (q: string) => val(q, x[q]?.replace(/"/g, '') ?? null, argOf);
  const xn = (q: string) => val(q, x[q] === undefined ? null : Number(x[q]), numOf);
  const xb = (q: string) => val(q, x[q] === undefined ? null : x[q] === '1', boolOf);
  const put = (q: string, v: string | number) => draft({ key: q, cmd: `${q} ${v}` });
  const onOff = (q: string) => (v: boolean) => put(q, v ? 'ON' : 'OFF');
  const pick = (q: string, map: Record<string, string>) => ({ on: Object.keys(map).find(k => map[k] === xs(q)) ?? null, opts: Object.keys(map), onPick: (o: string) => put(q, map[o]) });
  const pulse = (xs('TRIG:PULS') ?? '').split(',').map(Number);
  const putPulse = (i: number, v: number) => { const p = [pulse[0] || 0, pulse[1] || 0.00001]; p[i] = v; put('TRIG:PULS', p.join(',')); };
  const cardInfo = x['MMEM:CARD']?.split(',').map(Number);
  const clockText = x['SYST:TIME']?.split(',').map(v => v.trim().padStart(2, '0')).join(':');
  const dateText = x['SYST:DATE']?.split(',').map(v => v.trim().padStart(2, '0')).join('-');
  const setClock = () => { const d = new Date(); void sendAll([`SYST:DATE ${d.getFullYear()},${d.getMonth() + 1},${d.getDate()}`, `SYST:TIME ${d.getHours()},${d.getMinutes()},${d.getSeconds()}`]); };

  const save = async () => {
    setBusy(true);
    const failed: Draft[] = [];
    // A fixed address first: without one the unit keeps DHCP on, and the mask needs DHCP off.
    const rank = (d: Draft) => ['SYST:COMM:LAN:ADDR', 'SYST:COMM:LAN:DHCP', 'SYST:COMM:LAN:MASK'].indexOf(d.key);
    const all = [...drafts].sort((a, b) => rank(a) - rank(b)), cmds = all.filter(d => d.cmd), done = await sendEach(cmds.map(d => d.cmd!));
    for (const d of all) { if (d.cmd && !done[cmds.indexOf(d)]) { failed.push(d); continue; } d.local?.(); }
    setBusy(false);
    // A refused change stays as a draft and the dialog stays open: its toast says why.
    if (failed.length) { setDrafts(failed); return; }
    setDrafts([]); settingsPage.value = null;
  };

  const r = readout.value, at = rangeKept.value >= 0 ? rangeKept.value : r.range, rng = u.rangeAuto ? 'Auto' : at >= 0 ? ['Low', 'Mid', 'High'][at] : null;
  const body = () => {
    switch (page) {
      case 'Output': return <>
        <Grp t="Output" />
        <Row nm="Voltage" hint="0 to 15 V."><Num value={val('volt', u.setV, numOf)} unit="V" digits={4} dis={noDev} onSet={v => draft({ key: 'volt', cmd: `VOLT ${v}` })} /></Row>
        <Row nm="Current limit" hint="0 to 3 A."><Num value={val('lim', u.limitA, numOf)} unit="mA" scale={1e3} digits={1} dis={noDev} onSet={v => draft({ key: 'lim', cmd: `CURR:LIM ${v}` })} /></Row>
        <Row nm="At the limit" hint="What the output does at the current limit." dis={atl}><Seg {...pick('CURR:LIM:MODE', AT_LIMIT)} dis={atl} /></Row>
        {xs('CURR:LIM:MODE') === 'TRIP' && <Row nm="Turn off after" hint="1 ms to 10 s." dis={atl}><Num value={xn('CURR:LIM:DEL')} unit="ms" scale={1e3} digits={0} dis={atl} onSet={v => put('CURR:LIM:DEL', nearDelay(v))} /></Row>}
        <Row nm="Remote sense" hint="Measure at the load."><Tog on={val('sense', u.sense, boolOf)} dis={noDev} onSet={v => draft({ key: 'sense', cmd: `SYST:RSEN ${v ? 'ON' : 'OFF'}` })} /></Row>
        <Row nm="Output at power-up" hint="Always off."><span class="locked">Fixed</span></Row>
        <Grp t="Relays" />
        <Row nm="Output relay" hint="Connects the output posts." dis={relay}><Seg {...pick('OUTP:REL', { Auto: 'AUTO', Closed: 'CLOS', Open: 'OPEN' })} off={{ Closed: !out && 'Turn the output on first.' }} dis={relay} /></Row>
        <Row nm="Charge first" hint="Connects once the unit's own capacitor is charged." dis={noSet('CHARGE1')}><Tog on={xb('OUTP:REL:CHAR')} dis={noSet('CHARGE1')} onSet={onOff('OUTP:REL:CHAR')} /></Row>
        <Row nm="Discharge relay" hint="Load across the output.">
          <Seg opts={['Closed', 'Open']} on={val('disc', u.discharge, boolOf) === null ? null : val('disc', u.discharge, boolOf) ? 'Closed' : 'Open'} dis={noDev}
            off={{ Closed: out && 'Turn the output off first.' }} onPick={o => draft({ key: 'disc', cmd: `OUTP:DISC ${o === 'Closed' ? 'ON' : 'OFF'}` })} /></Row>
        <Row nm="Auto discharge" hint="Discharge when the output turns off." dis={relay}><Tog on={xb('OUTP:DISC:AUTO')} dis={relay} onSet={onOff('OUTP:DISC:AUTO')} /></Row>
        <Row nm="Discharge time" hint="1 to 10 s, stops under 0.5 V." dis={relay}><Num value={xn('OUTP:DISC:TIME')} unit="s" digits={digitsOf(xn('OUTP:DISC:TIME') ?? 0, 0)} dis={relay} onSet={v => put('OUTP:DISC:TIME', v)} /></Row>
        <Row nm="Discharge now" hint="Output must be off." dis={relay}><Btn t="Discharge" dis={relay || (out && 'Turn the output off first.')} run={() => void dischargeNow()} /></Row>
      </>;
      case 'Protection': return <>
        <Row nm="Over-voltage trip" hint="Output and relay off above this. 0: not set."><Num value={trip('V', val('ovp', u.ovp, numOf))} unit="V" digits={2} dis={noDev} onSet={v => draft({ key: 'ovp', cmd: `VOLT:PROT ${tripSend('V', v)}` })} /></Row>
        <Row nm="Over-current trip" hint="Output and relay off above this. 0: not set." dis={prot}><Num value={trip('I', xn('CURR:PROT'))} unit="mA" scale={1e3} digits={1} dis={prot} onSet={v => put('CURR:PROT', tripSend('I', v))} /></Row>
        <Row nm="Trip delay" hint="Time over a trip before it acts." dis={prot}><Num value={xn('CURR:PROT:DEL')} unit="ms" scale={1e3} digits={digitsOf((xn('CURR:PROT:DEL') ?? 0) * 1e3, 0)} dis={prot} onSet={v => put('CURR:PROT:DEL', v)} /></Row>
        <Row nm="Short guard" hint="Off on a short." dis={prot}><Tog on={xb('OUTP:PROT:SHOR')} dis={prot} onSet={onOff('OUTP:PROT:SHOR')} /></Row>
        <Row nm="LDO power limit" hint="Lowers the current limit at low voltage." dis={prot}><Num value={xn('POW:LIM')} unit="W" digits={1} dis={prot} onSet={v => put('POW:LIM', v)} /></Row>
        <Row nm="Voltage ceiling" hint="Highest voltage anyone can set." dis={prot}><Num value={xn('VOLT:MAX')} unit="V" digits={3} dis={prot} onSet={v => put('VOLT:MAX', v)} /></Row>
        <Row nm="Current ceiling" hint="Highest current limit anyone can set." dis={prot}><Num value={xn('CURR:MAX')} unit="A" digits={3} dis={prot} onSet={v => put('CURR:MAX', v)} /></Row>
      </>;
      case 'Measurement': {
        const hid = xn('CURR:HIDE'), hidAt = Object.keys(HIDES).find(k => hid !== null && Math.abs(HIDES[k] - hid) < 1e-6) ?? null;
        const avgS = Number(pending('readAvg')?.v ?? readAvg.value);
        const pr = pending('range')?.cmd, shownR = pr ? (pr.includes('AUTO') ? 'Auto' : pr.endsWith('0.0001') ? 'Low' : pr.endsWith('0.01') ? 'Mid' : 'High') : rng;
        return <>
          <Grp t="Current range" />
          <Row nm="Range" hint="Auto picks the finest range that fits.">
            <Seg opts={['Auto', 'Low', 'Mid', 'High']} on={shownR} dis={noDev}
              onPick={o => draft({ key: 'range', cmd: o === 'Auto' ? 'CURR:RANG:AUTO ON' : `CURR:RANG ${o === 'Low' ? 0.0001 : o === 'Mid' ? 0.01 : 3}` })} /></Row>
          <Row nm="LOW up to" hint={`${endsText(rangeEnds.value.low, 1e6)} µA.`} dis={arange}><Num value={xn('CURR:RANG:LOW')} unit="µA" scale={1e6} digits={0} ends={rangeEnds.value.low} dis={arange} onSet={v => put('CURR:RANG:LOW', +v.toPrecision(6))} /></Row>
          <Row nm="MID up to" hint={`${endsText(rangeEnds.value.mid, 1e3)} mA.`} dis={arange}><Num value={xn('CURR:RANG:MID')} unit="mA" scale={1e3} digits={0} ends={rangeEnds.value.mid} dis={arange} onSet={v => put('CURR:RANG:MID', +v.toPrecision(6))} /></Row>
          <Row nm="Switch time" hint="Worst since start." dis={why('ARANGE')}><Val v={x['CURR:RANG:TIME'] ? `${(Number(x['CURR:RANG:TIME']) * 1e6).toFixed(1)} µs` : '-'} /></Row>
          <Grp t="Readings" />
          <Row nm="Readings" hint={`Each is the mean of ${readTime(avgS)}.`}><Seg opts={READ_STEPS.map(s => s.name)} on={stepOf(avgS)?.name ?? null}
            onPick={o => { const s = READ_STEPS.find(k => k.name === o)!.s; draft({ key: 'readAvg', v: String(s), local: () => setReadAvg(s) }); }} /></Row>
          <Row nm="Hide current peak" hint={hid && !hidAt ? `Now ${Math.round(hid * 1000)} ms after a voltage change.` : 'After each voltage change. Hides load peaks too.'} dis={hide}><Seg opts={Object.keys(HIDES)} on={hidAt} dis={hide} onPick={o => put('CURR:HIDE', HIDES[o])} /></Row>
          <Row nm="Zero" hint="Output off: all ranges. On: shown current to 0."><Btn t={zeroed() ? 'Undo zero' : 'Zero now'} dis={canZero() ? false : zeroWhy()} run={() => zeroPress()} /></Row>
          <Row nm="Auto-zero at start" hint="All ranges, relay open." dis={start}><Tog on={xb('CURR:ZERO:AUTO')} dis={start} onSet={onOff('CURR:ZERO:AUTO')} /></Row>
        </>;
      }
      case 'Sampling': {
        const saved = Number(pending('recRate')?.v ?? recRate.value);
        const mode = pending('recMode')?.v ?? (recMode.value === 'timed' ? 'Timed' : 'Until stopped');
        return <>
          <Grp t="Live view" />
          <Row nm="Rate" hint="Plot points per second."><Seg opts={VIEW_RATES.map(rateName)} on={pending('vRate')?.v ?? rateName(liveRate.value)}
            onPick={o => { draft({ key: 'vRate', v: o, local: () => pickRate(VIEW_RATES.find(r => rateName(r) === o)!) }); draft({ key: 'vAvg', v: 'Mean', local: () => setView(liveRate.peek(), 1) }); }} /></Row>
          <Row nm="Averaging" hint="Per shown point."><Seg opts={VIEW_AVGS.map(a => a[1])} on={pending('vAvg')?.v ?? VIEW_AVGS.find(a => a[0] === liveAvg.value)![1]}
            onPick={o => draft({ key: 'vAvg', v: o, local: () => setView(liveRate.peek(), VIEW_AVGS.find(a => a[1] === o)![0]) })} /></Row>
          <Grp t="Recording" />
          <Row nm="Mode" hint="Timed or until you stop.">
            <Seg opts={['Timed', 'Until stopped']} on={mode}
              onPick={o => draft({ key: 'recMode', v: o, local: () => { recMode.value = o === 'Timed' ? 'timed' : 'manual'; localStorage.setItem('pa.recMode', recMode.value); } })} /></Row>
          <Row nm="Record for" hint="Timed mode."><SpanIn value={Math.min(Number(pending('recLen')?.v ?? recLength.value), recMax(saved))} max={recMax(saved)} onSet={v => draft({ key: 'recLen', v: String(v), local: () => { recLength.value = v; localStorage.setItem('pa.recLength', String(v)); } })} /></Row>
          <Row nm="Rate" hint={saved ? 'Saved points per second.' : 'Every sample.'}><Seg opts={REC_RATES.map(recName)} on={recName(saved)} onPick={o => draft({ key: 'recRate', v: String(REC_RATES.find(r => recName(r) === o)), local: () => setRecRate(REC_RATES.find(r => recName(r) === o)!) })} /></Row>
          <Row nm="Averaging" hint="Per saved point."><span class="locked">{saved ? 'Mean, min, max' : 'Off'}</span></Row>
          <Row nm="Disk space" hint={isDesktop() ? 'Documents, PowerAnalyzer.' : 'Browser space for recordings.'} dis={typeof room === 'string' ? room : undefined}><Val v={typeof room === 'number' ? roomText(room) : '-'} /></Row>
        </>;
      }
      case 'Display': return <>
        <Grp t="Appearance" />
        <div class="swgrid">{ACCENTS.map(a => (
          <button key={a.id} class={accent.value === a.id ? 'on' : ''} aria-pressed={accent.value === a.id} onClick={() => (accent.value = a.id)}>
            <i><u style="background:var(--ground)"></u><u style={`background:${a.hex}`}></u><u style="background:var(--tr2)"></u><u style="background:var(--tr1)"></u></i>{a.label}</button>))}</div>
        <Row nm="Trace colours" hint=""><Seg opts={['Standard', 'Colour-blind safe']} on={traceSet.value === 'safe' ? 'Colour-blind safe' : 'Standard'}
          onPick={o => (traceSet.value = o === 'Standard' ? 'standard' : 'safe')} /></Row>
        <Grp t="Numbers" />
        {([['A', 'Current'], ['V', 'Voltage'], ['W', 'Power']] as const).map(([q, n]) => (
          <Row nm={`Unit of ${n.toLowerCase()}`} hint=""><Seg opts={['Auto', ...UNITS[q]]} on={fixedUnit.value[q] || 'Auto'} onPick={o => setFixedUnit(q, o === 'Auto' ? '' : o)} /></Row>))}
        <Row nm="Units for charge and energy" hint=""><Seg opts={['C, J', 'Ah, Wh']} on={unitsAh.value ? 'Ah, Wh' : 'C, J'} onPick={o => (unitsAh.value = o === 'Ah, Wh')} /></Row>
        <Row nm="Significant figures" hint="2 to 6."><Num value={sigFigs.value} unit="" digits={0} onSet={v => (sigFigs.value = clampSig(v))} /></Row>
        <Row nm="Statistics without a selection" hint=""><Seg opts={['Whole', 'View']} on={statScope.value === 'whole' ? 'Whole' : 'View'} onPick={o => (statScope.value = o === 'Whole' ? 'whole' : 'view')} /></Row>
        <Row nm="Left click clears selection" hint=""><Tog on={clickClears.value} onSet={v => (clickClears.value = v)} /></Row>
      </>;
      case 'Network': return <>
        {has('USBNET') && <><Grp t="USB" />
          <Row nm="Link" hint="USB-B."><Val v={usbText(x['SYST:COMM:USB:LINK'])} /></Row>
          <Row nm="IP address" hint="Always the same."><Val v={unquote(x['SYST:COMM:USB:LINK']?.split(',')[1]) || '-'} mono /></Row></>}
        <Grp t="Ethernet" />
        <Row nm="Link" hint="RJ45." dis={why('LAN')}><Val v={linkText(x['SYST:COMM:LAN:LINK'])} /></Row>
        <Row nm="Address" hint="DHCP or fixed." dis={lan}><Seg opts={['DHCP', 'Fixed']} on={xb('SYST:COMM:LAN:DHCP') === null ? null : xb('SYST:COMM:LAN:DHCP') ? 'DHCP' : 'Fixed'} dis={lan} onPick={o => put('SYST:COMM:LAN:DHCP', o === 'DHCP' ? 'ON' : 'OFF')} /></Row>
        <Row nm="IP address" hint="From the unit.">{lan || xb('SYST:COMM:LAN:DHCP') !== false ? <Val v={u.address || '-'} mono />
          : <Ip value={val('SYST:COMM:LAN:ADDR', u.address, argOf)} label="IP address" onSet={v => put('SYST:COMM:LAN:ADDR', `"${v}"`)} />}</Row>
        <Row nm="Mask" hint="" dis={lan}>{lan || xb('SYST:COMM:LAN:DHCP') !== false ? <Val v={xs('SYST:COMM:LAN:MASK') || '-'} mono />
          : <Ip value={xs('SYST:COMM:LAN:MASK') ?? ''} label="Mask" onSet={v => put('SYST:COMM:LAN:MASK', `"${v}"`)} />}</Row>
        <Row nm="Name" hint="Found on the network as."><Val v={u.serial.length > 3 ? `poweranalyzer-${u.serial.slice(-4).toLowerCase()}.local` : '-'} mono /></Row>
        <Grp t="Ports" />
        <Row nm="SCPI" hint="Socket, 3 clients."><Val v="5025" mono /></Row>
        <Row nm="HiSLIP" hint="VISA, 2 clients."><Val v="4880" mono /></Row>
        <Row nm="Samples" hint="Raw stream, 1 client."><Val v="5026" mono /></Row>
        <Row nm="Console" hint="Unit log, 1 client."><Val v="5024" mono /></Row>
      </>;
      case 'Front panel': return <>
        <Grp t="Display" />
        <Row nm="Brightness" hint="0 to 100 %." dis={panel}><Num value={xn('SYST:PAN:BRIG')} unit="%" digits={0} dis={panel} onSet={v => put('SYST:PAN:BRIG', v)} /></Row>
        {has('GRAPH') && <Row nm="Start screen" hint="At power-up." dis={panel}><Seg {...pick('SYST:PAN:STAR', { Home: 'HOME', Graph: 'GRAPH' })} dis={panel} /></Row>}
        <Grp t="Logic port" />
        <Row nm="Logic port" hint="D0 to D7. Connect 3.3 to 5.5 V to VCC_EXT." dis={logic}><Tog on={xb('DIG:ENAB')} dis={logic} onSet={onOff('DIG:ENAB')} /></Row>
        <Grp t="Trigger port" />
        <Row nm="Direction" hint={has('TRIGIN') ? 'One terminal, in or out.' : 'One terminal.'} dis={trig}><Seg {...pick('TRIG:PORT', has('TRIGIN') || xs('TRIG:PORT') === 'IN' ? { Off: 'OFF', In: 'IN', Out: 'OUT' } : { Off: 'OFF', Out: 'OUT' })} dis={trig} /></Row>
        {has('TRIGIN') && <Row nm="Edge in" hint="For trigger in." dis={trig}><Seg {...pick('TRIG:EDGE', { Rise: 'RISE', Fall: 'FALL' })} dis={trig} /></Row>}
        <Row nm="Pulse out" hint="Delay and width." dis={trig}><span style="display:flex;gap:6px"><Num value={isFinite(pulse[1]) ? pulse[0] : null} unit="µs" scale={1e6} digits={0} dis={trig} onSet={v => putPulse(0, +v.toPrecision(6))} /><Num value={isFinite(pulse[1]) ? pulse[1] : null} unit="µs" scale={1e6} digits={0} dis={trig} onSet={v => putPulse(1, +v.toPrecision(6))} /></span></Row>
      </>;
      case 'Storage': return <>
        <Grp t="SD card" />
        {has('CARD') && <><Row nm="Card" hint="microSD, FAT32." dis={why('CARD')}><Val v={!cardInfo ? '-' : cardInfo[0] ? `${(cardInfo[1] / 1024).toFixed(1)} GB, ${(cardInfo[2] / 1024).toFixed(1)} GB free` : 'No card'} /></Row>
        <Row nm="Log to card" hint="CSV in /LOGS." dis={card}><Tog on={xb('MMEM:LOG')} dis={card} onSet={onOff('MMEM:LOG')} /></Row>
        <Row nm="Log every" hint="" dis={card}><Num value={xn('MMEM:LOG:INT')} unit="ms" scale={1e3} digits={0} dis={card} onSet={v => put('MMEM:LOG:INT', v)} /></Row></>}
        <CardFiles />
      </>;
      case 'System': return <>
        <Grp t="Unit" />
        <Row nm="Serial" hint=""><Val v={u.serial || '-'} mono /></Row>
        <Row nm="Firmware" hint="Both cores."><Val v={u.firmware || '-'} /></Row>
        <Row nm="Clock" hint="Front panel RTC." dis={clock}><span style="display:flex;gap:8px;align-items:center"><Val v={clockText ? `${dateText ?? ''} ${clockText}` : '-'} /><Btn t="Set from PC" dis={clock} run={setClock} /></span></Row>
        <Row nm="Input" hint="USB-C PD 20 or 21 V, or 24 V DC." dis={why('SUPPLY')}><Val v={supplyText(x['SYST:POW:SOUR'])} /></Row>
        <Grp t="Settings file" />
        <Row nm="Export" hint="No calibration or network address." dis={noLink}><Btn t="Export" dis={noLink} run={() => void exportSettings()} /></Row>
        <Row nm="Import" hint="Turns the output off first." dis={noDev}><label class={`btn2 sm ${noDev ? 'off' : ''}`} title={noDev}>Import<input type="file" accept=".json" hidden disabled={!!noDev} onChange={e => { const t = e.target as HTMLInputElement, f = t.files?.[0]; t.value = ''; if (f) void importSettings(f); }} /></label></Row>
        <Grp t="Restart" />
        <Row nm="Start checks" hint="What the unit checked at its start."><Btn t="Show" dis={noLink} run={() => runCommand('unit.selfTest')} /></Row>
        <Row nm="Restart unit" hint="Output turns off." dis={again}><Btn t="Restart" dis={again} run={() => (confirmBox.value = { title: 'Restart the unit?', text: 'The output turns off. The app connects again.', act: 'Restart', run: () => start1('SYST:REB', 'Unit restarts.') })} /></Row>
        <Row nm="Factory reset" hint="Keeps calibration." dis={factory}><Btn t="Reset" dis={factory} run={() => (confirmBox.value = { title: 'Reset the unit?', text: 'The output turns off. All settings go back to default. Calibration stays.', act: 'Reset', run: () => start1('SYST:FACT', 'Settings reset. Unit restarts.') })} /></Row>
      </>;
      default: return null;
    }
  };

  return (<>
    <Modal><div class="back" onPointerDown={e => { if (e.target === e.currentTarget) settingsPage.value = null; }}>
      <div class="dlg" role="dialog" aria-label="Settings" style="width:1000px;height:620px">
        <div class="dlg-h"><h2>Settings</h2><span class="hint" style="color:var(--muted);font-size:12px">{u.serial ? `Unit ${u.serial}` : l ? 'Unit connected' : 'No instrument'}</span><span class="esc">Esc to close</span></div>
        <div style="display:flex;flex:1;min-height:0;border-top:1px solid var(--rule)">
          <div class="navlist">{PAGES.map(n => (
            <div key={n} class={n === page ? 'on' : ''} style="cursor:pointer" onClick={() => { settingsPage.value = n; }}>{n}</div>
          ))}</div>
          <div class="dlg-b" style="flex:1;padding-top:8px;overflow:auto" key={page}>{body()}</div>
        </div>
        {page === 'Display' ? <div class="dlg-f">
          <span class="fl">Applies at once.</span>
          <button class="btn2" onClick={() => { resetLook(); unitsAh.value = false; fixedUnit.value = { A: '', V: '', W: '' }; sigFigs.value = SIG_DEFAULT; statScope.value = 'whole'; clickClears.value = true; }}>Reset</button>
          <button class="btn2 pri" onClick={() => (settingsPage.value = null)}>Done</button>
        </div> : <div class="dlg-f">
          <span class="fl">{lastError.value ? <b style="color:var(--danger)">{lastError.value}</b> : drafts.length ? `${drafts.length} ${drafts.length === 1 ? 'change' : 'changes'} not saved.` : 'Changes apply when saved.'}</span>
          <button class="btn2" disabled={!drafts.length} title={drafts.length ? undefined : 'No changes.'} onClick={() => { setDrafts([]); lastError.value = null; }}>Undo</button>
          <button class="btn2" onClick={() => (settingsPage.value = null)}>Cancel</button>
          <button class="btn2 pri" disabled={!drafts.length || busy} title={drafts.length ? undefined : 'No changes.'} onClick={save}>Save</button>
        </div>}
      </div>
    </div></Modal>
    <ConfirmBox />
  </>);
}

/** A rate of recordings, as the button over the plot names it. */
const recName = (r: number) => (r ? `${rateName(r)} means` : '400 kSPS');
/** What makes the unit start again. */
const start1 = async (cmd: string, done: string) => { if (await send(cmd)) showToast(done, 4000, { kind: 'ok' }); };

/** A dotted address, taken when all four parts are in range. */
function Ip({ value, label, onSet }: { value: string; label: string; onSet: (v: string) => void }) {
  const [txt, setTxt] = useState<string | null>(null);
  const good = (t: string) => /^(\d{1,3}\.){3}\d{1,3}$/.test(t) && t.split('.').every(p => Number(p) <= 255);
  return (
    <span class="fld"><input value={txt ?? value} aria-label={label} style="width:130px" aria-invalid={txt !== null && !good(txt)}
      onInput={e => { const t = (e.target as HTMLInputElement).value.trim(); setTxt(t); if (good(t)) onSet(t); }} onBlur={() => setTxt(null)} /></span>
  );
}

const unquote = (a: string | undefined) => (a ?? '').replace(/"/g, '');
/** '5000,"10.77.0.1"', '480,...' or '0,""' of SYST:COMM:USB:LINK?. */
function usbText(a: string | undefined) {
  const m = Number(a?.split(',')[0]);
  return a === undefined ? '-' : m >= 5000 ? 'USB 3.0, 5 Gbit' : m > 0 ? `USB 2.0, ${m} Mbit` : 'Down';
}
/** "100,FULL" or "0,DOWN" of SYST:COMM:LAN:LINK?. */
function linkText(a: string | undefined) {
  if (a === undefined) return '-';
  const [mbit, duplex] = a.split(',');
  return Number(mbit) ? `${mbit} Mbit${duplex ? `, ${duplex.toLowerCase()} duplex` : ''}` : 'Down';
}

function SpanIn({ value, max, onSet }: { value: number; max: number; onSet: (v: number) => void }) {
  /** What is being typed. Left, the field shows the time taken. */
  const [txt, setTxt] = useState<string | null>(null);
  return (
    <span class="fld"><input ref={named} value={txt ?? span(value)} style="width:110px" onBlur={() => setTxt(null)} onInput={e => {
      const t = (e.target as HTMLInputElement).value; setTxt(t);
      const v = parseSpan(t); if (isFinite(v) && v > 0) onSet(Math.min(max, v));
    }} /></span>
  );
}
