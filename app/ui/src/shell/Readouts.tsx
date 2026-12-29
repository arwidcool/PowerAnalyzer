// Readout layouts A, B and C from the approved mockup screens 22-24 (View > Readouts), the digit-edit field they
// share, and the left pane's bottom tabs from screens 25-27 (Statistics, Trigger and logic, Events).
// C, the tall instrument bar, is the default. Numbers come from the live readout and the window's raw columns:
// mean, min and max are over every raw sample of the window, never a value that was averaged first.
import { voltParts, wattParts } from './livevolt';
import { barHeight, outs, togglePart } from '@/state/popout';
import { useMemo, useRef, useState } from 'preact/hooks';
import { copyText } from '@/state/clip';
import type { ComponentChildren } from 'preact';
import { readout, readAvg, link, events, counters, nowS, frameTick, statsFrom, resetStats, resetTop, type LiveEvent, type windowCols } from '@/state/stream';
import { cardSpan, STAT_QS, type StatQ } from '@/state/tally';
import { ResetBtn, canReset, sinceText } from './ResetBtn';
import { unitsAh, mainSel, statsFor, wholeOf, viewNow } from '@/state/sel';
import { sigFigs, statScope, chargeText, energyText, readParts, readText, figFit, type Quantity } from '@/state/units';
import { unit, supply, ext, send, faultList, trips, folded, outMode, has, why, V_MAX, I_MAX, locked, outLock, rangeKept, rangeOver } from '@/state/unit';
import { savedV, savedI, text } from '@/state/volt';
import { VoltBlocks, HideMark, SetBtn, MeanRow } from './VoltBar';
import { LivePause } from './LiveView';
import { leftTab, LEFT_TABS, type LeftTab, showToast } from '@/state/ui';
import { trig, setTrig, trigState, arm, disarm, type TrigSrc } from '@/state/trigger';
import { PortEdge, PortPanel, PortSrc } from './TrigPort';
import { port, usePort } from '@/state/logic';
import { timeText, wallOf } from '@/state/clock';
import { markEdit, marksOf, removeMark, type Mark } from '@/state/marks';
import { activeTab, tabs, type Tab } from '@/state/capture';
import { captureLines, type LogLine } from './LogPanel';
import { MarkText } from './MarkLayer';
import { clockText } from '@/state/clocktext';
import { pinLabel, pinLevels, pinNames } from '@/state/pins';
import { LINES, lineHint, trigWords } from './Trigger';
import { Sel } from './LogicParts';
import { runCommand, titleOf, hotkeyParen } from './commands';
import { win } from '@/state/view';
import { eng, span, num, numIn } from './format';
import { digitsOf } from './digits';
import { Ico } from './icons';
import { Num } from './Trigger';
import { ZeroBtn } from './ZeroBtn';
import { openReadMenu, ReadRate } from './ReadMenu';
import { MaxNote, TripNote } from './Limits';

type Stats = ReturnType<typeof windowCols>['stats'] | null;
const RANGES = ['LOW', 'MID', 'HIGH'];

/** CV or CC: the unit's OUTP:MODE?, else read from the live values, at the limit it is CC. */
export function modeNow(): 'CV' | 'CC' | null {
  const u = unit.value, r = readout.value;
  if (!link.value || u.output !== true || u.limitA === null) return null;
  if (has('CV')) return outMode.value === 'CC' ? 'CC' : outMode.value === 'CV' ? 'CV' : null;
  return Math.abs(r.amps) >= u.limitA * 0.98 ? 'CC' : 'CV';
}
export const Mode = ({ cls = '' }: { cls?: string }) => {
  const m = modeNow();
  if (link.value && trips.value.length && unit.value.output !== true) return <span class={`mode flt ${cls}`} title="Clear the fault first.">Fault</span>;
  if (m && folded.value) return <span class={`mode flt fold ${cls}`} title="Low current until the short is gone.">Folded</span>;
  return <span class={`mode ${m === 'CC' ? 'cc' : m ? 'cv' : 'off'} ${cls}`} title={has('CV') ? 'From the unit' : 'From the readings'}>{m ?? (link.value && unit.value.output === false ? 'Off' : '-')}</span>;
};

