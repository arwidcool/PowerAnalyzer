// When a fault cut the output, found in the live rows: the unit tells which fault it has, not when it came. Pure,
// tests/faultmoment.test.mjs.
export interface FaultRows { n: number; t: ArrayLike<number>; vmin: ArrayLike<number>; vmax: ArrayLike<number>; amax: ArrayLike<number>; cnt: ArrayLike<number> }
export interface Moment { t: number; volts: number; amps: number }
/** Seconds before the poll that saw the fault in which it can have come: two polls and a slow answer. */
export const LOOK_BACK = 2;
/** Seconds around the cut whose highest sample is the value of the fault. */
const BEFORE = 0.05, AFTER = 0.002;

/** "Turn off" at the limit: the voltage may have fallen long before, so the cut is where the current ends. */
export function limitMoment(r: FaultRows): Moment | null {
  let top = 0;
  for (let i = 0; i < r.n; i++) if (r.cnt[i] > 0 && r.amax[i] > top) top = r.amax[i];
  if (!(top > 0)) return null;
  let k = -1, volts = 0;
  for (let i = 0; i < r.n; i++) if (r.cnt[i] > 0 && r.amax[i] > top / 2) k = i;
  if (k < 0 || k + 1 >= r.n) return null;   // still flowing in the newest row
  if (isFinite(r.vmax[k])) volts = r.vmax[k];
  return { t: r.t[k + 1], volts, amps: r.amax[k] };
}

/** The last fall of the output voltage under half of its highest, with the highest voltage and current around it.
 *  Null when the output did not fall in these rows. */
export function faultMoment(r: FaultRows): Moment | null {
  // While the output falls the unit measures no current, but it does measure the voltage: such a row counts for the voltage.
  const vok = (i: number) => isFinite(r.vmin[i]) && isFinite(r.vmax[i]);
  let top = 0;
  for (let i = 0; i < r.n; i++) if (vok(i) && r.vmax[i] > top) top = r.vmax[i];
  if (!(top > 0.1)) return null;
  let k = -1;
  for (let i = r.n - 1, low = false; i >= 0; i--) {
    if (!vok(i)) continue;
    if (r.vmin[i] < top / 2) { low = true; k = i; } else if (low) break; else return null;
  }
  if (k < 0) return null;
  let volts = -Infinity, amps = -Infinity;
  for (let i = 0; i < r.n; i++) {
    if (r.t[i] < r.t[k] - BEFORE || r.t[i] > r.t[k] + AFTER) continue;
    if (vok(i) && r.vmax[i] > volts) volts = r.vmax[i];
    if (r.cnt[i] > 0 && r.amax[i] > amps) amps = r.amax[i];
  }
  // The voltage was low from the first row on: the cut came before them.
  let was = false;
  for (let i = 0; i < k; i++) if (vok(i)) { was = true; break; }
  return was ? { t: r.t[k], volts, amps } : null;
}
