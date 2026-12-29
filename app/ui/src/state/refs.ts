// Reference recordings drawn dashed over the plot (screens 41 and 67): up to 5, each with its colour and offset. The
// one overlay of before is a list of one. On the live view a reference starts at the left edge while the view follows
// and stays with the data while it is paused.
import { signal, computed, effect } from '@preact/signals';
import type { Series } from '@/shell/plot';
import { css, logRange } from '@/shell/plot';
import { tabs, activeTab, type Tab } from './capture';
import { events, frameTick, windowCols, shownCols, liveRate, liveAvg } from './stream';
import { pickedCols } from './recview';
import { rawRev } from './rawzoom';
import { hold } from './view';
import { viewNow, viewOf, tabName, ovPick } from './sel';
import type { ColsOut } from './pyramid';
import type { SpanStats } from './selmath';

export const MAX_REFS = 5;
/** `tab`: the recording (0 is Live), `off`: seconds it is moved later, `c`: its colour, 0 to 4. */
export interface Ref { tab: number; off: number; c: number; on: boolean }
/** As set. A closed recording keeps its place here, so undoing the close brings its reference back. */
export const refs = signal<Ref[]>([]);
/** The references whose recording is open. */
export const refList = computed(() => refs.value.filter(r => r.tab === 0 || tabs.value.some(t => t.id === r.tab)).slice(0, MAX_REFS));
export const refVar = (r: Ref) => `--rf${r.c + 1}`;
/** Align by drag is on: a drag moves a reference instead of selecting. */
export const alignDrag = signal(false);
effect(() => { if (!refList.value.length) alignDrag.value = false; });

export const refOf = (tab: number) => refList.value.find(r => r.tab === tab);
export const refsFull = () => refList.value.length >= MAX_REFS;
export function addRef(tab: number, off = 0, c?: number, on = true): boolean {
  if (refOf(tab)) return true;
  if (refsFull()) return false;
  const now = refList.peek(), all = refs.peek(), free = (l: Ref[]) => [0, 1, 2, 3, 4].find(i => !l.some(r => r.c === i));
  const pick = c !== undefined && !now.some(r => r.c === c) ? c : free(all) ?? free(now) ?? 0;
  refs.value = [...all.filter(r => r.tab !== tab), { tab, off, c: pick, on }];
  return true;
}
export const removeRef = (tab: number) => { refs.value = refs.peek().filter(r => r.tab !== tab); };
const edit = (tab: number, p: Partial<Ref>) => { refs.value = refs.peek().map(r => (r.tab === tab ? { ...r, ...p } : r)); };
export const showRef = (tab: number, on: boolean) => edit(tab, { on });
export const moveRef = (tab: number, off: number) => edit(tab, { off });
/** The reference a drag moves: the picked one, else the first one drawn. */
export function dragRef(main: number): Ref | undefined {
  const l = refList.value.filter(r => r.on && r.tab !== main);
  return l.find(r => r.tab === ovPick.value) ?? l[0];
}

/* ---------- time ---------- */
/** Time on the live axis the references start from. */
const live = { o: 0 };
/** Each live draw: the left edge of a following view is where the references start. */
export function liveEdge(t0: number, held: boolean) { if (!held) live.o = t0; }
/** The live view jumped to another time: the references go with it. */
export function liveShift(d: number) { live.o += d; }
const tabOf = (id: number): Tab | undefined => tabs.value.find(t => t.id === id);
const originOf = (tab: number) => (tab === 0 ? live.o : tabOf(tab)?.cap.t0 ?? 0);
/** A time in whole nanoseconds, so the same view gives the same key. */
const ns = (s: number) => Math.round(s * 1e9) / 1e9;
/** The span of a reference's own time under the view [t0, t1] of `main`. */
function under(r: Ref, main: number, t0: number, t1: number): [number, number] {
  const a = originOf(r.tab) - r.off + ns(t0 - originOf(main));
  return [a, a + ns(t1 - t0)];
}

/** When a trigger fired: a recording's trigger point, or the newest trigger in the paused live view. */
export function markOf(tab: number): number | null {
  if (tab) return tabOf(tab)?.mark ?? null;
  const v = viewNow.live; if (!hold.value || !v) return null;
  return events.value.filter(e => e.kind === 'trigger' && e.text !== 'Trigger, auto' && e.t >= v[0] && e.t <= v[1]).pop()?.t ?? null;
}
/** Offset that lines the source's trigger point up with the shown one's. Null without both. */
export function triggerOffset(main: number, src: number): number | null {
  const a = markOf(main), b = markOf(src);
  return a === null || b === null ? null : ns(originOf(src) + a - originOf(main) - b);
}
/** Why the references cannot be aligned at the trigger, or null. */
export function whyNoTrigger(main: number): string | null {
  if (main === 0 && !hold.value) return 'Pause the plot first.';
  if (markOf(main) === null) return main === 0 ? 'No trigger in view.' : `No trigger point in ${tabName(main)}.`;
  return refList.value.some(r => r.tab !== main && markOf(r.tab) !== null) ? null : 'No trigger point in the references.';
}
/** Aligns every reference that has a trigger point. Returns the names of those without one. */
export function alignAll(main: number): string[] {
  const miss: string[] = [];
  refs.value = refs.peek().map(r => {
    if (r.tab === main || !refOf(r.tab)) return r;
    const off = triggerOffset(main, r.tab);
    if (off === null) { miss.push(tabName(r.tab)); return r; }
    return { ...r, off };
  });
  return miss;
}

