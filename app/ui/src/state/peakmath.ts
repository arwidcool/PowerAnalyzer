// Peaks above the scale of a plot: which columns they are, which of them get a value, and what the plot draws so none is
// lowered. Every value here is a column's own minimum or maximum of raw samples. Pure, tests/peakmath.test.mjs.
import { outside } from './ymath.ts';

export type PeakMode = 'labels' | 'windows' | 'scale';
export const PEAK_MODES: [PeakMode, string][] = [['labels', 'Labels'], ['windows', 'Windows'], ['scale', 'In scale']];

const SPS = 400_000, BASE = 10_000, MINMAX = 2;
/** What the plot draws for `span` seconds in `n` columns. Where a column holds a picked point or more, current and power
 *  are drawn from its lowest to its highest raw sample, so a mean never lowers a peak. `rows`: from one history row (`row`
 *  samples) a column on the history has those, and only the voltage is drawn at the pick. */
export function envelope(span: number, n: number, rate: number, avg: number, row = SPS / BASE): { rate: number; avg: number; rows: boolean } {
  const col = span * SPS / n;
  if (rate >= SPS || avg === MINMAX || !(col >= SPS / rate * (1 - 1e-9))) return { rate, avg, rows: false };
  return col >= row * (1 - 1e-9) ? { rate, avg, rows: true } : { rate, avg: MINMAX, rows: false };
}

/** A run of columns past a limit: its first and last column, its most extreme one and that value. `side` 1 above. */
export interface Peak { a: number; b: number; at: number; v: number; side: 1 | -1 }
interface Pair { mn: ArrayLike<number>; mx: ArrayLike<number> }

export function cutPeaks(c: Pair, n: number, lo: number, hi: number, join = 4): Peak[] {
  return outside(c.mn, c.mx, n, lo, hi, join).map(([a, b, side]) => {
    const y = side > 0 ? c.mx : c.mn;
    let at = -1;
    for (let i = a; i <= b; i++) if (y[i] === y[i] && (at < 0 || (y[i] - y[at]) * side > 0)) at = i;
    return { a, b, at, v: y[at], side };
  });
}

/** Samples the noise is measured over, whatever a column holds. A level is the middle one of about this many values. */
const BLOCK = 40, FEW = 200;
/** The value a share `f` of the first `l` values is below, from every k-th of them. */
function level(v: Float64Array, l: number, f: number): number {
  const k = Math.max(1, Math.floor(l / FEW)), m = Math.ceil(l / k), s = new Float32Array(m);
  for (let i = 0; i < m; i++) s[i] = v[i * k];
  return s.sort()[Math.floor(m * f)];
}
const HELD = 0.5;
/** The samples that stand clearly out of the noise of the view, no value elsewhere: only those are peaks. The noise is how
 *  far BLOCK samples spread in the quieter part of the view. `shown`: the trace, where it shows means: a sample must then
 *  go twice that past it and past its usual level. Else 1.25 times that past where the samples usually end.
 *  `col`: samples a column. `held`: columns of peaks shown before: they stay until clearly under it, so noise at the
 *  border does not switch a mark on and off. */
