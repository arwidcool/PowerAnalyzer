// The points the live plot draws when they are not the history's own min and max: the newest SIZE points as they came,
// and the min and max of all of them per 1 ms, 10 ms, 100 ms and 1 s for windows longer than that. Every column is the
// lowest and highest point in it, never a second averaging. NaN: no value, as the current while only the voltage is known.
const SPS = 400_000, SIZE = 1 << 19, PER = 8;
export interface PtCols { mn: Float64Array; mx: Float64Array }

/** Min and max of the points per `per` samples: current, voltage, power. */
class Bins {
  t: Float64Array; y: Float32Array; head = 0; count = 0; bin = -1;
  readonly size: number; readonly per: number;
  constructor(size: number, per: number) { this.size = size; this.per = per; this.t = new Float64Array(size); this.y = new Float32Array(size * 6); }
  add(t: number, p: Float32Array, o: number) {
    const b = Math.floor(t / this.per), y = this.y;
    if (b !== this.bin || !this.count) {
      const h = this.head; this.bin = b; this.t[h] = b * this.per;
      for (let j = 0; j < 6; j++) y[h * 6 + j] = p[o + j];
      this.head = (h + 1) % this.size; if (this.count < this.size) this.count++;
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

  reset() { this.head = this.count = 0; this.from = Infinity; for (const b of this.bins) { b.head = b.count = 0; b.bin = -1; } }
  add(t: number, amn: number, amx: number, vmn: number, vmx: number, pmn: number, pmx: number) {
    const h = this.head, o = h * 6, y = this.y;
    this.t[h] = t; y[o] = amn; y[o + 1] = amx; y[o + 2] = vmn; y[o + 3] = vmx; y[o + 4] = pmn; y[o + 5] = pmx;
    if (this.from === Infinity) this.from = t;
    this.head = (h + 1) % this.size; if (this.count < this.size) this.count++;
    for (const b of this.bins) b.add(t, y, o);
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
   *  farther apart than the columns the line runs through from one to the next, over the edges of the window too. */
  draw(t0: number, t1: number, n: number, amps: PtCols, volts: PtCols, watts: PtCols, ended = false, own = 0, gaps?: ArrayLike<number>) {
    if (!this.count) return;
    const a = t0 * SPS, b = t1 * SPS, per = (b - a) / n, c0 = Math.max(0, Math.ceil((this.from - a) / per));
    const c1 = ended ? Math.min(n, Math.floor((this.t[(this.head + this.size - 1) % this.size] - a) / per)) : n;
    if (c0 >= c1) return;
    const all = [amps, volts, watts];
    for (const c of all) { c.mn.fill(NaN, c0, c1); c.mx.fill(NaN, c0, c1); }
    const need = Math.max(a, this.from);
    // The coarsest bins with 8 or more in a column, coarser still while they no longer reach back far enough.
    let k = this.bins.length - 1;
    while (k >= 0 && per / this.bins[k].per < PER) k--;
    while (k < this.bins.length - 1 && (k < 0 ? this.oldest() : this.bins[k].oldest()) > need) k++;
    const B = k < 0 ? null : this.bins[k];
    const t = B ? B.t : this.t, y = B ? B.y : this.y, size = B ? B.size : this.size, head = B ? B.head : this.head, count = B ? B.count : this.count;
    let after = -1;
    /** The line between the points i0 and i1, or on from the newest one, in the columns without a value. */
    const run = (i0: number, i1: number) => {
      const x0 = t[i0], w = i1 < 0 ? 0 : t[i1] - x0, end = i1 < 0 ? Math.min(b, x0 + own * 2.5) : t[i1];
      if (w > own * 1.5) return;
      for (let c = Math.max(c0, Math.ceil((x0 - a) / per)); c < Math.min(c1, (end - a) / per); c++) {
        if (gaps?.[c]) continue;
        const f = w ? Math.max(0, (a + (c + 0.5) * per - x0) / w) : 0;
        for (let s = 0; s < 3; s++) {
          const q = all[s], o = i0 * 6 + s * 2, r = (w ? i1 : i0) * 6 + s * 2;
          if (q.mn[c] === q.mn[c] || !(y[o] === y[o]) || !(y[r] === y[r])) continue;
          q.mn[c] = y[o] + (y[r] - y[o]) * f; q.mx[c] = y[o + 1] + (y[r + 1] - y[o + 1]) * f;
        }
      }
    };
    for (let j = 1; j <= count; j++) {
      const i = (head + size - j) % size, x = t[i];
      if (!B && own > per) { if (x <= b && !(ended && after < 0)) run(i, after); after = i; }
      if (x < a - (B ? B.per : 0)) break;
      if (x > b) continue;
      const c = Math.max(0, Math.min(n - 1, Math.floor((x - a) / per))), o = i * 6;
      if (x < a && !B) break;
      if (c < c0 || c >= c1) continue;
      for (let s = 0; s < 3; s++) {
        const q = all[s], lo = y[o + s * 2], hi = y[o + s * 2 + 1];
        if (lo !== lo) continue;
        if (!(q.mn[c] <= lo)) q.mn[c] = lo;
        if (!(q.mx[c] >= hi)) q.mx[c] = hi;
      }
    }
  }
}