/* ---------- what is drawn ---------- */
type Part = 'amps' | 'volts' | 'watts';
export interface RefDraw { r: Ref; w: ColsOut; ext: Record<Part, [number, number]>; log: ReturnType<typeof logRange> }
/** The columns of each reference for one view: read again only when the view, the offset or the recording changes. */
const kept = new Map<number, { cap: unknown; key: string; d: RefDraw }>();
effect(() => { const l = refList.value; for (const id of [...kept.keys()]) if (!l.some(r => r.tab === id)) kept.delete(id); });

function extent(w: ColsOut, k: Part): [number, number] {
  let a = Infinity, b = -Infinity; const c = w[k];
  for (let i = 0; i < c.mn.length; i++) { if (c.mn[i] < a) a = c.mn[i]; if (c.mx[i] > b) b = c.mx[i]; }
  return [a, b];
}
/** The references drawn over the view [t0, t1] of `main`, in `n` columns. */
export function refsFor(main: number, t0: number, t1: number, n: number): RefDraw[] {
  const out: RefDraw[] = [];
  for (const r of refList.value) {
    if (!r.on || r.tab === main) continue;
    const [a, b] = under(r, main, t0, t1), cap = tabOf(r.tab)?.cap, key = `${a}|${b}|${n}|${cap?.n}|${liveRate.value}|${liveAvg.value}|${rawRev.value}`, k = kept.get(r.tab);
    // Live moves on under the same times: read each time
    if (cap && k && k.cap === cap && k.key === key) { k.d.r = r; out.push(k.d); continue; }
    const w = cap ? pickedCols(tabOf(r.tab)!, a, b, n) : shownCols(a, b, n);
    const d: RefDraw = { r, w, ext: { amps: extent(w, 'amps'), volts: extent(w, 'volts'), watts: extent(w, 'watts') }, log: logRange(w.amps) };
    if (cap) kept.set(r.tab, { cap, key, d });
    out.push(d);
  }
  return out;
}
/** The dashed traces of one track. */
export const refSeries = (d: RefDraw[], k: Part): Series[] => d.map(x => ({ c: css(refVar(x.r)), cols: x.w[k], gaps: x.w.gaps, w: 1.4, overlay: true }));
/** A track's data range grown to hold the references. */
export const withRefs = (d: RefDraw[], k: Part, a: number, b: number): [number, number] => [Math.min(a, ...d.map(x => x.ext[k][0])), Math.max(b, ...d.map(x => x.ext[k][1]))];
/** The same for the log axis. */
export function logWith(d: RefDraw[], l: ReturnType<typeof logRange>): ReturnType<typeof logRange> {
  const has = d.filter(x => x.ext.amps[1] > 0);
  return { min: Math.min(l.min, ...has.map(x => x.log.min)), max: Math.max(l.max, ...has.map(x => x.log.max)), hidden: l.hidden || d.some(x => x.log.hidden) };
}
/** Any reference has a value a log axis cannot show. */
export const refsHidden = (main: number) => refList.value.some(r => r.on && r.tab !== main && !!kept.get(r.tab)?.d.log.hidden);

const sums = new Map<number, { cap: unknown; key: string; s: SpanStats }>();
/** Statistics of the part of a reference under the shown view, from its raw samples. */
export function refStats(r: Ref, main: number): SpanStats | null {
  const v = viewOf(main); if (!v) return null;
  const [a, b] = under(r, main, v[0], v[1]), cap = tabOf(r.tab)?.cap;
  if (!cap) return windowCols(a, b, 1).stats;
  const key = `${a}|${b}|${cap.n}`, k = sums.get(r.tab);
  if (k && k.cap === cap && k.key === key) return k.s;
  const s = cap.cols(a, b, 1).stats;
  sums.set(r.tab, { cap, key, s });
  return s;
}
/** Live as a reference grows: a new number about four times a second, so its trace and its figure stay together. */
export const refTick = computed(() => (refList.value.some(r => r.tab === 0 && r.on) ? Math.floor(frameTick.value / 15) : 0));
/** What the drawn plot depends on here. */
export const refKey = () => refList.value.map(r => `${r.tab},${r.off},${r.c},${r.on}`).join(';');

/** The tab menu's row: over Live from the recording itself, else over what is on screen. */
export function useAsRef(id: number): boolean {
  if (!addRef(id)) return false;
  if (activeTab.peek() === id) activeTab.value = 0;
  return true;
}
/** Offset as text: "+12.0 ms", "-3.50 s", "0 s" when it is under a nanosecond. */
export function fmtOff(off: number): string {
  if (Math.abs(off) < 1e-9) return '0 s';
  const a = Math.abs(off), [d, u, k] = a >= 1 ? [3, 's', 1] : a >= 1e-3 ? [3, 'ms', 1e3] : a >= 1e-6 ? [3, 'µs', 1e6] : [3, 'ns', 1e9] as [number, string, number];
  const v = a * k, dig = Math.max(0, d - String(Math.floor(v)).length);
  return `${off < 0 ? '-' : '+'}${v.toFixed(dig)} ${u}`;
}
