// I/V sweep: its voltages, the steps the unit gets, and the points out of the measured rows. Pure, tests/sweep.test.mjs.
import { MAX_STEPS, type Step } from './seqmath.ts';

export interface SweepSet { start: number; stop: number; step: number; dwell: number; limit: number; both: boolean }
/** `back`: on the way back. `n`: raw samples in the means. `held`: the current limit held the voltage down. */
export interface Point { set: number; back: boolean; v: number; i: number; lo: number; hi: number; n: number; lost: number; held: boolean }
export const SWEEP_DEF: SweepSet = { start: 0, stop: 3.3, step: 0.1, dwell: 0.2, limit: 0.1, both: false };
export const STEP_LEAST = 0.005, DWELL_LEAST = 0.05, DWELL_MOST = 60;
/** The part of a step that is measured: the output has settled, and the next step has not begun. */
const FROM = 0.5, TO = 0.9;

/** Set voltages in order. The last one is the stop voltage, also when the steps do not end there. */
export function sweepVolts(s: SweepSet): number[] {
  const d = Math.sign(s.stop - s.start), n = d ? Math.floor(Math.abs(s.stop - s.start) / s.step + 1e-9) : 0, out: number[] = [];
  if (n > 10 * MAX_STEPS || !isFinite(n)) return Array(MAX_STEPS + 1).fill(s.start);
  for (let k = 0; k <= n; k++) out.push(+(s.start + d * k * s.step).toFixed(6));
  if (Math.abs(out[n] - s.stop) > 1e-6) out.push(s.stop); else out[n] = s.stop;
  return s.both ? [...out, ...out.slice(0, -1).reverse()] : out;
}
/** What is wrong, one line per problem. Empty: nothing. */
export function checkSweep(s: SweepSet, l: { v: number; i: number; trip: number | null }): string[] {
  const out: string[] = [], top = Math.max(s.start, s.stop), num = (x: number) => +x.toFixed(3);
  if (!(Math.min(s.start, s.stop) >= 0 && top <= l.v)) out.push(`Voltage: 0 to ${num(l.v)} V.`);
  else if (l.trip !== null && top >= l.trip) out.push(`Voltage reaches the ${num(l.trip)} V trip.`);
  if (!(s.limit > 0 && s.limit <= l.i)) out.push(`Current limit: up to ${num(l.i)} A.`);
  if (!(s.dwell >= DWELL_LEAST && s.dwell <= DWELL_MOST)) out.push(`Time per step: ${DWELL_LEAST * 1e3} ms to ${DWELL_MOST} s.`);
  if (s.start === s.stop) out.push('Start and stop are the same.');
  if (!(s.step >= STEP_LEAST)) out.push(`Step: ${STEP_LEAST * 1e3} mV or more.`);
  else if (sweepVolts(s).length > MAX_STEPS) out.push(`Over ${MAX_STEPS} points.`);
  return out;
}
export const sweepSteps = (s: SweepSet): Step[] => sweepVolts(s).map(v => ({ shape: 'Step', v, i: s.limit, ramp: 0, hold: s.dwell, rec: false, stopA: null }));
/** Rows per second the run is kept at: 100 a step or more, and no more than fit. Every row is a mean of all its samples. */
export const sweepRate = (dwell: number, seconds: number, max: number) => [10_000, 1000, 100].find(r => r * (seconds + 5) <= max) ?? 100;

/** Rows of a capture: time, means, extremes, valid samples and lost ones per row. */
export interface Rows { n: number; t: ArrayLike<number>; v: ArrayLike<number>; a: ArrayLike<number>; amin: ArrayLike<number>; amax: ArrayLike<number>; cnt: ArrayLike<number>; lostN: ArrayLike<number> }
const at = (r: Rows, t: number) => { let lo = 0, hi = r.n; while (lo < hi) { const m = (lo + hi) >> 1; if (r.t[m] < t) lo = m + 1; else hi = m; } return lo; };

/** When the first step began, in the time of the rows. The unit tells its place in the sweep a little late, so the
 *  measured voltage says it: the time at which it follows the set voltages best, within half a second of `guess`.
 *  Null when the voltage does not follow them. */
