// Named selections, recordings compare, battery life fields, the monitor window and the log marker
// (Otii ideas, mockup screens 40 to 45). Times are seconds in the time of the tab a span was made on: tab 0 is the
// live stream, a capture tab its own rows. A span is kept relative to its recording's start so it can be read in
// another recording. Every number comes from the engine's raw-sample statistics, never from the screen.
import { signal, effect } from '@preact/signals';
import { windowCols, spanStats, nowS, heldFrom, link, addEvent } from './stream';
import { unit, outMode, limitCount, trips } from './unit';
import { eng, span } from '@/shell/format';
import { tabs } from './capture';
import { quiet } from './history';
import { COLS, DEFAULT_COLS, type ColId, type SpanStats } from './selmath';
import { recName } from './recname';
import { LOG_ON, offCause } from './offcause';

const automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
const KEY = 'pa.otii';
function saved(): Record<string, any> {
  if (automated) return {};
  try { return JSON.parse(localStorage.getItem(KEY) || '{}') || {}; } catch { return {}; }
}
const s0 = saved();

export const SEL_COLORS = ['#4FA3FF', '#FF6B00', '#B07CFF', '#3DDC97', '#FFD23F', '#FF5A8A'];

/** `o`: where the recording started on its time axis when the span was made (a capture's first row, the left edge of the live view). */
export interface Sel { id: number; name: string; color: string; tab: number; t0: number; t1: number; o: number }
/** Saved selections (this session: a time on the live stream means nothing after a reconnect). */
export const sels = signal<Sel[]>([]);
/** The selection dragged on the plot now, not saved. */
export const mainSel = signal<{ tab: number; t0: number; t1: number; o: number } | null>(null);
/** Which span the Recordings view and "From selection" use: a saved id, the main selection, or the newest. */
export const activeSel = signal<number | 'main' | null>(null);
export const selMode = signal<'sel' | 'rec'>(s0.selMode === 'rec' ? 'rec' : 'sel');
export const selCols = signal<ColId[]>(Array.isArray(s0.selCols) ? s0.selCols.filter((c: ColId) => COLS.some(x => x.id === c)) : DEFAULT_COLS);
/** Units of charge and energy: false C and J, true Ah and Wh. */
export const unitsAh = signal<boolean>(!!s0.unitsAh);
let nextSel = 1;

export const SEL_NAME = (n: number) => `Selection ${n}`;
export function saveMain(): Sel | null {
  const m = mainSel.value; if (!m) return null;
  const id = nextSel++;
  const s: Sel = { id, name: SEL_NAME(id), color: SEL_COLORS[(id - 1) % SEL_COLORS.length], tab: m.tab, t0: m.t0, t1: m.t1, o: m.o };
  sels.value = [...sels.value, s];
  mainSel.value = null; activeSel.value = id; toolSel.value = id;
  return s;
}
/** A selection made again from a saved one (a reopened recording, a project). */
export function addSel(name: string, color: string, tab: number, t0: number, t1: number, o: number) {
  sels.value = [...sels.value, { id: nextSel++, name, color, tab, t0, t1, o }];
}
/** The span the selection toolbar belongs to, null for none. A new drag takes it. */
export const toolSel = signal<number | 'main' | null>(null);
effect(() => { if (mainSel.value) toolSel.value = 'main'; else if (toolSel.peek() === 'main') toolSel.value = null; });
export function removeSel(id: number | 'main') {
  if (id === 'main') mainSel.value = null; else sels.value = sels.value.filter(s => s.id !== id);
  if (activeSel.value === id) activeSel.value = null;
  if (toolSel.value === id) toolSel.value = null;
}
/** The selection at time `t` of a tab, `tol` seconds of slack at its edges. The shortest wins where they overlap. */
export function selAt(tab: number, t: number, tol: number): number | 'main' | null {
  const m = mainSel.peek(), list: { id: number | 'main'; t0: number; t1: number }[] = sels.peek().filter(s => s.tab === tab);
  if (m && m.tab === tab) list.push({ id: 'main', t0: m.t0, t1: m.t1 });
  return list.filter(s => t >= s.t0 - tol && t <= s.t1 + tol).sort((a, b) => a.t1 - a.t0 - (b.t1 - b.t0))[0]?.id ?? null;
}
/** What Delete removes on a tab: the picked selection, else the one being drawn, else the only one. */
export function selToDelete(tab: number): number | 'main' | null {
  const on = sels.value.filter(s => s.tab === tab), m = mainSel.value?.tab === tab;
  for (const id of [toolSel.value, m ? 'main' as const : null, activeSel.value]) if (id === 'main' ? m : on.some(s => s.id === id)) return id;
  return on.length === 1 ? on[0].id : null;
}
export const selCount = (tab: number) => sels.value.filter(s => s.tab === tab).length + (mainSel.value?.tab === tab ? 1 : 0);
export function clearSels(tab: number) {
  if (mainSel.peek()?.tab === tab) mainSel.value = null;
  if (sels.peek().some(s => s.tab === tab)) sels.value = sels.peek().filter(s => s.tab !== tab);
  activeSel.value = null; toolSel.value = null;
}
export function renameSel(id: number, name: string) {
  const n = name.trim(); if (!n) return;
  sels.value = sels.value.map(s => (s.id === id ? { ...s, name: n } : s));
}

