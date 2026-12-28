// The phone layout's sums (shell/Phone.tsx): when it applies, what it leaves out, where a finger moves the plot.

/** Under 720 px wide, or a touch screen that is low and narrow: a phone held sideways. */
export const PHONE_QUERY = '(max-width: 719.98px), (pointer: coarse) and (max-height: 500px) and (max-width: 999.98px)';

/** Desktop windows and panes: not on a phone. */
export const NOT_ON_PHONE = /^(view\.(lib|side|dock|mini|nextPane|resetLayout|resetSizes)$|view\.\w+Out$|view\.read\.|ui\.size\.)/;

/** The view after one finger moved `dx` px over a plot `pw` px wide that started at `t0`, `w` seconds long. */
export const panView = (t0: number, w: number, dx: number, pw: number): [number, number] => [t0 - dx / pw * w, t0 - dx / pw * w + w];

/** Two fingers: started `d0` px apart over fraction `f0` of the plot, now `d` apart over `f`. The time under them stays. */
export function pinchView(t0: number, w0: number, d0: number, f0: number, d: number, f: number, min: number, max: number): [number, number] {
  const w = Math.min(max, Math.max(min, w0 * d0 / d)), a = t0 + f0 * w0 - f * w;
  return [a, a + w];
}

/** A view inside a recording from `lo` to `hi`, at least `min` long. */
export function clampView(a: number, b: number, lo: number, hi: number, min: number): [number, number] {
  const w = Math.min(hi - lo, Math.max(min, b - a)), from = Math.min(hi - w, Math.max(lo, a));
  return [from, from + w];
}

/** The column to show for a tap on column `i`: the highest within `reach`, when it stands `over` above the tapped one. */
export function peakAt(mx: ArrayLike<number>, i: number, reach: number, over: number): number {
  let best = i;
  for (let k = Math.max(0, i - reach); k <= Math.min(mx.length - 1, i + reach); k++) if (mx[k] > mx[best]) best = k;
  return mx[best] - mx[i] > over ? best : i;
}
