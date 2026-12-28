// The views a plot has shown, for "previous view". Pure, tests/viewhist.test.mjs.
/** A live plot that follows keeps its length only; a held one and a recording keep their span. */
export interface View { follow: boolean; t0: number; t1: number }
/** A drag or a run of wheel notches is one step: changes closer than this, ms, are one. */
export const SAME_MS = 400;
const MOST = 50;

const same = (a: View, b: View) => {
  const w = a.t1 - a.t0, eps = Math.max(1e-9, w * 1e-6);
  return a.follow === b.follow && Math.abs(w - (b.t1 - b.t0)) <= eps && (a.follow || Math.abs(a.t0 - b.t0) <= eps);
};

export class Views {
  private past: View[] = []; private now: View | null = null; private at = -Infinity;
  /** The view on screen, as often as it is drawn. */
  note(v: View, ms: number) {
    if (this.now && same(this.now, v)) return;
    if (this.now && ms - this.at >= SAME_MS) { this.past.push(this.now); if (this.past.length > MOST) this.past.shift(); }
    this.now = { ...v }; this.at = ms;
  }
  get can() { return this.past.length > 0; }
  /** The view before this one, null when there is none. It counts as shown from now. */
  back(ms: number): View | null {
    const v = this.past.pop() ?? null;
    if (v) { this.now = { ...v }; this.at = ms; }
    return v;
  }
}
