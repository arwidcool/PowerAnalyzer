// Previous and next moment in a list or in a recording's rows. Pure, tests/nav.test.mjs.
const EPS = 1e-9;
/** The nearest time after (`dir` 1) or before (-1) `t`. */
export function step<T extends { t: number }>(list: T[], t: number, dir: 1 | -1): T | null {
  let best: T | null = null;
  for (const e of list) if ((e.t - t) * dir > EPS && (!best || (best.t - e.t) * dir > 0)) best = e;
  return best;
}
export interface RangeRows { n: number; t: ArrayLike<number>; range: ArrayLike<number>; gaps: ArrayLike<number>; find(t: number): number }
/** The nearest range change after or before `t`: the first row in the new range. Rows without a value do not count. */
export function rangeStep(r: RangeRows, t: number, dir: 1 | -1): { t: number; from: number; to: number } | null {
  const ok = (i: number) => !r.gaps[i] && r.range[i] >= 0;
  let j = -1;
  if (dir > 0) {
    let i = r.find(t + EPS);
    for (let k = i - 1; k >= 0; k--) if (ok(k)) { j = k; break; }
    for (; i < r.n; i++) if (ok(i)) { if (j >= 0 && r.range[i] !== r.range[j]) return { t: r.t[i], from: r.range[j], to: r.range[i] }; j = i; }
    return null;
  }
  for (let i = Math.min(r.n, r.find(t - EPS)) - 1; i >= 0; i--) if (ok(i)) { if (j >= 0 && r.range[i] !== r.range[j]) return { t: r.t[j], from: r.range[i], to: r.range[j] }; j = i; }
  return null;
}
