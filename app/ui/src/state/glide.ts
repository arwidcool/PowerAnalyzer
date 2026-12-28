// The auto scale moves to its new place instead of jumping there (owner 12-27: "make the transition much smoother"). It zooms
// about one fixed value, evenly on a log scale, so 118 mA to 4 uA looks as calm as 2 mA to 1 mA. While the time is being
// zoomed it never gets smaller: pulses that come in and out of the view would throw it back and forth.
export type Span = [number, number];
/** Time constant of the glide and how long the zoom must rest before the scale gets smaller, seconds. */
const TAU = 0.08, REST = 0.22;

export class Glide {
  private at: Span | null = null; private to: Span | null = null; private from: Span | null = null;
  private f = 1; private run = 0; private t = NaN; private win = NaN; private zoomed = -Infinity;
  /** Still on its way: draw again. */
  moving = false;
  /** The scale to draw at `t` seconds. `want`: where it should go. `win`: the time shown. `now`: go there at once (typed limits). */
  step(want: Span, t: number, win: number, now = false): Span {
    if (now || !this.at || !(t >= this.t) || !(want[1] > want[0])) { this.at = this.to = want; this.f = 1; this.t = t; this.win = win; this.moving = false; return want; }
    const dt = Math.min(t - this.t, 0.04); this.t = t;   // a plot that stood still starts the glide with its first frame
    if (win !== this.win) { this.win = win; this.zoomed = t; }
    const size = (r: Span) => r[1] - r[0], to = this.to!;
    const wait = t - this.zoomed < REST && size(want) < size(to) && want[1] <= to[1] && want[0] >= to[0];
    if (!wait && (want[0] !== to[0] || want[1] !== to[1])) { this.from = this.at; this.to = want; this.f = 0; this.run = 0; }
    if (this.f < 1) {
      const x = (this.run += dt) / TAU;   // slow at both ends
      this.f = 1 - (1 + x) * Math.exp(-x);
      if (this.f > 0.995) this.f = 1;
      this.at = this.f === 1 ? this.to! : between(this.from!, this.to!, this.f);
    }
    this.moving = this.f < 1 || wait;
    return this.at!;
  }
}
/** A share `f` of the way from `a` to `b`: the size on a log scale, the place so that one value stands still. */
export function between(a: Span, b: Span, f: number): Span {
  const s0 = a[1] - a[0], s1 = b[1] - b[0], s = s0 * (s1 / s0) ** f, k = Math.abs(s1 / s0 - 1) < 0.02 ? f : (s - s0) / (s1 - s0), lo = a[0] + (b[0] - a[0]) * k;
  return [lo, lo + s];
}
