// What the live plot and the plot of a recording share: zoom, vertical fit, what counts as a drag. One place, so both
// work the same (owner 12-27: "it needs to be 1:1 on EVERYTHING"). Pure, tests/plotmath.test.mjs.

/** Shortest window of any plot, seconds: 20 samples. */
export const ZOOM_MIN = 20 / 400_000;
/** Right end of the following plot, which moves by whole columns of `step` seconds. The first column is shown while it fills: one of a 36 h window takes 2.4 min. */
export const followEnd = (now: number, step: number) => (now > 0 ? Math.max(1, Math.floor(now / step)) * step : 0);
/** One wheel step. */
export const wheelK = (deltaY: number) => (deltaY > 0 ? 1.25 : 0.8);
/** The window from `t0`, `w` long, times `k` about its share `f`, not under `min` or over `max`. That time stays where it is. */
export function zoomAbout(t0: number, w: number, f: number, k: number, min: number, max = Infinity): [number, number] {
  const nw = Math.min(max, Math.max(min, w * k)), tp = t0 + f * w;
  return [tp - f * nw, tp + (1 - f) * nw];
}
/** Moved into `lo` to `hi`, as long as before where it fits. */
export function inside(a: number, b: number, lo: number, hi: number): [number, number] {
  const w = Math.min(hi - lo, b - a), t = Math.max(lo, Math.min(a, hi - w));
  return [t, t + w];
}
/** Vertical scale around the lowest and highest value shown: room over it for the arrows of cut peaks, a little under it. */
const ROOM_TOP = 0.4, ROOM_LOW = 0.1;
export function fitScale(a: number, b: number, none: [number, number], least = 0, cut = true): [number, number] {
  if (!isFinite(a)) return none;
  const h0 = Math.max(b - a, Math.abs(b) * 4e-4, 4e-9), h = Math.max(h0, least), more = (h - h0) / 2;
  return cut ? [a - more - h * ROOM_LOW, b + more + h * ROOM_TOP] : [a - more - h * 0.06, b + more + h * 0.1];   // nothing cut: no room for values
}
/** Noise of one raw sample of the unit: current in LOW, MID and HIGH, A rms [V] 26.868. */
const NOISE_I = [0.7e-6, 33e-6, 2.5e-3];
/** The least height of a fitted scale, so the unit's own noise takes a fifth of the plot at most and never fills it (owner
 *  12-27: "it zoomed in really hard into the noise"). `range`: the range of each column. `per`: samples a drawn point is the
 *  mean of, 1 where raw samples are drawn. `a`, `b`: what is drawn. `volts`: for power. */
export function leastHeight(k: 'I' | 'V' | 'P', a: number, b: number, range: ArrayLike<number>, per: number, volts = 0): number {
  const top = Math.max(Math.abs(a), Math.abs(b));
  if (!isFinite(top)) return 0;
  if (k === 'V') return Math.max(0.02, top * 0.01);
  const n = [0, 0, 0]; for (let i = 0; i < range.length; i++) if (range[i] >= 0 && range[i] < 3) n[range[i]]++;
  const r = n.indexOf(Math.max(...n)), i = 23 * NOISE_I[r] / Math.sqrt(Math.max(1, per));
  return Math.max(top * 0.1, i * (k === 'P' ? (isFinite(volts) ? Math.abs(volts) : 0) : 1));
}
/** Scale of a trace without a value. */
export const NO_DATA: Record<'I' | 'V' | 'P', [number, number]> = { I: [0, 3], V: [0, 16], P: [0, 45] };
/** The pointer went far enough from where it went down: a drag, no click. */
export const isDrag = (dx: number, dy: number) => Math.abs(dx) + Math.abs(dy) > 4;

interface Pair { mn: ArrayLike<number>; mx: ArrayLike<number> }
const least = (c: Pair): [number, number] => {
  let a = Infinity, b = -Infinity;
  for (let i = 0; i < c.mn.length; i++) { if (c.mn[i] < a) a = c.mn[i]; if (c.mx[i] > b) b = c.mx[i]; }
  return [a, b];
};
/** A peak narrower than this many pixels ... */
const PEAK_PX = 10;
/** ... and with fewer others beside it than this share of the plot does not set the scale. A train of pulses does. */
const PEAK_SHARE = 0.1;
/** So many runs past the level make a train. Up to TALL of them may be taller than the scale: single tall peaks do not shrink
 *  the rest (owner 12-27, twice). */
