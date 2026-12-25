// Share of time above a current, from the counted samples. Pure, tests/ccdf.test.mjs.
import type { Hist } from '../engine/hist.ts';

/** Samples at or above the lower edge of every fine bin, and one more place for "above them all". */
export function above(h: Pick<Hist, 'n'>, bins: number): Float64Array {
  const o = new Float64Array(bins + 1);
  for (let i = bins - 1; i >= 0; i--) o[i] = o[i + 1] + h.n[0][i] + h.n[1][i] + h.n[2][i] + h.n[3][i];
  return o;
}
/** "12.3 %", "0.00025 %". */
export function shareText(f: number): string {
  if (!(f > 0)) return '0 %';
  const p = Math.min(1, f) * 100, d = Math.min(12, Math.max(0, 2 - Math.floor(Math.log10(p) + 1e-9)));
  return `${+p.toFixed(d) >= 1 ? +p.toFixed(d) : p.toFixed(d).replace(/\.?0+$/, '')} %`;
}
