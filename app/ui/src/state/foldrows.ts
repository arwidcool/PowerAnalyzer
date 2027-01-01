// Two rows of a recording as one: the sums of their samples, their lowest and highest, every sample without a value once.
// Pure, tests/foldrows.test.mjs.
import { lostAt, LOST_MAX, type Rows } from './pyramid.ts';
import { captureKind, LOST, SKIPPED, withKind, worse } from './gapkind.ts';

/** Row `j` into row `i`, the one before it. */
export function joinRow(r: Rows, i: number, j: number) {
  const lost = lostAt(r, i) + lostAt(r, j);
  const n = r.cnt[i], m = r.cnt[j], g = Math.floor(r.gapN[i]), h = Math.floor(r.gapN[j]), ki = captureKind(r, i), kj = captureKind(r, j);
  const mean = (x: Float64Array) => { if (m > 0) x[i] = n > 0 ? (x[i] * n + x[j] * m) / (n + m) : x[j]; };
  // The voltage without a current is told where there is nothing better.
  if (!n && !m && r.gaps[j] === 3) r.v[i] = r.gaps[i] === 3 ? (r.v[i] * g + r.v[j] * h) / (g + h) : r.v[j];
  mean(r.a); mean(r.v); mean(r.p);
  const ends = (lo: Float32Array | Float64Array, hi: Float32Array | Float64Array, a: boolean, b: boolean) => {
    if (b && (!a || lo[j] < lo[i])) lo[i] = lo[j];
    if (b && (!a || hi[j] > hi[i])) hi[i] = hi[j];
  };
  ends(r.amin, r.amax, n > 0, m > 0); ends(r.pmin, r.pmax, n > 0, m > 0); ends(r.vmin, r.vmax, n > 0 || r.gaps[i] === 3, m > 0 || r.gaps[j] === 3);
  r.cnt[i] = n + m;
  r.lostN[i] = Math.min(lost, LOST_MAX); r.skipN[i] += r.skipN[j]; r.unmeasN[i] += r.unmeasN[j]; r.fillA[i] += r.fillA[j]; r.fillP[i] += r.fillP[j];
  const held = r.gaps[i] === 1 || r.gaps[j] === 1, only = !held && (r.gaps[i] === 3 || r.gaps[j] === 3);
  if (held) {
    const k = worse(r.gaps[i] === 1 ? ki : 0, r.gaps[j] === 1 ? kj : 0) || LOST;
    r.gapN[i] = withKind(g + h, k); r.gaps[i] = 1;
  } else if (only) { r.gapN[i] = g + h; r.gaps[i] = 3; }
  else r.gaps[i] = r.cnt[i] > 0 ? 0 : 2;
  if (r.cnt[i] > 0 || only) r.range[i] = Math.max(r.range[i], r.range[j]);
  else if (!held) r.range[i] = worse(ki, kj) === SKIPPED ? -2 : -1;
}