export function findStart(r: Rows, volts: number[], dwell: number, guess: number): number | null {
  if (!r.n) return null;
  const from = at(r, guess - 0.6), end = at(r, guess + 0.6 + volts.length * dwell), sv = new Float64Array(end - from + 1), sn = new Float64Array(end - from + 1);
  for (let k = from; k < end; k++) { const w = r.cnt[k], j = k - from; sv[j + 1] = sv[j] + (w > 0 ? r.v[k] * w : 0); sn[j + 1] = sn[j] + w; }
  const gap = Math.min(...volts.slice(1).map((v, k) => Math.abs(v - volts[k]))), last = r.n ? r.t[r.n - 1] : 0;
  const mean = (a: number, b: number) => { const i = Math.min(end, Math.max(from, at(r, a))) - from, j = Math.min(end, Math.max(from, at(r, b))) - from, n = sn[j] - sn[i]; return n > 0 ? (sv[j] - sv[i]) / n : NaN; };
  let best = Infinity, when = NaN, fits = 0;
  const step = Math.min(dwell / 50, 0.01);
  for (let g = guess - 0.5; g <= guess + 0.5; g += step) {
    let cost = 0, ok = 0, all = 0;
    for (let k = 0; k < volts.length && g + (k + 1) * dwell <= last; k++) {
      const e = Math.abs(mean(g + k * dwell, g + (k + 1) * dwell) - volts[k]);
      all++; if (e < gap * 0.6) ok++;
      cost += e < 2 * gap ? e : 2 * gap;
    }
    if (all && cost / all < best) { best = cost / all; when = g; fits = ok; }
  }
  return fits >= 2 ? when : null;
}
/** Can step `k` be measured: is all of its part in the rows, and not after `till`? */
export const stepIn = (r: Rows, start: number, dwell: number, k: number, till = Infinity) => r.n > 0 && Math.min(till, r.t[r.n - 1]) > start + (k + TO) * dwell;
/** Step `k`, from every raw sample in its measured part. Null without one. */
export function pointOf(r: Rows, start: number, s: SweepSet, volts: number[], k: number): Point | null {
  const a = at(r, start + (k + FROM) * s.dwell), b = at(r, start + (k + TO) * s.dwell);
  let n = 0, i = 0, v = 0, lo = Infinity, hi = -Infinity, lost = 0;
  for (let j = a; j < b; j++) { const w = r.cnt[j]; lost += r.lostN[j]; if (!(w > 0)) continue; n += w; i += r.a[j] * w; v += r.v[j] * w; if (r.amin[j] < lo) lo = r.amin[j]; if (r.amax[j] > hi) hi = r.amax[j]; }
  if (!n) return null;
  i /= n; v /= n;
  return { set: volts[k], back: s.both && k > (volts.length - 1) / 2, v, i, lo, hi, n, lost, held: i >= 0.95 * s.limit && v < volts[k] - 0.002 };
}
/** The points as CSV, behind the lines with the settings. */
export const sweepCsv = (head: string, p: Point[]) => head + 'Point,Direction,Set V,Voltage V,Current A,Lowest A,Highest A,Samples,Lost,At limit\n'
  + p.map((x, k) => [k + 1, x.back ? 'Back' : 'Forth', x.set, +x.v.toPrecision(8), +x.i.toPrecision(8), +x.lo.toPrecision(8), +x.hi.toPrecision(8), x.n, x.lost, x.held ? 1 : 0].join(',')).join('\n') + '\n';
/** Round places on an axis from `lo` to `hi`, at most `max`. */
export function ticks(lo: number, hi: number, max: number): number[] {
  if (!(hi > lo)) return [lo];
  const raw = (hi - lo) / max, d = 10 ** Math.floor(Math.log10(raw)), st = [1, 2, 5, 10].map(k => k * d).find(x => x >= raw * (1 - 1e-9))!, out: number[] = [];
  for (let k = Math.ceil(lo / st - 1e-9); k * st <= hi + st * 1e-9; k++) out.push(+(k * st).toPrecision(12));
  return out;
}