/** Digit-edit field: wheel or arrow keys step the digit under the pointer or the cursor, Enter types a value. */
export function DigitFld({ value, unit: u, cmd, scale = 1, digits, cur0, max }: { value: number | null; unit: string; cmd: string; scale?: number; digits: number; cur0: number; max: number }) {
  const [cur, setCur] = useState(cur0);
  const [pending, setPending] = useState<number | null>(null);
  const [edit, setEdit] = useState<string | null>(null);
  const tmr = useRef(0);
  const nd = !link.value || value === null, ro = nd || !!locked.value;
  const v = pending ?? value ?? 0;
  const txt = nd ? '-'.repeat(digits + 2) : (v * scale).toFixed(digits);
  const dot = txt.indexOf('.') < 0 ? txt.length : txt.indexOf('.');
  const place = (k: number) => (k < dot ? dot - k - 1 : dot - k);
  const commit = (nv: number) => {
    const c = Math.min(max, Math.max(0, nv));
    setPending(c);
    clearTimeout(tmr.current);
    tmr.current = window.setTimeout(async () => {
      await send(`${cmd} ${+c.toPrecision(7)}`);
      setPending(null);
    }, 250);
  };
  const step = (k: number, dir: number) => {
    if (ro || txt[k] === '.') return;
    commit(+(v + dir * Math.pow(10, place(k)) / scale).toPrecision(9));
  };
  const move = (d: number) => { let k = cur + d; if (txt[k] === '.') k += d; if (k >= 0 && k < txt.length) setCur(k); };
  if (edit !== null) {
    return (
      <span class="dfld"><input class="dfin" value={edit} autoFocus style={`width:${digits + 3}ch`}
        onInput={e => setEdit((e.target as HTMLInputElement).value)}
        onBlur={() => setEdit(null)}
        onKeyDown={e => {
          if (e.key === 'Escape') setEdit(null);
          if (e.key !== 'Enter') return;
          const n = numIn(edit, u);
          if (!isFinite(n)) showToast(`Not a number: ${edit}. Type a value in ${u}.`, 4000, { kind: 'error' });
          else if (n < 0 || n / scale > max) showToast(`Out of range: 0 to ${+(max * scale).toFixed(3)} ${u}.`, 4000, { kind: 'error' });
          else { commit(n / scale); setEdit(null); }
        }} /><u>{u}</u></span>
    );
  }
  return (
    <span class={`dfld ${ro ? 'dis' : ''}`} tabIndex={ro ? -1 : 0} title={nd ? 'No instrument' : locked.value ?? 'Wheel or arrows step a digit. Enter types a value.'}
      onKeyDown={e => {
        if (ro) return;
        if (e.key === 'ArrowUp' || e.key === 'ArrowDown') { e.preventDefault(); step(cur, e.key === 'ArrowUp' ? 1 : -1); }
        else if (e.key === 'ArrowLeft' || e.key === 'ArrowRight') { e.preventDefault(); move(e.key === 'ArrowLeft' ? -1 : 1); }
        else if (e.key === 'Enter' || /^[0-9.]$/.test(e.key)) { e.preventDefault(); setEdit(e.key === 'Enter' ? txt : e.key); }
      }}
      onDblClick={() => !ro && setEdit(txt)}>
      {[...txt].map((c, k) => (
        <b key={k} class={k === cur && !ro ? 'cur' : ''} onClick={() => c !== '.' && setCur(k)}
          onWheel={e => { if (ro) return; e.preventDefault(); setCur(k); step(k, e.deltaY < 0 ? 1 : -1); }}>{c}</b>
      ))}<u>{u}</u>
    </span>
  );
}

const Big = ({ v, u, d }: { v: number; u: Quantity; d: number }) => {
  const g = readout.value.fine, [n, p] = link.value ? u === 'V' ? voltParts(v, d) : u === 'W' ? wattParts(v, d, g) : readParts(v, u, d, u === 'A' ? readAvg.value : undefined, g) : ['-', ''];
  return <div class="num"><span class="n" style={figFit(n, d)}>{n}</span>{p && <u>{p}</u>}</div>;
};
const f = (s: Stats, k: 'a' | 'v' | 'p', i: number, u: Quantity, d: number) => (!link.value || !s || !isFinite(s[k][i]) ? '-' : readText(s[k][i], u, d, u === 'A' ? (i ? 0 : win.value) : undefined, s.fine));

