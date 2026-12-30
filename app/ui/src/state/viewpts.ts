// The points the live plot draws when they are not the history's own min and max: the newest SIZE points as they came,
// and the min and max of all of them per 1 ms, 10 ms, 100 ms and 1 s for windows longer than that. Every column is the
// lowest and highest point in it, never a second averaging. NaN: no value, as the current while only the voltage is known.
import { Roll } from './roll.ts';
const SPS = 400_000, SIZE = 1 << 19, PER = 8;
export interface PtCols { mn: Float64Array; mx: Float64Array }

/** Min and max of the points per `per` samples: current, voltage, power. */
class Bins {
  t: Float64Array; y: Float32Array; head = 0; count = 0; bin = -1; /** Ever begun: bin q is at q % size. */ total = 0;
  readonly size: number; readonly per: number;
  constructor(size: number, per: number) { this.size = size; this.per = per; this.t = new Float64Array(size); this.y = new Float32Array(size * 6); }
  add(t: number, p: Float32Array, o: number) {
    const b = Math.floor(t / this.per), y = this.y;
    if (b !== this.bin || !this.count) {
      const h = this.head; this.bin = b; this.t[h] = b * this.per;
      for (let j = 0; j < 6; j++) y[h * 6 + j] = p[o + j];
      this.head = (h + 1) % this.size; this.total++; if (this.count < this.size) this.count++;
      return;
    }
    const q = ((this.head + this.size - 1) % this.size) * 6;
    for (let j = 0; j < 6; j += 2) {
      const lo = p[o + j], hi = p[o + j + 1]; if (lo !== lo) continue;
      if (!(y[q + j] <= lo)) y[q + j] = lo; if (!(y[q + j + 1] >= hi)) y[q + j + 1] = hi;
    }
  }
  oldest() { return this.count ? this.t[(this.head + this.size - this.count) % this.size] : Infinity; }
}

/** The columns of one reader as they were in the frame before. The plot and the auto scale each have their own: with one for both
 *  every read of the scale made the plot start over, up to half a million points. */
class Cols {
  mn = [0, 1, 2].map(() => new Float64Array(0)); mx = this.mn.slice();
  roll = new Roll(cap => { this.mn = this.mn.map(() => new Float64Array(cap).fill(NaN)); this.mx = this.mn.map(() => new Float64Array(cap).fill(NaN)); return [...this.mn, ...this.mx].map(x => [x, NaN]); });
  /** The points (-1) or bins in the columns, and which of them, counted from the first one ever. */
  k = -1; q0 = 0; q1 = 0; /** Everything from this time on is in them, samples. */ since = 0;
}
export class ViewPts {
  private t: Float64Array; private y: Float32Array; private head = 0; private count = 0; private bins: Bins[]; private readonly size: number;
  /** `own`: samples between the points when that never changes: finer bins hold nothing more. */
  constructor(size = SIZE, own = 1) {
    this.size = size;
    this.t = new Float64Array(size); this.y = new Float32Array(size * 6);
    this.bins = [[1 << 17, SPS / 1000], [1 << 18, SPS / 100], [1 << 17, SPS / 10], [1 << 17, SPS]].filter(b => b[1] > own).map(b => new Bins(b[0], b[1]));
  }
  /** Time of the first point, samples: before it the plot shows the history. */
  from = Infinity;
  private total = 0;

