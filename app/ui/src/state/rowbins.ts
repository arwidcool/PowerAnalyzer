// Rows of a recording put together to longer points: the weighted mean or the lowest and highest. Pure, tests/rowbins.test.mjs.
import type { Bins } from '../engine/live/detail';
import { captureKind, mark, settleQuiet } from './gapkind.ts';

const SPS = 400_000;
type Nums = ArrayLike<number>;
export interface BinRows { n: number; t: Nums; a: Nums; v: Nums; p: Nums; amin: Nums; amax: Nums; vmin: Nums; vmax: Nums; pmin: Nums; pmax: Nums; cnt: Nums; gaps: Nums; gapN: Nums; range: Nums; find(t: number): number }

/** Points of `per` samples from t0 to t1. A row counts whole in the point it starts in. */
export function rowBins(r: BinRows, t0: number, t1: number, per: number, extremes: boolean): Bins {
  const at = (t: number) => Math.floor(t * SPS / per + 1e-6), b0 = Math.max(0, at(t0)), n = Math.max(0, at(t1) - b0 + 1);
  const y = new Float64Array(n * 6).fill(NaN), g = new Uint8Array(n), w = new Float64Array(n * 2);
  const put = (k: number, lo: number, hi: number) => { if (!(y[k] <= lo)) y[k] = lo; if (!(y[k + 1] >= hi)) y[k + 1] = hi; };
  const add = (k: number, x: number) => { y[k] = (y[k] === y[k] ? y[k] : 0) + x; };
  for (let i = r.find(b0 * per / SPS - 1e-9); i < r.n; i++) {
    const c = at(r.t[i]) - b0; if (c >= n) break; if (c < 0) continue;
    const kind = captureKind(r, i), k = r.cnt[i], o = c * 6;
    if (kind) mark(g, c, kind, !r.gapN[i]);
    const onlyV = !(k > 0) && r.gaps[i] === 3;
    if (extremes) {
      if (k > 0) { put(o, r.amin[i], r.amax[i]); put(o + 4, r.pmin[i], r.pmax[i]); }
      if (k > 0 || onlyV) put(o + 2, r.vmin[i], r.vmax[i]);
      continue;
    }
    if (k > 0) { add(o, r.a[i] * k); add(o + 4, r.p[i] * k); w[c * 2] += k; add(o + 2, r.v[i] * k); w[c * 2 + 1] += k; }
    else if (onlyV) { add(o + 2, r.v[i]); w[c * 2 + 1] += 1; }
  }
  if (!extremes) for (let c = 0; c < n; c++) {
    const o = c * 6;
    y[o] /= w[c * 2]; y[o + 4] /= w[c * 2]; y[o + 2] /= w[c * 2 + 1];
    y[o + 1] = y[o]; y[o + 3] = y[o + 2]; y[o + 5] = y[o + 4];
  }
  settleQuiet(g, c => y[c * 6 + 2] !== y[c * 6 + 2]);
  return { b0, n, per, y, g, from: 0 };
}
