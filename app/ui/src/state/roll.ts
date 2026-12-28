// Columns of a plot that are kept from frame to frame. The live view moves by whole columns, so a column that was read once
// only moves to the left. Reading every row of the window again with each frame took half of the page's time at 8.5 s
// (85,000 rows a frame). A column stays the same in every frame it is in. Pure, tests/roll.test.mjs.

type Arr = Float64Array | Uint8Array | Int8Array;
/** The start of a view must meet an edge of the columns this closely, in columns. */
const MEET = 0.01;

export class Roll {
  /** Left edge of slot 0 and width of a slot, samples. */
  o = 0; per = 0; /** Slots there are. */ cap = 0;
  /** Slot of the view's first column. */
  at = 0;
  private n = 0; private key: unknown; private arrs: [Arr, number][] = [];
  /** `make`: arrays of this many slots, each with the value of an empty one. */
  private readonly make: (cap: number) => [Arr, number][];
  constructor(make: (cap: number) => [Arr, number][]) { this.make = make; }
  forget() { this.per = 0; }
  /** `n` columns from `a` on, `per` samples each. 'new': all slots are empty. 'moved': those before slot 0 are gone. */
  place(a: number, per: number, n: number, key: unknown): 'kept' | 'moved' | 'new' {
    const j = (a - this.o) / this.per, i = Math.round(j);
    if (n === this.n && key === this.key && Math.abs(per / this.per - 1) < 1e-9 && Math.abs(j - i) < MEET && i >= 0 && i < this.cap - 2) {
      this.at = i;
      if (i + n + 2 <= this.cap) return 'kept';
      const by = i - (n >> 1);
      for (const [x, none] of this.arrs) { x.copyWithin(0, by); x.fill(none, this.cap - by); }
      this.o += by * this.per; this.at = i - by;
      return 'moved';
    }
    const cap = (n >> 1) + 2 * n + 2;
    if (cap !== this.cap) { this.cap = cap; this.arrs = this.make(cap); } else for (const [x, none] of this.arrs) x.fill(none);
    this.n = n; this.key = key; this.per = per; this.at = n >> 1; this.o = a - this.at * per;
    return 'new';
  }
}
