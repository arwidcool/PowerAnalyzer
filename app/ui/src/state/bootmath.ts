// Repeat start-up: one run out of the engine's rows, the figures over all runs, the CSV. Pure, tests/bootmath.test.mjs.
// The engine runs at the sample rate: a row is one sample, so peak, charge and energy come from every raw sample.
import { ROW } from '../engine/row.ts';

export const SPS = 400_000;
export interface BootSet { runs: number; on: number; off: number; discharge: boolean }
export const BOOT_DEF: BootSet = { runs: 10, on: 1, off: 1, discharge: false };
export const RUNS_MOST = 100, ON_LEAST = 0.01, ON_MOST = 60, OFF_LEAST = 0.1, OFF_MOST = 600;
export function checkBoot(s: BootSet): string[] {
  const out: string[] = [];
  if (!(Number.isInteger(s.runs) && s.runs >= 2 && s.runs <= RUNS_MOST)) out.push(`Runs: 2 to ${RUNS_MOST}.`);
  if (!(s.on >= ON_LEAST && s.on <= ON_MOST)) out.push(`On time: ${ON_LEAST * 1e3} ms to ${ON_MOST} s.`);
  if (!(s.off >= OFF_LEAST && s.off <= OFF_MOST)) out.push(`Off time: ${OFF_LEAST * 1e3} ms to ${OFF_MOST} s.`);
  return out;
}

/** Points of one run's drawn curve at most. */
export const BINS = 2000;
/** The voltage has begun to rise: this share of the set voltage over what stood there before. */
export const RISE = 0.05;
/** Samples of the voltage needed before a start can be seen. */
export const BASE_LEAST = 400;

export interface Curve { mn: Float32Array; mx: Float32Array; mean: Float32Array; volts: Float32Array }
export interface Figures { peak: number; charge: number; settle: number | null; energy: number; missing: number }
export interface RunData extends Figures { curve: Curve; /** Sample number of the start. */ onset: number }

/** One run: fed the engine's rows as they come. Time 0 is the first sample where the voltage rises. */
export class RunAcc {
  readonly samples: number; readonly bins: number; private readonly rise: number;
  onset: number | null = null; done = false;
  /** Samples of voltage seen before the start. */
  before = 0;
  private base = 0;
  private mn: Float64Array; private mx: Float64Array; private sa: Float64Array; private sv: Float64Array; private n: Float64Array;
  private q = 0; private e = 0; private valid = 0; private peak = -Infinity;
  constructor(onSeconds: number, setV: number) {
    this.samples = Math.max(1, Math.round(onSeconds * SPS)); this.bins = Math.min(BINS, this.samples); this.rise = RISE * setV;
    this.mn = new Float64Array(this.bins).fill(Infinity); this.mx = new Float64Array(this.bins).fill(-Infinity);
    this.sa = new Float64Array(this.bins); this.sv = new Float64Array(this.bins); this.n = new Float64Array(this.bins);
  }
  take(rows: Float64Array, k: number) {
    for (let j = 0; j < k && !this.done; j++) {
      const o = j * ROW, t = rows[o], w = rows[o + 12], v = rows[o + 4];
      if (this.onset === null) {
        if (!(w > 0)) continue;
        if (this.before >= BASE_LEAST && v > this.base + this.rise) this.onset = t;
        else { this.base = this.before++ ? this.base + (v - this.base) / 400 : v; continue; }
      }
      const at = t - this.onset;
      if (at >= this.samples) { this.done = true; break; }
      // What the engine counts for a short pause goes with the row after it.
      this.q += (w > 0 ? rows[o + 1] * w : 0) + rows[o + 16]; this.e += (w > 0 ? rows[o + 9] * w : 0) + rows[o + 17];
      if (!(w > 0)) continue;
      const b = Math.floor(at * this.bins / this.samples);
      this.valid += w;
      if (rows[o + 2] < this.mn[b]) this.mn[b] = rows[o + 2];
      if (rows[o + 3] > this.mx[b]) this.mx[b] = rows[o + 3];
      if (rows[o + 3] > this.peak) this.peak = rows[o + 3];
      this.sa[b] += rows[o + 1] * w; this.sv[b] += v * w; this.n[b] += w;
      if (at === this.samples - 1) this.done = true;
    }
  }
  result(): RunData {
    const m = this.bins, curve: Curve = { mn: new Float32Array(m), mx: new Float32Array(m), mean: new Float32Array(m), volts: new Float32Array(m) };
    for (let b = 0; b < m; b++) {
      const n = this.n[b];
      curve.mn[b] = n ? this.mn[b] : NaN; curve.mx[b] = n ? this.mx[b] : NaN; curve.mean[b] = n ? this.sa[b] / n : NaN; curve.volts[b] = n ? this.sv[b] / n : NaN;
    }
    return { peak: this.valid ? this.peak : NaN, charge: this.q / SPS, energy: this.e / SPS, settle: settleTime(curve.mean, this.samples / SPS), missing: Math.max(0, this.samples - this.valid) / SPS, curve, onset: this.onset ?? 0 };
  }
}