export function OutBtn() {
  const u = unit.value, nodev = !link.value, out = u.output === true, fault = trips.value.length > 0 && !out, lock = outLock(), blocked = nodev || fault || !!lock;
  return (
    <button class={`run ${blocked ? 'blocked' : ''}`} disabled={blocked} title={nodev ? 'No instrument. Connect first.' : lock ?? (fault ? 'Clear the fault first.' : out ? `Output off${hotkeyParen('unit.output')}` : 'Output on')}
      onClick={() => runCommand(out ? 'unit.output' : 'unit.outputOn')}><Ico n="power" />{out ? 'Output off' : 'Output on'}</button>
  );
}

/** The range in use, large: the lit one measures now. A click keeps that range, Auto picks it again. */
/** The unit's input, between Range and Auto (owner 12-26): red when the unit cannot work from it. */
export function InputVolts() {
  const s = supply.value;
  return s && <span class={`vin ${s.bad ? 'bad' : ''}`} role="status" title={s.bad || `Input, ${s.src}`}>In <b>{s.volts === null ? '--' : `${s.volts.toFixed(2)} V`}</b></span>;
}

function RangeBlock() {
  const u = unit.value, now = link.value ? readout.value.range : -1, auto = u.rangeAuto !== false, l = link.value, kept = rangeKept.value >= 0 ? rangeKept.value : now, over = !!l && !auto && rangeOver.value;
  const lo = Number(ext.value['CURR:RANG:LOW']), mid = Number(ext.value['CURR:RANG:MID']);
  const cap = [lo > 0 ? eng(lo, 'A', 3).replace(/\.0+(?= )/, '') : 'µA', mid > 0 ? eng(mid, 'A', 3).replace(/\.0+(?= )/, '') : 'mA', '3 A'];
  return (
    <div class="blk rngb"><span class="qlab">{over ? <em class="rover" role="status">Over range</em> : 'Range'}<InputVolts /><button class={`rauto ${auto && l ? 'on' : ''}`} aria-pressed={auto} disabled={!!locked.value} title={titleOf('range.auto')} onClick={() => runCommand('range.auto')}>Auto</button></span>
      <div class="rlamps" role="group" aria-label="Range">{RANGES.map((n, i) => (
        <button key={n} class={`r${i} ${now === i ? 'now' : ''} ${!auto && kept === i ? 'kept' : ''}`} aria-pressed={auto ? now === i : kept === i} disabled={!!locked.value} title={titleOf(['range.low', 'range.mid', 'range.high'][i])}
          onClick={() => runCommand(['range.low', 'range.mid', 'range.high'][i])}><b>{n}</b><small>{cap[i]}</small></button>))}</div>
    </div>
  );
}

/** C: the tall instrument bar in the toolbar's place (mockup 24). */
/** Next 1, 2 or 5 above a value: the end of the power bar. */
const niceTop = (v: number) => { const d = Math.pow(10, Math.floor(Math.log10(v))), m = v / d; return (m <= 1.0001 ? 1 : m <= 2.0001 ? 2 : m <= 5.0001 ? 5 : 10) * d; };

/** The largest power since its reset. A click resets it. */
export function Largest({ cls = 'ptop' }: { cls?: string }) {
  const r = readout.value, can = canReset();
  return <button class={cls} disabled={!can} title={can ? `Reset largest, ${sinceText(r.maxAt)}` : sinceText(r.maxAt)} onClick={resetTop}>Largest <b>{readText(r.wattsMax, 'W', 3, undefined, r.maxRange)}</b></button>;
}

/** Power with its own bar, 0 to just above the largest seen. Avg, Min and Max count since their reset. */
function PowerBlock() {
  const r = readout.value, top = r.wattsMax > 0 ? niceTop(r.wattsMax) : NaN, pc = (v: number) => `${Math.min(100, Math.max(0, v / top * 100)).toFixed(2)}%`;
  const on = !!link.value && isFinite(top);
  return (
    <div class="blk rdb rd-p"><span class="qlab"><i></i>Power{on && <Largest />}</span>
      <Big v={r.watts} u="W" d={4} />
      <MeanRow k="p" u="W" d={4} />
      <div class="pbar"><i class="trk"></i>{on && <><i class="fill" style={`width:${pc(Math.abs(r.watts) || 0)}`}></i><i class="pk" style={`left:${pc(r.wattsMax)}`}></i></>}
</div></div>
  );
}

