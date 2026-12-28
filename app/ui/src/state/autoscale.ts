// The auto scale of a track (owner 12-27: "If I zoom out, it should give me a bigger scale. If I zoom in, a smaller one. It
// shouldn't be zooming that frequently"). It fits everything on screen, so a longer view can only need the same or more.
//   Something past the scale:  it grows at once.
//   Longer view:               it never gets smaller.
//   Else:                      smaller only when the data need less than LESS of it.
// Following live, the data are those of the last BACK seconds at least: pulses that leave a short view do not move it.
export type Range2 = [number, number];
export const BACK = 5, LESS = 0.6;

export class AutoScale {
  private at: Range2 | null = null; private win = NaN; private out = false;
  reset() { this.at = null; }
  /** `data`: the least and most to show. `want`: the same with its margins. `win`: seconds shown. `follow`: live. */
  step(data: Range2, want: Range2, win: number, follow: boolean): Range2 {
    if (!this.at || !isFinite(this.at[0]) || !isFinite(this.at[1])) { this.win = win; this.out = false; return (this.at = want); }
    if (win > this.win * (1 + 1e-9)) this.out = true; else if (win < this.win * (1 - 1e-9)) this.out = false;
    this.win = win;
    const [a, b] = this.at;
    if (data[0] < a || data[1] > b) this.at = [Math.min(a, want[0]), Math.max(b, want[1])];
    else if ((follow || !this.out) && want[1] - want[0] < LESS * (b - a)) this.at = want;
    return this.at;
  }
}