const median = (x: number[]) => { if (!x.length) return NaN; x.sort((a, b) => a - b); const h = x.length >> 1; return x.length % 2 ? x[h] : (x[h - 1] + x[h]) / 2; };
/** Time after which the current stays near its end value (10 %, 2 uA at least). The end value is the median of the
 *  last tenth. Null: still moving in the last tenth. */
export function settleTime(mean: ArrayLike<number>, seconds: number): number | null {
  const n = mean.length, tail = Math.floor(n * 0.9), end: number[] = [];
  for (let b = tail; b < n; b++) if (isFinite(mean[b])) end.push(mean[b]);
  const f = median(end);
  if (!isFinite(f)) return null;
  const band = Math.max(0.1 * Math.abs(f), 2e-6);
  let last = -1;
  for (let b = 0; b < n; b++) if (Math.abs(mean[b] - f) > band) last = b;
  return last >= tail ? null : (last + 1) / n * seconds;
}

/** The run nearest the median of all, and the run farthest from it, by the mean difference of their curves. Null
 *  with fewer than three runs, or when all are alike. */
export function ranks(runs: { curve: { mean: Float32Array } }[]): { median: number | null; odd: number | null } {
  if (!runs.length) return { median: null, odd: null };
  if (runs.length < 3) return { median: 0, odd: null };
  const m = Math.min(...runs.map(r => r.curve.mean.length)), med = new Float64Array(m);
  for (let b = 0; b < m; b++) med[b] = median(runs.map(r => r.curve.mean[b]).filter(isFinite));
  const dist = runs.map(r => { let s = 0, n = 0; for (let b = 0; b < m; b++) { const d = Math.abs(r.curve.mean[b] - med[b]); if (isFinite(d)) { s += d; n++; } } return n ? s / n : Infinity; });
  let lo = 0, hi = 0;
  dist.forEach((d, k) => { if (d < dist[lo]) lo = k; if (d > dist[hi]) hi = k; });
  return { median: lo, odd: dist[hi] > dist[lo] ? hi : null };
}

export interface Stat { n: number; mean: number; min: number; max: number; /** Standard deviation. */ sd: number }
export function stat(x: (number | null)[]): Stat | null {
  const v = x.filter((a): a is number => a !== null && isFinite(a));
  if (!v.length) return null;
  const mean = v.reduce((s, a) => s + a, 0) / v.length;
  return { n: v.length, mean, min: Math.min(...v), max: Math.max(...v), sd: v.length > 1 ? Math.sqrt(v.reduce((s, a) => s + (a - mean) ** 2, 0) / (v.length - 1)) : 0 };
}
export const FIGURES = [['peak', 'Peak current', 'A'], ['charge', 'Charge', 'C'], ['settle', 'Settled after', 's'], ['energy', 'Energy', 'J']] as const;

/** `head`: comment lines with the settings. */
export function bootCsv(head: string, runs: Figures[]): string {
  const { median: md, odd } = ranks(runs as RunData[]), num = (x: number | null) => (x === null || !isFinite(x) ? '' : String(+x.toPrecision(8)));
  const lines = runs.map((r, k) => [k + 1, num(r.peak), num(r.charge), num(r.settle), num(r.energy), num(r.missing), k === md ? 'Median' : k === odd ? 'Differs most' : ''].join(','));
  const st = FIGURES.map(([k]) => stat(runs.map(r => r[k])));
  for (const [name, key] of [['Mean', 'mean'], ['Lowest', 'min'], ['Highest', 'max'], ['Spread', 'sd']] as const) lines.push([name, ...st.map(s => num(s ? s[key] : null)), '', ''].join(','));
  return `${head}Run,Peak A,Charge C,Settled s,Energy J,Not read s,Mark\n${lines.join('\n')}\n`;
}

/** Raw bytes held at most. Older runs lose theirs first, the median run after them, the odd run last. */
export const RAW_MOST = 96e6;
export function rawToDrop(bytes: number[], md: number | null, odd: number | null, most = RAW_MOST): number[] {
  let sum = bytes.reduce((s, b) => s + b, 0);
  const order = bytes.map((_, k) => k).filter(k => k !== md && k !== odd), out: number[] = [];
  for (const k of [md, odd]) if (k !== null && !order.includes(k)) order.push(k);
  for (const k of order) { if (sum <= most) break; if (bytes[k]) { sum -= bytes[k]; out.push(k); } }
  return out;
}