/* ---------- spans and their statistics ---------- */

/** Start of a tab's recording on its own time axis: a capture's first row, the left edge of the live view. */
export function originOf(tab: number): number {
  if (tab === 0) return viewNow.live?.[0] ?? 0;
  return tabs.value.find(t => t.id === tab)?.cap.t0 ?? 0;
}
/** The statistics of [t0, t1] in a tab, from the raw samples behind the rows. Null when the tab is gone. */
export function statsFor(tab: number, t0: number, t1: number): SpanStats | null {
  if (!(t1 > t0)) return null;
  if (tab === 0) return link.value ? spanStats(t0, t1) : null;
  const t = tabs.value.find(x => x.id === tab);
  return t ? t.cap.cols(t0, t1, 1).stats : null;
}
/** Whole recording of a tab: the live stream since it started, as far back as it is held, or the whole capture. */
export function wholeOf(tab: number): [number, number] | null {
  if (tab === 0) { const n = nowS(); return n > 0 ? [heldFrom(), n] : null; }
  const t = tabs.value.find(x => x.id === tab);
  return t ? [t.cap.t0, t.cap.t1] : null;
}
/** Its name: the live history holds 36.4 h, from then on it is no longer the whole. */
export const wholeName = (tab: number) => (tab === 0 && heldFrom() > 0 ? `Last ${span(nowS() - heldFrom())}` : 'Whole');
/** The part of a tab on screen. The live tab's view is set by the plot each frame. */
export const viewNow: { live: [number, number] | null } = { live: null };
export function viewOf(tab: number): [number, number] | null {
  if (tab === 0) return viewNow.live;
  return tabs.value.find(x => x.id === tab)?.view ?? null;
}
export function tabName(tab: number): string {
  if (tab === 0) return 'Live';
  const t = tabs.value.find(x => x.id === tab);
  return t ? recName(t.cap.name) : '-';
}
// numbered as they open, in tab order
effect(() => { for (const t of tabs.value) recName(t.cap.name); });
export const winStats = signal<SpanStats | null>(null);

export interface Span { tab: number; t0: number; t1: number; o: number; name: string; color: string; id: number | 'main' | 'view' }
/** The span the Recordings view compares: the active selection, else the main one, else the newest saved one on this
 *  tab, else the part on screen. */
export function activeSpan(shown: number): Span | null {
  const a = activeSel.value, all = sels.value;
  if (typeof a === 'number') { const s = all.find(x => x.id === a); if (s) return { tab: s.tab, t0: s.t0, t1: s.t1, o: s.o, name: s.name, color: s.color, id: s.id }; }
  const m = mainSel.value;
  if ((a === 'main' || a === null) && m) return { tab: m.tab, t0: m.t0, t1: m.t1, o: m.o, name: 'Selection', color: '#999', id: 'main' };
  const last = [...all].reverse().find(s => s.tab === shown);
  if (last) return { tab: last.tab, t0: last.t0, t1: last.t1, o: last.o, name: last.name, color: last.color, id: last.id };
  const v = viewOf(shown);
  return v ? { tab: shown, t0: v[0], t1: v[1], o: v[0], name: 'View', color: '#999', id: 'view' } : null;
}
/** The same stretch of time read in another tab, from its start. */
export function spanIn(sp: Span, tab: number): [number, number] {
  const d = originOf(tab) - sp.o;
  return [sp.t0 + d, sp.t1 + d];
}