/** On a narrow window the bar wraps: the row it sits in takes the height it needs. */
let barObs: ResizeObserver | null = null;
const fitBar = (el: HTMLDivElement | null) => {
  barObs?.disconnect(); barObs = null;
  if (!el || el.ownerDocument !== document) return;
  const fit = () => {
    const wraps = getComputedStyle(el).flexWrap === 'wrap', top = el.getBoundingClientRect().top;
    barHeight.value = wraps ? Math.max(142, Math.ceil(Math.max(...[...el.children].map(c => c.getBoundingClientRect().bottom)) - top) + 1) : 142;
  };
  barObs = new ResizeObserver(fit); barObs.observe(el); for (const c of el.children) barObs.observe(c);
};

export function InstBar({ stats, rec, tools }: { stats: Stats; rec: ComponentChildren; tools: ComponentChildren }) {
  const out = !!outs.value.bar;
  return (
    <div ref={fitBar} class="ibar" onContextMenu={e => openReadMenu(e as unknown as MouseEvent)}>
      <div class="blk outblk"><OutBtn /><Mode /></div>
      <VoltBlocks stats={stats} />
      <PowerBlock />
      <RangeBlock />
      <div class="blk plotb"><LivePause /><ReadRate /></div>
      <div class="blk zerob"><button class="detach" title={out ? 'Back to the main window' : 'Open in own window'} onClick={() => togglePart('bar')}><Ico n="popout" />{out ? 'Put back' : 'Detach'}</button><ZeroBtn /></div>
      {!out && <div class="blk ctl">
        <div class="row">{tools}</div>
        <div class="row">{rec}</div>
      </div>}
    </div>
  );
}

/** A: the strip above the plot (mockup 22). */
export function ReadStrip({ stats }: { stats: Stats }) {
  const u = unit.value, r = readout.value, nd = !link.value;
  const pct = (v: number, full: number | null) => (nd || !full ? 0 : Math.min(100, Math.max(0, (Math.abs(v) / full) * 100)));
  return (
    <div class="vstrip" onContextMenu={e => openReadMenu(e as unknown as MouseEvent)}>
      <div class="vcard rd-v" data-anchor="V"><span class="qlab"><i></i>Voltage</span><Big v={r.volts} u="V" d={5} />
        <div class="setl">Set <DigitFld value={u.setV} unit="V" cmd="VOLT" digits={4} cur0={2} max={V_MAX} /><SetBtn k="V" sm /><span class="setnotes"><TripNote k="V" /><MaxNote k="V" /></span></div>
        <span class="meter"><b style={`width:${pct(r.volts || 0, V_MAX)}%`}></b></span></div>
      <div class="vcard rd-i" data-anchor="I"><span class="qlab"><i></i>Current<HideMark /></span><Big v={r.amps} u="A" d={3} />
        <div class="setl">Limit <DigitFld value={u.limitA} unit="mA" cmd="CURR:LIM" scale={1000} digits={1} cur0={0} max={I_MAX} /><SetBtn k="I" sm /><span class="setnotes"><TripNote k="I" /><MaxNote k="I" /></span></div>
        <span class="meter"><b style={`width:${pct(r.amps, u.limitA)}%`}></b></span></div>
      <div class="vcard rd-p"><span class="qlab"><i></i>Power</span><Big v={r.watts} u="W" d={4} />
        <div class="setl">Mean <b style="color:var(--text)">{f(stats, 'p', 0, 'W', 4)}</b>&nbsp; Peak <b style="color:var(--text)">{f(stats, 'p', 2, 'W', 4)}</b></div></div>
      <div class="vstate"><Mode />
        <div class="kv"><span>Output</span><b class={u.output ? 'ok' : ''}>{nd || u.output === null ? '-' : u.output ? 'On' : 'Off'}</b>
          <span>Range</span><b>{nd ? '-' : RANGES[r.range] ?? '-'}</b><span>Sense</span><b>{u.sense === null ? '-' : u.sense ? 'Remote' : 'Local'}</b></div></div>
    </div>
  );
}

