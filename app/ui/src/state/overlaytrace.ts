// The lines of the pulse overlay: every raw sample of each pulse (hard rule: zoomed in, every raw sample is drawn).
// Pure, tests/overlaytrace.test.mjs.

const SPS = 400_000;

/** The samples of one pulse out of a read of single samples that starts at sample `b0`: from where the signal first
 *  passes `level`, `len` seconds. `y`: six values a sample (engine/live/detail.ts), the current's highest is the second.
 *  Null when the read does not hold it. */
export function cutPulse(y: Float64Array, b0: number, p: { t0: number; len: number }, rowDur: number, level: number): Float64Array | null {
  const row = Math.round(rowDur * SPS), n = y.length / 6, at = Math.floor(p.t0 * SPS + 1e-6) - b0;
  if (at < 0 || at >= n) return null;
  let s = at;
  // the row the finder took the pulse to begin in, and one to each side
  for (let i = Math.max(0, at - row); i < Math.min(n, at + 2 * row); i++) if (y[i * 6 + 1] > level) { s = i; break; }
  const v = new Float64Array(Math.min(n - s, Math.max(1, Math.round(p.len * SPS))));
  for (let i = 0; i < v.length; i++) v[i] = y[(s + i) * 6 + 1];
  return v;
}

/** Points of a line over `cols` columns for `v`, `total` samples wide: [sample, value]. Every sample while there is room,
 *  else the lowest and highest sample of each column, in their order. A NaN stays one: the line breaks there. */
export function tracePoints(v: ArrayLike<number>, total: number, cols: number): [number, number][] {
  const out: [number, number][] = [], per = total / Math.max(1, cols);
  if (per <= 2) { for (let i = 0; i < v.length; i++) out.push([i, v[i]]); return out; }
  for (let c = 0; c * per < v.length; c++) {
    let lo = -1, hi = -1;
    const end = Math.min(v.length, Math.floor((c + 1) * per));
    for (let i = Math.floor(c * per); i < end; i++) {
      if (v[i] !== v[i]) continue;
      if (lo < 0 || v[i] < v[lo]) lo = i;
      if (hi < 0 || v[i] > v[hi]) hi = i;
    }
    if (lo < 0) { out.push([Math.floor(c * per), NaN]); continue; }
    out.push([Math.min(lo, hi), v[Math.min(lo, hi)]]);
    if (lo !== hi) out.push([Math.max(lo, hi), v[Math.max(lo, hi)]]);
  }
  return out;
}

/** Spans to read for a list of pulses in order of time: near neighbours together, none much over `most` seconds. */
export function readSpans<T extends { t0: number; t1: number }>(list: T[], pad: number, near = 0.05, most = 0.5): { t0: number; t1: number; list: T[] }[] {
  const out: { t0: number; t1: number; list: T[] }[] = [];
  for (const p of list) {
    const last = out[out.length - 1], a = Math.max(0, p.t0 - pad), b = p.t1 + pad;
    if (last && a - last.t1 < near && b - last.t0 <= most) { last.t1 = Math.max(last.t1, b); last.list.push(p); }
    else out.push({ t0: a, t1: b, list: [p] });
  }
  return out;
}