  reset() { this.head = this.count = this.total = 0; this.from = Infinity; for (const b of this.bins) { b.head = b.count = b.total = 0; b.bin = -1; } for (const u of this.cols) u.roll.forget(); }
  add(t: number, amn: number, amx: number, vmn: number, vmx: number, pmn: number, pmx: number) {
    const h = this.head, o = h * 6, y = this.y;
    this.t[h] = t; y[o] = amn; y[o + 1] = amx; y[o + 2] = vmn; y[o + 3] = vmx; y[o + 4] = pmn; y[o + 5] = pmx;
    if (this.from === Infinity) this.from = t;
    this.head = (h + 1) % this.size; this.total++; if (this.count < this.size) this.count++;
    for (const b of this.bins) b.add(t, y, o);
  }
  /** The plot's, and those of everything that reads beside it. */
  private cols = [new Cols(), new Cols()];
  private rolled(u: Cols, a: number, per: number, n: number, fine: number, k: number, need: number, b: number, c0: number, c1: number, all: PtCols[], of: number[]) {
    const r = u.roll, of3 = (k: number) => (k < 0 ? this : this.bins[k]) as { t: Float64Array; y: Float32Array; size: number; count: number; total: number };
    /** The first one at `x` or later. */
    const at = (B: ReturnType<typeof of3>, x: number) => { let lo = B.total - B.count, hi = B.total; while (lo < hi) { const m = (lo + hi) >> 1; if (B.t[m % B.size] < x) lo = m + 1; else hi = m; } return lo; };
    const wide = (k: number) => (k < 0 ? 0 : this.bins[k].per), old = (B: ReturnType<typeof of3>) => (B.count ? B.t[(B.total - B.count) % B.size] : Infinity);
    // The newest bin still grows: it is put in anew each time.
    const ends = (B: ReturnType<typeof of3>) => Math.min(B === (this as unknown) ? B.total : B.total - 1, at(B, b + 1e-6));
    const how = r.place(a, per, n, fine);
    let B = of3(u.k), to = ends(B), from = at(B, need - wide(u.k) + 1e-6);
    if (how === 'moved') { u.since = Math.max(u.since, r.o); u.q0 = Math.max(u.q0, at(B, r.o)); }
    // Points gone since stay in the columns they are in. Older ones than those: only where they are still there.
    if (how === 'new' || u.q1 < Math.max(from, B.total - B.count) || to < u.q0 || (need < u.since && old(B) > need)) {
      if (how !== 'new') { r.forget(); r.place(a, per, n, fine); }
      u.k = k; B = of3(k); from = at(B, need - wide(k) + 1e-6); to = ends(B); u.q0 = u.q1 = from; u.since = need;
    }
    const { mn, mx } = u, put = (q: number, lo3: Float64Array[], hi3: Float64Array[], c: number) => {
      const o = (q % B.size) * 6, y = B.y;
      for (let s = 0; s < 3; s++) { const lo = y[o + s * 2], hi = y[o + s * 2 + 1]; if (lo !== lo) continue; if (!(lo3[s][c] <= lo)) lo3[s][c] = lo; if (!(hi3[s][c] >= hi)) hi3[s][c] = hi; }
    };
    const fill = (q: number, e: number) => { for (; q < e; q++) { const c = Math.floor((B.t[q % B.size] - r.o) / r.per); if (c >= 0 && c < r.cap) put(q, mn, mx, c); } };
    if (need < u.since) { fill(from, u.q0); u.q0 = Math.min(from, u.q0); u.since = need; }
    if (to > u.q1) { fill(u.q1, to); u.q1 = to; }
    all.forEach((q, s) => { q.mn.set(mn[of[s]].subarray(r.at + c0, r.at + c1), c0); q.mx.set(mx[of[s]].subarray(r.at + c0, r.at + c1), c0); });
    if (u.k < 0 || !B.total) return;
    const q = B.total - 1, x = B.t[q % B.size], c = Math.max(0, Math.floor((x - a) / per));
    if (x > b || x < a - wide(u.k) || c < c0 || c >= c1) return;
    const y = B.y, o = (q % B.size) * 6;
    all.forEach((w, s) => { const lo = y[o + of[s] * 2], hi = y[o + of[s] * 2 + 1]; if (lo !== lo) return; if (!(w.mn[c] <= lo)) w.mn[c] = lo; if (!(w.mx[c] >= hi)) w.mx[c] = hi; });
  }
  private oldest() { return this.count ? this.t[(this.head + this.size - this.count) % this.size] : Infinity; }

  /** Samples between the points held from `a` (samples) on: the points themselves, or bins of them once they are gone. */
  step(a: number, own: number) {
    if (this.from > a) return Infinity;
    if (this.oldest() <= a) return own;
    return this.bins.find(b => b.oldest() <= a)?.per ?? Infinity;
  }