/** B: the right pane is the instrument panel (mockup 23). */
export function InstPanel({ stats, head, winLabel, totals }: { stats: Stats; head?: ComponentChildren; winLabel: string; totals: ComponentChildren }) {
  const u = unit.value, r = readout.value, nd = !link.value, nf = faultList.value.length;
  const preset = (vals: [string, number][], cmd: string, now: number | null) => (
    <div class="presets">{vals.map(([lab, v]) => (
      <span key={lab} class={`chip ${now !== null && Math.abs(now - v) < 1e-9 ? 'on' : ''} ${locked.value ? 'dis' : ''}`} title={link.value ? locked.value : undefined}
        onClick={() => { if (!locked.peek()) void send(`${cmd} ${v}`); }}>{lab}</span>))}</div>
  );
  return (
    <div class="side ipanel" onContextMenu={e => openReadMenu(e as unknown as MouseEvent)}>{head}<div class="sbody">
      <div class="ihead"><Mode /><span class="r">{nd ? 'No instrument' : `Output ${u.output ? 'on' : 'off'} · Range ${RANGES[r.range] ?? '-'}`}<br />{nd ? '' : nf ? `Faults ${nf}` : 'Faults none'}</span></div>
      <div class="itile rd-v"><span class="qlab"><i></i>Voltage</span><Big v={r.volts} u="V" d={5} />
        <div class="mm"><span>Min <b>{f(stats, 'v', 1, 'V', 5)}</b></span><span>Max <b>{f(stats, 'v', 2, 'V', 5)}</b></span><span>Last {winLabel}</span></div></div>
      <div class="itile rd-i"><span class="qlab"><i></i>Current<HideMark /></span><Big v={r.amps} u="A" d={3} />
        <div class="mm"><span>Mean <b>{f(stats, 'a', 0, 'A', 4)}</b></span><span>Max <b>{f(stats, 'a', 2, 'A', 4)}</b></span></div></div>
      <div class="itile rd-p"><span class="qlab"><i></i>Power</span><Big v={r.watts} u="W" d={4} />
        <div class="mm"><span>Mean <b>{f(stats, 'p', 0, 'W', 4)}</b></span><span>Max <b>{f(stats, 'p', 2, 'W', 4)}</b></span></div></div>
      <div class="setblk">
        <div class="setrow" data-anchor="V"><small>Set voltage<TripNote k="V" /><MaxNote k="V" /></small><DigitFld value={u.setV} unit="V" cmd="VOLT" digits={4} cur0={2} max={V_MAX} /><SetBtn k="V" sm /></div>
        {preset(savedV.value.slice(0, 4).map(p => [text('V', p.v).replace(/0{3} V$/, '0 V'), p.v] as [string, number]), 'VOLT', u.setV)}
        <div class="setrow" data-anchor="I"><small>Current limit<TripNote k="I" /><MaxNote k="I" /></small><DigitFld value={u.limitA} unit="mA" cmd="CURR:LIM" scale={1000} digits={1} cur0={0} max={I_MAX} /><SetBtn k="I" sm /></div>
        {preset(savedI.value.slice(0, 4).map(p => [p.v >= 1 ? `${p.v} A` : `${+(p.v * 1000).toFixed(1)} mA`, p.v] as [string, number]), 'CURR:LIM', u.limitA)}
      </div>
      {totals}
    </div></div>
  );
}

/* ---------- left pane bottom tabs (mockups 25-27) ---------- */
/** A figure with its unit smaller beside it. */
export const Fig = ({ v, cls = 'kmid' }: { v: string; cls?: string }) => { const i = v.lastIndexOf(' '); return <b class={cls}>{i > 0 ? <>{v.slice(0, i)}<u>{v.slice(i + 1)}</u></> : v}</b>; };
/** Where a current stands on the bar from 1 uA to 3 A, percent. */
const decade = (v: number | undefined) => (v === undefined || !isFinite(v) ? 0 : Math.min(100, Math.max(0, (Math.log10(Math.max(v, 1e-6)) + 6) / 6.477 * 100)));