export function clearOf(raw: Pair, shown: Pair | null, n: number, col: number, held?: Uint8Array): { mn: Float64Array; mx: Float64Array } {
  const mn = new Float64Array(n).fill(NaN), mx = new Float64Array(n).fill(NaN), g = Math.max(1, Math.ceil(BLOCK / col - 1e-9)), m = Math.ceil(n / g);
  const wide = new Float64Array(m), top = new Float64Array(m), low = new Float64Array(m); let k = 0;
  for (let c = 0; c < n; c += g) {
    let a = Infinity, b = -Infinity;
    for (let i = c; i < c + g && i < n; i++) { if (raw.mn[i] < a) a = raw.mn[i]; if (raw.mx[i] > b) b = raw.mx[i]; }
    if (a <= b) { wide[k] = b - a; top[k] = b; low[k++] = a; }
  }
  if (!k) return { mn, mx };
  const noise = level(wide, k, 0.25);
  let up = 0, dn = 0;
  if (shown) {
    const lv = new Float64Array(n); let l = 0;
    for (let i = 0; i < n; i++) if (shown.mx[i] === shown.mx[i]) lv[l++] = shown.mx[i];
    if (l) up = dn = level(lv, l, 0.5); else return { mn, mx };
  } else { up = level(top, k, 0.5); dn = level(low, k, 0.5); }
  const past = noise * (shown ? 2 : 1.25);
  for (let i = 0; i < n; i++) {
    const over = held?.[i] ? past * HELD : past;
    if (raw.mx[i] - (shown && shown.mx[i] < up ? shown.mx[i] : up) > over) mx[i] = raw.mx[i];
    if ((shown && shown.mn[i] > dn ? shown.mn[i] : dn) - raw.mn[i] > over) mn[i] = raw.mn[i];
  }
  return { mn, mx };
}
/** The trace with those samples on it, for the marks at the edge. */
export function withClear(shown: Pair, clear: Pair): { mn: Float64Array; mx: Float64Array } {
  const mn = Float64Array.from(shown.mn), mx = Float64Array.from(shown.mx);
  for (let i = 0; i < clear.mn.length && i < mn.length; i++) { if (!(mn[i] <= clear.mn[i]) && clear.mn[i] === clear.mn[i]) mn[i] = clear.mn[i]; if (!(mx[i] >= clear.mx[i]) && clear.mx[i] === clear.mx[i]) mx[i] = clear.mx[i]; }
  return { mn, mx };
}

/** `span` widened to every raw sample: In scale and Max. */
export function withRaw(span: [number, number], raw: Pair): [number, number] {
  let [a, b] = span;
  for (let i = 0; i < raw.mn.length; i++) { if (raw.mn[i] < a || a !== a) a = raw.mn[i]; if (raw.mx[i] > b || b !== b) b = raw.mx[i]; }
  return [a, b];
}

/** Up to this many peaks each gets a value where one fits. */
export const ALL_UP_TO = 8;
export interface Label { peak: number; x: number; row: number }
/** Where the values of `peaks` go, in pixels from the left of a plot `pw` wide. `width[i]`: of the text of peak i. More
 *  than eight peaks: only the tallest of each neighbourhood, one row, and no height twice (`same`: how close counts as equal).
 *  No two ever overlap. */
export function placeLabels(peaks: Peak[], width: number[], pw: number, rows: number, same: (v: number) => number = () => 0, was?: (number | undefined)[]): Label[] {
  // a value on the plot stays with its peak, in its row; a new peak takes its place only when it is clearly taller
  const held = (i: number) => was?.[i] !== undefined, tall = (i: number) => peaks[i].v * peaks[i].side + (held(i) ? Math.max(same(peaks[i].v), 0.05 * Math.abs(peaks[i].v)) : 0);
  const order = peaks.map((_, i) => i).sort((i, j) => tall(j) - tall(i) || j - i);
  const crowd = peaks.length > ALL_UP_TO, near = pw / ALL_UP_TO;
  const used: [number, number][][] = Array.from({ length: crowd ? 1 : Math.max(1, rows) }, () => []);
  const picked: number[] = [], out: Label[] = [];
  for (const i of order) {
    if (crowd) {
      if (picked.some(x => Math.abs(peaks[i].at - x) < near) || out.some(l => Math.abs(peaks[l.peak].v - peaks[i].v) <= same(peaks[i].v))) continue;
      picked.push(peaks[i].at);
    }
    const x = Math.min(pw - width[i] - 4, Math.max(4, peaks[i].at - width[i] / 2));
    const free = (u?: [number, number][]) => !!u?.every(([a, b]) => x > b + 8 || x + width[i] < a - 8), old = was?.[i];
    const row = old !== undefined && free(used[old]) ? old : used.findIndex(free);
    if (row < 0) continue;
    used[row].push([x, x + width[i]]);
    out.push({ peak: i, x, row });
  }
  return out;
}

