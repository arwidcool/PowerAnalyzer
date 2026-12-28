// The Y scale of the live plot. It grows the moment data leaves it, and shrinks only when the data of the last few
// seconds needs much less, so the plot does not rescale on every pulse or on noise. Single narrow peaks are left out before (plotmath.ts scaleSpan).
export interface Steady { lo: number; hi: number; nlo: number; nhi: number; t: number }
const HOLD = 3, LESS = 0.6;

/** `data`: the least and most drawn. `want`: the same with its margins. `t`: seconds, any clock. */
export function steady(s: Steady | null, data: [number, number], want: [number, number], t: number): Steady {
  if (!s || t < s.t) return { lo: want[0], hi: want[1], nlo: want[0], nhi: want[1], t };
  if (data[0] < s.lo || data[1] > s.hi) { const lo = Math.min(s.lo, want[0]), hi = Math.max(s.hi, want[1]); return { lo, hi, nlo: want[0], nhi: want[1], t }; }
  const nlo = Math.min(s.nlo, want[0]), nhi = Math.max(s.nhi, want[1]);
  if (t - s.t < HOLD) return { ...s, nlo, nhi };
  const small = nhi - nlo < LESS * (s.hi - s.lo);
  return { lo: small ? nlo : s.lo, hi: small ? nhi : s.hi, nlo: want[0], nhi: want[1], t };
}