export function StatsTab({ stats, winLabel }: { stats: Stats; winLabel: string }) {
  // What it covers: a selection on the plot, else the whole live record or the shown window (Settings > Display).
  const ah = unitsAh.value, d = sigFigs.value, scope = statScope.value, rec = tabs.value.find(x => x.id === activeTab.value), of = rec?.id ?? 0, sel = mainSel.value?.tab === of ? mainSel.value : null;
  const t = Math.floor(frameTick.value / 15);
  const ext = useMemo(() => {
    if (!rec && !link.value) return null;
    if (sel) return statsFor(of, sel.t0, sel.t1);
    const w = scope === 'whole' ? wholeOf(of) : rec ? rec.view : null;
    return w ? statsFor(of, w[0], w[1]) : null;
  }, [sel?.t0, sel?.t1, scope, rec ? 0 : t, !!link.value, rec, rec?.cap.n]);
  const s = sel || rec || scope === 'whole' ? ext : stats, nd = (!rec && !link.value) || !s;
  const what = sel ? 'Selection' : scope === 'whole' ? 'Whole' : rec ? 'Shown' : `Last ${winLabel}`;
  // A card that was reset counts from there, the others as shown. A selection and a recording have no reset.
  const live = !rec && !sel, from = statsFrom.value, can = live && canReset();
  const shown: [number, number] = scope === 'whole' ? [0, nowS()] : viewNow.live ?? [Math.max(0, nowS() - win.value), nowS()];
  const cut = (k: StatQ) => live && from[k].at > 0 && from[k].t > shown[0];
  const own = useMemo(() => {
    const m = new Map<number, Stats>();
    for (const k of STAT_QS) if (cut(k) && !m.has(from[k].t)) { const sp = cardSpan(from, k, shown); m.set(from[k].t, sp ? statsFor(0, sp[0], sp[1]) : null); }
    return m;
  }, [from, t, scope, live, shown[0] > 0]);
  const card = (k: StatQ) => {
    const c = cut(k) ? own.get(from[k].t) ?? null : s;
    return { c, nd: (!rec && !link.value) || !c };
  };
  const q = (k: StatQ, x: number, u: Quantity) => { const c = card(k); return c.nd || !isFinite(x) ? '-' : readText(x, u, d, undefined, c.c!.fine); };
  const i = card('i'), p = card('p'), du = card('dur'), ch = card('q'), en = card('e');
  // The time the rows really cover: a window longer than the data, or with gaps, never counts empty time.
  const secs = du.c ? du.c.dur : 0;
  const mean = q('i', i.c?.a[0] ?? NaN, 'A'), lo = q('i', i.c?.a[1] ?? NaN, 'A'), hi = q('i', i.c?.a[2] ?? NaN, 'A'), mp = q('p', p.c?.p[0] ?? NaN, 'W');
  const dur = du.nd || !(secs > 0) ? '-' : span(secs);
  const qc = ch.nd || !isFinite(ch.c!.a[0]) ? '-' : chargeText(ch.c!.q, ah, d), qe = en.nd || !isFinite(en.c!.p[0]) ? '-' : energyText(en.c!.e, ah, d);
  const copy = () => {
    if (nd) return;
    const x = `Duration\t${dur}\nMean current\t${mean}\nMin current\t${lo}\nMax current\t${hi}\nMean power\t${mp}\nCharge\t${qc}\nEnergy\t${qe}`;
    void copyText(x).then(ok => ok && showToast('Statistics copied.', 1500, { kind: 'ok' }));
  };
  const reset = (k: StatQ, name: string) => (live ? <ResetBtn tip={`Reset ${name}`} run={() => resetStats(k)} /> : null);
  const since = (k: StatQ) => (cut(k) ? <small class="ksince">{sinceText(from[k].at)}</small> : null);
  const small = (k: StatQ, name: string, v: string) => <div class="kcard"><h4>{name}{reset(k, name.toLowerCase())}</h4><Fig v={v} />{since(k)}</div>;
  return (
    <div class="sec lsec-fill statcards"><h3>{sel ? 'Selection' : 'Window'}</h3>
      <div class="kcard"><h4>Current<span>{cut('i') ? sinceText(from.i.at) : what}</span>{reset('i', 'current')}</h4>
        <Fig v={mean} cls="kbig a" />
        <div class="kspan" title="Lowest, mean and highest"><i style={`left:${decade(i.c?.a[1])}%;right:${100 - decade(i.c?.a[2])}%`} /><em style={`left:${decade(i.c?.a[0])}%`} /></div>
        <div class="kscale"><span>1 µA</span><span>1 mA</span><span>3 A</span></div>
        <div class="kmm"><span>Min <b>{lo}</b></span><span>Max <b>{hi}</b></span></div></div>
      <div class="kgrid">{small('p', 'Mean power', mp)}{small('dur', 'Duration', dur)}{small('q', 'Charge', qc)}{small('e', 'Energy', qe)}</div>
      <div style="margin-top:12px;display:flex;gap:8px;flex-wrap:wrap">{live && <button class="btn2 sm" disabled={!can} onClick={() => resetStats('all')}><Ico n="reset" />Reset all</button>}<button class="btn2 sm" disabled={nd} onClick={copy}>Copy</button>{sel && <button class="btn2 sm" onClick={() => { mainSel.value = null; }}>Clear selection</button>}</div>
    </div>
  );
}

