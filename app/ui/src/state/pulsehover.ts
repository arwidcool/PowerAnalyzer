// The pulse under the pointer, and the one after it. Pure, tests/pulsehover.test.mjs.
import type { Pulse } from './pulses';

/** `pulses` in time order. `tol`: slack at the edges, s, so a pulse narrower than a pixel is still found. */
export function pulseAt(pulses: Pulse[], t: number, tol: number): { p: Pulse; next: Pulse | null } | null {
  let lo = 0, hi = pulses.length;
  while (lo < hi) { const m = (lo + hi) >> 1; if (pulses[m].t1 + tol < t) lo = m + 1; else hi = m; }
  // the nearest of those within reach
  let best = -1, far = Infinity;
  for (let i = lo; i < pulses.length && pulses[i].t0 - tol <= t; i++) {
    const d = Math.max(0, pulses[i].t0 - t, t - pulses[i].t1);
    if (d < far) { far = d; best = i; }
  }
  return best < 0 ? null : { p: pulses[best], next: pulses[best + 1] ?? null };
}