/** The peaks of one track from frame to frame, by their time: what was shown stays shown while it is on screen. */
export class PeakMemory {
  private list: { a: number; b: number; at: number; side: 1 | -1; row?: number }[] = [];
  /** The columns of the peaks shown before, a little wider. */
  held(t0: number, colT: number, n: number): Uint8Array {
    const h = new Uint8Array(n);
    for (const p of this.list) h.fill(1, Math.max(0, Math.round((p.a - t0) / colT) - 2), Math.max(0, Math.min(n, Math.round((p.b - t0) / colT) + 3)));
    return h;
  }
  /** Takes the peaks of this frame. Returns the row each one's value was in, undefined: it had none. */
  take(peaks: Peak[], t0: number, colT: number): (number | undefined)[] {
    const was = this.list;
    this.list = peaks.map(p => {
      const a = t0 + p.a * colT, b = t0 + p.b * colT, old = was.find(o => o.side === p.side && a <= o.b + 3 * colT && b >= o.a - 3 * colT);
      return { a, b, at: t0 + p.at * colT, side: p.side, row: old?.row };
    });
    return this.list.map(p => p.row);
  }
  labelled(rows: Map<number, number>) { this.list.forEach((p, i) => { p.row = rows.get(i); }); }
}

/** The peaks shown in windows: the `most` tallest, in time order. Peaks within 2 % count as equal, the newest first, so
 *  a train of equal pulses does not change its windows with every bit of noise. */
export function pickWindows(peaks: Peak[], most: number): Peak[] {
  const top = [...peaks].sort((p, q) => (Math.abs(p.v - q.v) <= 0.02 * Math.abs(q.v) ? q.at - p.at : q.v - p.v));
  return top.slice(0, most).sort((p, q) => p.at - q.at);
}

/** The first and last column of the part around the highest one that holds half its value or more. A column without a
 *  sample does not end it. */
export function halfWidth(mx: ArrayLike<number>, n: number): [number, number] {
  let top = -1;
  for (let i = 0; i < n; i++) if (mx[i] === mx[i] && (top < 0 || mx[i] > mx[top])) top = i;
  if (top < 0) return [0, 0];
  const th = mx[top] / 2;
  let a = top, b = top;
  for (let i = top - 1; i >= 0 && !(mx[i] < th); i--) if (mx[i] === mx[i]) a = i;
  for (let i = top + 1; i < n && !(mx[i] < th); i++) if (mx[i] === mx[i]) b = i;
  return [a, b];
}

/** Digits of a peak's value: enough to tell it from the ends of a narrow scale, as a 3.299 V dip under 3.3 V. `height`: of
 *  the scale, or how far the peak is past it when that is more. */
export const peakDigits = (v: number, height: number) => Math.min(6, Math.max(3, Math.ceil(Math.log10(Math.abs(v) / (height || 1))) + 1));

/** A run this many columns wide can be one peak or many: then no number is said. */
const WIDE = 12;
/** The line over a track. `text`: a value with its unit. `top`: the end of the scale. */
export function peakLine(peaks: Peak[], mode: PeakMode, max: number, text: (v: number) => string, top = Infinity): string {
  const up = peaks.filter(p => p.side > 0), dn = peaks.filter(p => p.side < 0);
  const of = (l: Peak[], one: string) => (l.some(p => p.b - p.a >= WIDE) ? `${one[0].toUpperCase()}${one.slice(1)}s` : `${l.length} ${one}${l.length === 1 ? '' : 's'}`);
  // In scale the peaks are in; what is still past the foot of the scale keeps its own values on the plot.
  if (mode === 'scale' && !up.length && max === max) return `Peaks in scale, up to ${text(max)}`;
  if (up.length) return `${of(up, 'peak')} above scale, up to ${text(Math.max(...up.map(p => p.v)))}`;
  if (dn.length) return `${of(dn, 'dip')} below scale, down to ${text(Math.min(...dn.map(p => p.v)))}`;
  // no sample stands out of the rest: the highest one is still said
  return max > top ? `Peaks up to ${text(max)}` : 'Peaks';
}

/** A width or a length of time as a window shows it. */
export const timeLabel = (s: number) => (s >= 1 ? `${+s.toPrecision(2)} s` : s >= 1e-3 ? `${+(s * 1e3).toPrecision(2)} ms` : `${+(s * 1e6).toPrecision(2)} µs`);