const TRAIN = 3, TALL = 1 / 3;
/** The height most of the separate runs of `v` over `level` stay under, -Infinity with fewer than TRAIN. */
function reached(v: ArrayLike<number>, n: number, level: number): number {
  const top: number[] = []; let last = -9;
  for (let i = 0; i < n; i++) if (v[i] > level) { if (i - last > 3) top.push(v[i]); else if (v[i] > top[top.length - 1]) top[top.length - 1] = v[i]; last = i; }
  return top.length < TRAIN ? -Infinity : top.sort((x, y) => y - x)[Math.floor(top.length * TALL)];
}
/** The lowest and highest value that set the vertical scale (owner 12-27: "individual peaks should not have such an effect
 *  on scaling"). `peaks`: every value counts. What is left out runs off the plot with its value on it (peakdraw.ts). */
export function scaleSpan(c: Pair, gaps?: ArrayLike<number>, peaks = false): [number, number] {
  const all = least(c), n = c.mn.length;
  if (peaks || !isFinite(all[0]) || n < 4 * PEAK_PX) return all;
  // zoomed in, a column without a sample belongs to the one before it; a gap ends the run
  const lo = new Float64Array(n), hi = new Float64Array(n), ends: number[] = []; let m = 0, from = 0;
  for (let i = 0; i < n; i++) {
    if (c.mn[i] === c.mn[i]) { lo[m] = c.mn[i]; hi[m++] = c.mx[i]; }
    else if (gaps?.[i]) { if (m > from) ends.push(from = m); }
    else if (m > from) { lo[m] = lo[m - 1]; hi[m] = hi[m - 1]; m++; }
  }
  if (m > from) ends.push(m);
  // the level held for PEAK_PX pixels in a row
  let a = Infinity, b = -Infinity; from = 0;
  for (const end of ends) {
    const k = Math.min(PEAK_PX, end - from);
    for (let i = from; i + k <= end; i++) {
      let j = i, up = -Infinity, dn = Infinity;
      for (; j < i + k && (up < a || dn > b); j++) { if (lo[j] > up) up = lo[j]; if (hi[j] < dn) dn = hi[j]; }
      if (j === i + k) { if (up < a) a = up; if (dn > b) b = dn; }
    }
    from = end;
  }
  // so many pulses beside each other are the signal, no lone peaks: the scale takes in most of them
  const base = Math.max(b - a, 1e-12) * 0.1, high = reached(hi, m, b + base), low = -reached(lo.map(v => -v), m, -a + base);
  // more than PEAK_SHARE of all pixels go past it: a train, up to where that share is
  const cut = Math.floor(m * PEAK_SHARE); let over = 0, under = 0;
  for (let i = 0; i < m; i++) { if (hi[i] > b) over++; if (lo[i] < a) under++; }
  if (over > cut) b = hi.slice(0, m).sort()[m - 1 - cut];
  if (under > cut) a = lo.slice(0, m).sort()[cut];
  b = Math.max(b, high); a = Math.min(a, low);
  if (a > b) [a, b] = [b, a];
  // peaks that take little of the height stay in
  return all[1] - all[0] <= 1.5 * (b - a) ? all : [a, b];
}

/** Shortest and longest scale the axis can be set to by hand. */
const AXIS_MIN = 1e-8, AXIS_MAX = 1000;
const onLog = (r: [number, number], log: boolean, f: (lo: number, hi: number) => [number, number]): [number, number] => {
  if (!log || !(r[0] > 0)) return f(r[0], r[1]);
  const [a, b] = f(Math.log10(r[0]), Math.log10(r[1])); return b - a < 0.3 || b > 3 || a < -10 ? r : [10 ** a, 10 ** b];
};
/** The scale `r` times `k` about the value at the share `up` of its height, 0 at the bottom. */
export const axisZoom = (r: [number, number], up: number, k: number, log = false): [number, number] => onLog(r, log, (lo, hi) => {
  const h = hi - lo, n = log ? h * k : Math.min(AXIS_MAX, Math.max(AXIS_MIN, h * k)), at = lo + up * h; return [at - up * n, at + (1 - up) * n];
});
/** The scale moved by the share `by` of its height: above 0 the trace goes up. */
export const axisMove = (r: [number, number], by: number, log = false): [number, number] => onLog(r, log, (lo, hi) => [lo - by * (hi - lo), hi - by * (hi - lo)]);