const UNIT: Record<TrigSrc, [string, number, number]> = { I: ['mA', 1e3, 2], V: ['V', 1, 3], P: ['mW', 1e3, 2], D: ['', 1, 0], X: ['', 1, 0] };
export function TrigTab() {
  const s = trig.value, [u, k, d] = UNIT[s.src], st = trigState.value, lv = pinLevels.value;
  usePort();
  return (
    <>
      <div class="sec"><h3>Trigger<span class="r"><span class="pill sm" style="margin-right:8px"><i class={st === 'off' ? 'off' : 'warn'}></i>{st === 'off' ? 'Off' : st === 'armed' ? 'Armed' : 'Catching'}</span>
        {st === 'off' ? <button class="btn2 xs" disabled={!link.value} onClick={arm}>Arm</button> : <button class="btn2 xs" onClick={disarm}>Stop</button>}</span></h3>
        <div class="frow"><span>Source</span><div class="seg sm">
          {(['I', 'V', 'P'] as TrigSrc[]).map(v => <button key={v} class={s.src === v ? 'on' : ''} onClick={() => setTrig({ src: v })}>{v}</button>)}
          <button style="flex:1.7" class={s.src === 'D' ? 'on' : ''} disabled={!!why('DIGLIST')} title={why('DIGLIST')} onClick={() => setTrig({ src: 'D' })}>Logic</button><PortSrc /></div></div>
        {s.src === 'X' ? <PortEdge /> : <>
        {s.kind !== 'edge' ? <div class="hint">{trigWords()}</div> : <div class="frow"><span>Edge</span><div class="seg sm">
          {([['rise', 'Rise'], ['fall', 'Fall'], ['both', 'Both']] as const).map(([v, l]) => <button key={v} class={s.edge === v ? 'on' : ''} onClick={() => setTrig({ edge: v })}>{l}</button>)}</div></div>}
        {s.src === 'D' ? <div class="frow"><span>Line</span><Sel v={s.line} label="Line" opts={LINES} set={v => setTrig({ line: v })} /></div> : <div class="frow"><span>Level</span><Num value={s.level} scale={k} unit={u} digits={digitsOf(s.level * k, d)} onSet={v => setTrig({ level: v })} /></div>}
        </>}
        {lineHint() && <div class="hint warn">{lineHint()}</div>}
        <div class="frow"><span>Before trigger</span><Num value={s.pre} scale={100} unit="%" digits={0} onSet={v => setTrig({ pre: Math.min(1, Math.max(0, v)) })} /></div>
      </div>
      <div class="sec tight"><h3>Logic lines<span class="r" style="color:var(--muted)">{why('DIGIO') ?? (port.value && !port.value.on ? 'Port off' : '')}</span></h3>
        <div class="lchips">{pinNames.value.map((_, i) => <span key={i} class={`lchip ${lv?.[i] ? '' : 'off'}`} title={why('DIGIO') ?? (lv ? lv[i] ? 'High' : 'Low' : undefined)}><i></i>{pinLabel(i)}</span>)}</div></div>
    </>
  );
}

