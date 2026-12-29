// Pure maths for the selections table and the battery life panel. No imports from the app, so the tests run it alone.
// Every value comes from the raw-sample statistics the engine hands over (mean, min and max over every valid raw
// sample of the span, and the seconds those samples cover): nothing here averages an average.

export type Stat3 = [number, number, number];
/** The statistics of a span: [mean, min, max] of current, voltage and power, the seconds covered, valid samples, gap points.
 *  Covered: valid samples and the unit's pauses of 100 µs at most. Gaps: every longer run without a value, and all lost.
 *  `lost`, `skipped` and `unmeasured` hold every sample without a value once, the short pauses too.
 *  `q` and `e`: charge in C and energy in J. A short pause counts with the mean of the samples beside it (pa-dsp pair.rs),
 *  so they are not mean times seconds. The means are over valid samples only. */
export interface SpanStats extends Missing { a: Stat3; v: Stat3; p: Stat3; dur: number; n: number; gaps: number; q: number; e: number; /** Finest range a current in it was measured in, -1 none. */ fine: number }
export interface Missing { lost: number; skipped: number; unmeasured: number }

export interface SelRow {
  meanI: number; maxI: number; minI: number; meanV: number; meanP: number; dur: number; charge: number; energy: number;
  /** Seconds the unit did not measure, short pauses too. */
  unmeas: number;
  /** Finest range of its currents, -1 not known. */
  fine: number;
}
const NAN_ROW: SelRow = { meanI: NaN, maxI: NaN, minI: NaN, meanV: NaN, meanP: NaN, dur: NaN, charge: NaN, energy: NaN, unmeas: NaN, fine: -1 };

/** One table row from a span's statistics. No data in the span gives NaN, never a made-up zero. */
export function rowOf(s: SpanStats | null | undefined): SelRow {
  if (!s || !(s.n > 0) || !(s.dur > 0)) return { ...NAN_ROW };
  return { meanI: s.a[0], maxI: s.a[2], minI: s.a[1], meanV: s.v[0], meanP: s.p[0], dur: s.dur, charge: s.q, energy: s.e, unmeas: s.unmeasured / 400_000, fine: s.fine };
}

export type ColId = 'meanI' | 'maxI' | 'minI' | 'meanV' | 'meanP' | 'dur' | 'charge' | 'energy' | 'unmeas';
export interface ColDef { id: ColId; label: string; unit: 'A' | 'V' | 'W' | 's' | 'Q' | 'E'; digits: number }
/** The columns the table can show, in table order. */
export const COLS: ColDef[] = [
  { id: 'meanI', label: 'Mean I', unit: 'A', digits: 4 },
  { id: 'maxI', label: 'Max I', unit: 'A', digits: 4 },
  { id: 'minI', label: 'Min I', unit: 'A', digits: 4 },
  { id: 'meanV', label: 'Mean V', unit: 'V', digits: 5 },
  { id: 'meanP', label: 'Mean P', unit: 'W', digits: 4 },
  { id: 'charge', label: 'Charge', unit: 'Q', digits: 4 },
  { id: 'energy', label: 'Energy', unit: 'E', digits: 4 },
  { id: 'dur', label: 'Duration', unit: 's', digits: 4 },
  { id: 'unmeas', label: 'Not measured', unit: 's', digits: 4 },
];
export const DEFAULT_COLS: ColId[] = ['meanI', 'maxI', 'charge', 'energy'];

/** Change of `v` against `ref` in percent. NaN when either is missing or the reference is zero. */
export function changePct(v: number, ref: number): number {
  if (!isFinite(v) || !isFinite(ref) || ref === 0) return NaN;
  return (v - ref) / Math.abs(ref) * 100;
}

/** "+1.2 %", "0.0 %" for a change that rounds to nothing, "-" for none. */
export function pctText(pct: number): string {
  if (!isFinite(pct)) return '-';
  const r = Math.round(pct * 10) / 10 || 0;
  return `${r > 0 ? '+' : ''}${r.toFixed(1)} %`;
}