/** The recording picked in the Recordings table for the reference buttons (state/refs.ts). */
export const ovPick = signal<number | null>(null);

/* ---------- battery life fields (screen 42) ---------- */
export interface BattFields { capacity: string; selfPct: string; margin: string; activeA: string; activeT: string; sleepA: string; sleepT: string; /** Voltage curve: a type, 'my:' and a name, or none. */ curve: string; cells: string; res: string; cut: string }
const BDEF: BattFields = { capacity: '220', selfPct: '2', margin: '10', activeA: '', activeT: '', sleepA: '', sleepT: '', curve: '', cells: '1', res: '', cut: '' };
export const batt = signal<BattFields>({ ...BDEF, ...(s0.batt ?? {}) });

/* ---------- monitor window (screen 44) ---------- */
export type MonId = 'cur' | 'volt' | 'pow' | 'mean' | 'max' | 'charge' | 'energy' | 'range' | 'out' | 'faults';
export const MON_ITEMS: { id: MonId; label: string }[] = [
  { id: 'cur', label: 'Current' }, { id: 'volt', label: 'Voltage' }, { id: 'pow', label: 'Power' }, { id: 'mean', label: 'Mean window' },
  { id: 'max', label: 'Max window' }, { id: 'charge', label: 'Charge' }, { id: 'energy', label: 'Energy' }, { id: 'range', label: 'Range' },
  { id: 'out', label: 'Output state' }, { id: 'faults', label: 'Faults' },
];
export const monOpen = signal<boolean>(!!s0.monOpen);
export const monPin = signal<boolean>(!!s0.monPin);
export const monEdit = signal(false);
export const monItems = signal<MonId[]>(Array.isArray(s0.monItems) ? s0.monItems : ['cur', 'volt', 'mean', 'charge', 'range']);
export const monPos = signal<{ x: number; y: number } | null>(s0.monPos ?? null);
export const toggleMonitor = () => { monOpen.value = !monOpen.value; if (!monOpen.value) monEdit.value = false; };

/* ---------- log marker (screen 45) ---------- */
export const logMark = signal<{ tab: number; t: number; text: string } | null>(null);
export type LogKind = 'Logic' | 'Range' | 'Events' | 'Faults';
export const logKinds = signal<LogKind[]>(LOG_ON);
export const logFilter = signal('');

effect(() => {
  if (automated) return;
  const v = JSON.stringify({
    selMode: selMode.value, selCols: selCols.value, unitsAh: unitsAh.value, batt: batt.value, monOpen: monOpen.value, monPin: monPin.value,
    monItems: monItems.value, monPos: monPos.value,
  });
  try { localStorage.setItem(KEY, v); } catch { /* session only */ }
});

// Another unit: its time starts at 0, and the spans of the one before would show its samples.
let linkWas = -1;
effect(() => {
  const l = link.value; if (!l || l.id === linkWas) return;
  linkWas = l.id; if (l.kept) return;
  quiet(() => { if (sels.peek().some(s => s.tab === 0)) sels.value = sels.peek().filter(s => s.tab !== 0); if (mainSel.peek()?.tab === 0) mainSel.value = null; });
});

// Output on and off go into the event list the Log tab reads (the first reading after connecting is not a change).
let prevOut: boolean | null = null, prevTrips: number[] = [];
effect(() => {
  const o = unit.value.output, t = trips.value;
  if (o === null) return;
  if (prevOut !== null && o !== prevOut) {
    const why = o ? null : offCause(t.filter(x => !prevTrips.includes(x.code)).map(x => x.name));
    addEvent(o ? `Output on${unit.value.setV === null ? '' : `, ${unit.value.setV.toFixed(4)} V`}` : why ? `Output off, ${why}` : 'Output off', false, nowS(), 'output');
  }
  prevOut = o; prevTrips = t.map(x => x.code);
});
// The unit says when it regulates current: the limit was reached. One that counts them (state/unit.ts) misses none.
let prevMode: string | null = null;
effect(() => {
  const m = outMode.value;
  if (m === 'CC' && prevMode !== 'CC' && !limitCount.peek()) { const a = unit.peek().limitA; addEvent(`Limit reached${a === null ? '' : `, ${eng(a, 'A', 3)}`}`, true, nowS(), 'output'); }
  prevMode = m;
});