/** How far a scale goes: the unit reads next to no negative current (owner 12-27: -20 mA at most), and nothing over these. */
export const AXIS_ENDS: Record<'I' | 'V' | 'P', [number, number]> = { I: [-0.02, 5], V: [-0.5, 20], P: [-0.3, 75] };
/** `r` inside the ends of its track. `move`: as long as before, stopped at the end, else cut there. */
export function axisInside(k: 'I' | 'V' | 'P', r: [number, number], move = false): [number, number] {
  const [lo, hi] = AXIS_ENDS[k];
  if (move && r[1] - r[0] <= hi - lo) return inside(r[0], r[1], lo, hi);
  const a = Math.max(lo, r[0]), b = Math.min(hi, r[1]);
  return a < b ? [a, b] : [lo, hi];
}
/** A drag to the side on the axis: right makes the trace taller. */
export const sideK = (dx: number) => Math.exp(-dx / 120);

/** How far each column shows time instead of solid colour, 0 to 1 (owner 12-27: "only when you're zoomed out"). Zoomed in, the tall
 *  columns are the edges of a waveform, far apart. Where they come within `NEAR` columns of each other, on average, the eye no longer
 *  parts them. By the columns beside it, not by the whole view: with a pulse in every other column the whole view was half way, solid
 *  with dark lines. `per`: samples a column. With few of them each is a point of the line, not a pulse too narrow to see: spread over
 *  the columns beside it, one sample was a block of 5 pixels (owner 12-28). `mix`: how far the columns beside one count with it, where not every column has a pulse. */
const TALL_PX = 14, NEAR = 3.2, FAR = 4.6, SOLID = 0.5, FULL = 0.8, BESIDE = 40, FEW = 10, MANY = 32;
export function fadeAt(top: ArrayLike<number>, bot: ArrayLike<number>, n: number, per = Infinity): { fade: Float64Array; mix: Float64Array } | null {
  if (per <= FEW) return null;
  const high = new Float64Array(n + 1), runs = new Float64Array(n + 1), cnt = new Float64Array(n + 1), ramp = (x: number, a: number, b: number) => Math.min(1, Math.max(0, (x - a) / (b - a)));
  const much = ramp(per, FEW, MANY);
  let was = false, any = false;
  for (let i = 0; i < n; i++) {
    const t = bot[i] - top[i] > TALL_PX;
    high[i + 1] = high[i] + (t ? 1 : 0); runs[i + 1] = runs[i] + (t && !was ? 1 : 0); cnt[i + 1] = cnt[i] + (top[i] === top[i] ? 1 : 0); was = t;
  }
  const fade = new Float64Array(n), mix = new Float64Array(n);
  for (let i = 0; i < n; i++) {
    const a = Math.max(0, i - BESIDE), b = Math.min(n, i + BESIDE + 1), k = cnt[b] - cnt[a];
    if (k < 2) continue;
    const tall = (high[b] - high[a]) / k, r = runs[b] - runs[a], f = much * Math.max(ramp(tall, SOLID, FULL), r > 2 ? ramp(-k / r, -FAR, -NEAR) : 0);
    if (f > 0) { any = true; fade[i] = f; mix[i] = f * ramp(-tall, -0.98, -0.88); }
  }
  return any ? { fade, mix } : null;
}
/** The share of a column's time near its top, from its mean: a signal between two values spends exactly this much there. */
export function topShare(mn: number, mx: number, av: number): number {
  return !(mx > mn) || !(av === av) ? 0.5 : Math.min(1, Math.max(0, (av - mn) / (mx - mn)));
}
/** How strong a part of a column is drawn: the part held longest in full, the rest by its time, never invisible. */
const FAINT = 0.16;
export function strength(share: number, fade: number): number {
  const r = Math.min(1, share / Math.max(share, 1 - share));
  return 1 - fade * (1 - FAINT) * (1 - r);
}
