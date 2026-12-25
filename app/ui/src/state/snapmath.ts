// Where the current steps. Pure, tests/snap.test.mjs. Also runs in the live core.
/** Noise of x[a..b) from the typical change from one sample to the next, from up to 2000 of them. */
function noise(x: ArrayLike<number>, a = 0, b = x.length): number {
  const d = new Float64Array(Math.min(2002, Math.max(0, b - a))), st = Math.max(1, Math.ceil((b - a) / 2000)); let n = 0;
  for (let i = a + 1; i < b; i += st) { const v = Math.abs(x[i] - x[i - 1]); if (v === v) d[n++] = v; }
  const s = d.subarray(0, n).sort();
  return n ? s[n >> 1] * 1.4826 / Math.SQRT2 : 0;
}
/** The same just before and just after sample `k`, the louder of the two: noise that swells is no step. */
const beside = (x: ArrayLike<number>, k: number) => Math.max(noise(x, Math.max(0, k - 48), k), noise(x, k, Math.min(x.length, k + 48)));
/** The first sample on the other side of a step in x[a..b), the one nearest to `at`, -1 when nothing stands out from
 *  the noise. A step goes from the lower to the upper third of the values here or back, in at most `most` samples.
 *  NaN: no value, never crossed. */
function stepIn(x: ArrayLike<number>, a: number, b: number, at: number, nz: number, most: number): number {
  let lo = Infinity, hi = -Infinity;
  for (let i = a; i < b; i++) { const v = x[i]; if (v < lo) lo = v; if (v > hi) hi = v; }
  const span = hi - lo;
  if (!(span > Math.max(12 * nz, 0.02 * Math.max(Math.abs(lo), Math.abs(hi))))) return -1;
  const mid = (lo + hi) / 2, low = lo + span / 3, high = hi - span / 3;
  let state = 0, since = a, cross = -1, best = -1, prev = NaN;
  for (let i = a; i < b; i++) {
    const v = x[i];
    if (v !== v) { state = 0; prev = NaN; continue; }
    if (prev === prev && (prev < mid) !== (v < mid)) cross = i;
    prev = v;
    const s = v <= low ? -1 : v >= high ? 1 : 0;
    if (!s) continue;
    if (state && s !== state && i - since <= most && (best < 0 || Math.abs(cross - at) < Math.abs(best - at)) && span > 12 * beside(x, cross)) best = cross;
    state = s; since = i;
  }
  return best;
}
/** The step nearest to sample `at`, -1 if none. Looks close by first: a small step at the pointer is not passed over
 *  for a big one farther off. Close by, a slow rise is no step: it only looks like one in a short piece. */
export function findEdge(x: ArrayLike<number>, at: number): number {
  const all = noise(x);
  for (const part of [16, 8, 4, 2, 1]) {
    const h = Math.ceil(x.length / 2 / part), a = part === 1 ? 0 : Math.max(0, Math.floor(at) - h), b = part === 1 ? x.length : Math.min(x.length, Math.floor(at) + h);
    if (part > 1 && b - a < 16) continue;
    const k = stepIn(x, a, b, at, Math.max(all, noise(x, a, b)), part === 1 ? Infinity : (b - a) / 8);
    if (k >= 0) return k;
  }
  return -1;
}