/** Tab separated text of a table: a header line, then one line per row. `cell` writes one value. */
export function tableText(head: string[], rows: string[][]): string {
  return [head, ...rows].map(r => r.join('\t')).join('\n');
}

/** Seconds from the start of a span's recording: a span is kept relative to its own recording's start, so the same
 *  stretch can be read in another recording. */
export const relSpan = (t0: number, t1: number, origin: number): [number, number] => [t0 - origin, t1 - origin];

/* ---------- battery life ---------- */

export interface BattIn {
  /** mAh */ capacity: number;
  /** percent of the remaining charge per 30 days */ selfPct: number;
  /** percent of the capacity kept back */ marginPct: number;
  /** A */ activeA: number; /** s */ activeS: number;
  /** A */ sleepA: number; /** s */ sleepS: number;
  /** Percent of the capacity left when the voltage reaches the cut-off. */ cutPct?: number;
}
export interface BattOut {
  /** Days until the charge reaches the margin. */
  days: number;
  /** True when the loop hit its limit: the battery outlasts MAX_DAYS. */
  capped: boolean;
  /** Mean current over one cycle, A. */
  meanA: number;
  /** Charge drawn per day by the load alone, mAh. */
  perDay: number;
  /** Share of the cycle's charge spent while active, 0 to 1. */
  activeShare: number;
  /** The cut-off voltage ends it, with this much charge left. */
  byCut: boolean; leftPct: number;
}
export const MAX_DAYS = 36500;

/** Battery life. Mean current = (Ia*ta + Is*ts) / (ta + ts). Each day removes mean*24 h plus the self discharge of
 *  what remains (percent per 30 days spread per day); it stops when the remaining charge reaches the margin, the
 *  last day counted in part. Null when an input is missing or negative. */
export function batteryLife(i: BattIn): BattOut | null {
  const ok = (x: number) => isFinite(x) && x >= 0;
  if (!(i.capacity > 0) || ![i.selfPct, i.marginPct, i.activeA, i.activeS, i.sleepA, i.sleepS, i.cutPct ?? 0].every(ok) || i.marginPct >= 100) return null;
  const T = i.activeS + i.sleepS;
  if (!(T > 0)) return null;
  const charge = i.activeA * i.activeS + i.sleepA * i.sleepS; // A s per cycle
  const meanA = charge / T;
  const perDay = meanA * 24 * 1000; // mAh
  const cut = i.cutPct ?? 0, byCut = cut > i.marginPct, leftPct = Math.max(cut, i.marginPct);
  const activeShare = charge > 0 ? i.activeA * i.activeS / charge : 0;
  if (leftPct >= 100) return { days: 0, capped: false, meanA, perDay, activeShare, byCut, leftPct };
  const floor = i.capacity * leftPct / 100, selfDay = i.selfPct / 100 / 30;
  if (perDay <= 0 && selfDay <= 0) return { days: Infinity, capped: true, meanA, perDay, activeShare, byCut: false, leftPct: 100 };
  let rem = i.capacity, days = 0, capped = false;
  for (;;) {
    const loss = perDay + rem * selfDay;
    if (rem - loss <= floor) { days += loss > 0 ? (rem - floor) / loss : 0; break; }
    rem -= loss; days++;
    if (days >= MAX_DAYS) { capped = true; break; }
  }
  return { days, capped, meanA, perDay, activeShare, byCut: byCut && !capped, leftPct };
}

/** Change in percent of what is shown against a reference: peak current, charge, energy and recording length.
 *  Charge and energy only when both cover the same time. Length only between recordings (NaN for Live). */
export function refChanges(v: SpanStats | null | undefined, ref: SpanStats | null | undefined, len: number, refLen: number): number[] {
  const a = rowOf(v), b = rowOf(ref), same = a.dur > 0 && b.dur > 0 && Math.abs(a.dur - b.dur) <= 0.02 * a.dur;
  return [changePct(a.maxI, b.maxI), same ? changePct(a.charge, b.charge) : NaN, same ? changePct(a.energy, b.energy) : NaN, changePct(len, refLen)];
}