  /** Puts the points from t0 to t1 (seconds) into the columns, in place of the history from the first point on.
   *  `ended`: no more points come, after the last one the history stays. `own`: samples between the points. Where they are
   *  farther apart than the columns the line runs through from one to the next, over the edges of the window too. A null
   *  trace is left as it is. `beside`: not the plot itself reads, but the scale, the strip or a peak. */
  draw(t0: number, t1: number, n: number, amps: PtCols | null, volts: PtCols, watts: PtCols | null, ended = false, own = 0, gaps?: ArrayLike<number>, beside = false) {
    if (!this.count) return;
    const a = t0 * SPS, b = t1 * SPS, per = (b - a) / n, c0 = Math.max(0, Math.ceil((this.from - a) / per));
    // The points can come after the rows: past the newest one, and the line on from it, the history stands. Cleared to the end, the
    // plot was empty there for a frame.
    const newest = (this.t[(this.head + this.size - 1) % this.size] - a) / per, c1 = Math.min(n, ended ? Math.floor(newest) : Math.floor(newest + own * 2.5 / per) + 1);
    if (c0 >= c1) return;
    const in3 = [amps, volts, watts], of = [0, 1, 2].filter(s => in3[s]), all = of.map(s => in3[s]!), S = of.length;
    for (const c of all) { c.mn.fill(NaN, c0, c1); c.mx.fill(NaN, c0, c1); }
    const need = Math.max(a, this.from);
    // The coarsest bins with 8 or more in a column, coarser still while they no longer reach back far enough.
    let k = this.bins.length - 1;
    while (k >= 0 && per / this.bins[k].per < PER) k--;
    // Zoomed in past the points, where they are still held: else the bins, or the stretch stayed empty.
    const fine = k, sparse = k < 0 && own > per && this.oldest() <= need;
    while (k < this.bins.length - 1 && (k < 0 ? this.oldest() : this.bins[k].oldest()) > need) k++;
    if (!sparse) { this.rolled(this.cols[beside ? 1 : 0], a, per, n, fine, k, need, b, c0, c1, all, of); return; }
    const { t, y, size, head, count } = this;
    let after = -1;
    /** The line between the points i0 and i1, or on from the newest one, in the columns without a value. */
    const run = (i0: number, i1: number) => {
      const x0 = t[i0], w = i1 < 0 ? 0 : t[i1] - x0, end = i1 < 0 ? Math.min(b, x0 + own * 2.5) : t[i1];
      if (w > own * 1.5) return;
      for (let c = Math.max(c0, Math.ceil((x0 - a) / per)); c < Math.min(c1, (end - a) / per); c++) {
        if (gaps?.[c]) continue;
        const f = w ? Math.max(0, (a + (c + 0.5) * per - x0) / w) : 0;
        for (let s = 0; s < S; s++) {
          const q = all[s], o = i0 * 6 + of[s] * 2, r = (w ? i1 : i0) * 6 + of[s] * 2;
          if (q.mn[c] === q.mn[c] || !(y[o] === y[o]) || !(y[r] === y[r])) continue;
          q.mn[c] = y[o] + (y[r] - y[o]) * f; q.mx[c] = y[o + 1] + (y[r + 1] - y[o + 1]) * f;
        }
      }
    };
    // From the first point past the end on, the newest first.
    let lo = 0, hi = count; while (lo < hi) { const m = (lo + hi) >> 1; if (t[(head + size - 1 - m) % size] > b) lo = m + 1; else hi = m; }
    for (let j = Math.max(1, lo); j <= count; j++) {
      const i = (head + size - j) % size, x = t[i];
      if (x <= b && !(ended && after < 0)) run(i, after);
      after = i; if (x < a) break;
      if (x > b) continue;
      const c = Math.max(0, Math.min(n - 1, Math.floor((x - a) / per))), o = i * 6;
      if (c < c0 || c >= c1) continue;
      for (let s = 0; s < S; s++) {
        const q = all[s], j = o + of[s] * 2, lo = y[j], hi = y[j + 1];
        if (lo !== lo) continue;
        if (!(q.mn[c] <= lo)) q.mn[c] = lo;
        if (!(q.mx[c] >= hi)) q.mx[c] = hi;
      }
    }
  }
}