/** A mark in the events list: click goes there, double-click edits. */
function MarkRow({ m, time, onJump }: { m: Mark; time: string; onJump?: (t: number) => void }) {
  return <div class="ev mk" title="Double-click to edit" onClick={() => onJump?.(m.t)} onDblClick={() => { markEdit.value = { id: m.id, at: 'list' }; }}>
    <span>{time}</span><span><MarkText m={m} at="list" /></span><span class="x" title="Delete" onClick={e => { e.stopPropagation(); removeMark(m.id); }}>x</span></div>;
}
const LISTED = 200;
/** Events of a recording: its marks, trigger, lost samples and range changes. */
function RecEvents({ tab, onJump }: { tab: Tab; onJump?: (t: number) => void }) {
  const lines = useMemo(() => captureLines(tab), [tab.cap, tab.cap.n, tab.mark]), mk = marksOf(tab.id), more = lines.length - LISTED;
  const rows: { t: number; m?: Mark; l?: LogLine }[] = [...mk.map(m => ({ t: m.t, m })), ...lines.slice(0, LISTED).map(l => ({ t: l.t, l }))].sort((a, b) => a.t - b.t);
  const at = (t: number) => timeText(tab.id, t, s => `${s.toFixed(3)} s`);
  return (
    <div class="sec lsec-fill"><h3>Events<span class="r" style="color:var(--muted)">{more > 0 ? `${LISTED} of ${lines.length}, all in Log` : 'Click to jump'}</span></h3>
      <div class="evlist">
        {rows.length === 0 && <div class="ev"><span></span><span class="mut">None</span></div>}
        {rows.map(r => (r.m ? <MarkRow key={`m${r.m.id}`} m={r.m} time={at(r.t)} onJump={onJump} />
          : <div key={`${r.t}${r.l!.tag}`} class="ev" onClick={() => onJump?.(r.t)}><span>{at(r.t)}</span><span class={r.l!.warn ? 'w' : ''}>{r.l!.kind === 'Range' ? `Range ${r.l!.text}` : r.l!.text}</span></div>))}
      </div>
    </div>
  );
}

export function EventsTab({ onJump }: { onJump?: (t: number) => void }) {
  const cap = tabs.value.find(t => t.id === activeTab.value);
  return cap ? <RecEvents tab={cap} onJump={onJump} /> : <LiveEvents onJump={onJump} />;
}
function LiveEvents({ onJump }: { onJump?: (t: number) => void }) {
  const ev = events.value, now = nowS(), c = counters.value;
  const list: (LiveEvent & { m?: Mark })[] = [...ev.slice(-200), ...marksOf(0).map(m => ({ t: m.t, at: 0, text: m.text, kind: 'event' as const, m }))].sort((a, b) => b.t - a.t);
  return (
    <div class="sec lsec-fill"><h3>Events<span class="r" style="color:var(--muted)">{onJump ? 'Click to jump' : `${ev.length}`}</span></h3>
      <div class="evlist">
        {list.length === 0 && <div class="ev"><span></span><span class="mut">None yet</span></div>}
        {list.map((e, i) => (e.m ? <MarkRow key={`m${e.m.id}`} m={e.m} time={clockText(wallOf(0, e.t))} onJump={onJump} /> :
          <div key={i} class="ev" title={`${(now - e.t).toFixed(3)} s ago`} onClick={() => onJump?.(e.t)}>
            <span>{clockText(isFinite(wallOf(0, e.t)) ? wallOf(0, e.t) : e.at)}</span><span class={e.warn ? 'w' : ''}>{e.text}</span></div>
        ))}
      </div>
      <div class="evsum"><span>Samples</span><b>{link.value ? Math.floor(c.valid / 2).toLocaleString('en') : '-'}</b><span>Lost</span><b class={c.lost ? 'err' : ''}>{link.value ? c.lost.toLocaleString('en') : '-'}</b><span>Skipped</span><b class={c.drop ? 'warn' : ''}>{link.value ? c.drop.toLocaleString('en') : '-'}</b><span>Not measured</span><b>{link.value ? c.blank.toLocaleString('en') : '-'}</b></div>
    </div>
  );
}

/** The left pane's bottom: three tabs. */
export function LeftTabs({ stats, winLabel, onJump }: { stats: Stats; winLabel: string; onJump?: (t: number) => void }) {
  const t = leftTab.value;
  return (
    <div class="ltabs-wrap">
      <div class="ltabs" role="tablist">{LEFT_TABS.map((n: LeftTab) => (
        <button key={n} role="tab" aria-selected={t === n} class={t === n ? 'on' : ''} onClick={() => (leftTab.value = n)}>{n}</button>))}</div>
      {t === 'Statistics' ? <StatsTab stats={stats} winLabel={winLabel} /> : t === 'Trigger and logic' ? <><TrigTab /><PortPanel /></> : <EventsTab onJump={onJump} />}
    </div>
  );
}
