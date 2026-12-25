// Avg, Min and Max of the big figures: over every raw sample since their own reset, as on a bench meter (owner 12-25).
// One reset for the average, one for the lowest and highest, each for V, A and W apart. Pure, tests/since.test.mjs.
export type SinceQ = 'v' | 'a' | 'p';
interface Acc { s: number; c: number; n: number; lo: number; hi: number; avgAt: number; mmAt: number; fine: number }
const none = (): Acc => ({ s: 0, c: 0, n: 0, lo: Infinity, hi: -Infinity, avgAt: 0, mmAt: 0, fine: -1 });

export class Since {
  private q: Record<SinceQ, Acc> = { v: none(), a: none(), p: none() };
  clear(now: number) { for (const k of ['v', 'a', 'p'] as const) this.q[k] = { ...none(), avgAt: now, mmAt: now }; }
  /** `what`: the average, or the lowest and highest. */
  reset(k: SinceQ, what: 'avg' | 'mm', now: number) {
    const x = this.q[k];
    if (what === 'avg') { x.s = x.c = x.n = 0; x.fine = -1; x.avgAt = now; } else { x.lo = Infinity; x.hi = -Infinity; x.mmAt = now; }
  }
  /** `n` samples with this mean, lowest and highest. `n` 0: the lowest and highest alone count. */
  add(k: SinceQ, mean: number, lo: number, hi: number, n: number, range = -1) {
    const x = this.q[k];
    if (lo < x.lo) x.lo = lo; if (hi > x.hi) x.hi = hi;
    if (!(n > 0) || mean !== mean) return;
    const y = mean * n - x.c, t = x.s + y; x.c = t - x.s - y; x.s = t; x.n += n; // Kahan: days of samples
    if (range >= 0 && (x.fine < 0 || range < x.fine)) x.fine = range;
  }
  get(k: SinceQ) { const x = this.q[k]; return { avg: x.n ? x.s / x.n : NaN, lo: x.lo <= x.hi ? x.lo : NaN, hi: x.lo <= x.hi ? x.hi : NaN, n: x.n, fine: x.fine, avgAt: x.avgAt, mmAt: x.mmAt }; }
}
