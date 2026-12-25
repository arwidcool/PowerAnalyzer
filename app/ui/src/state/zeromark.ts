// The Zeroed mark of the current reading and the settling mark of the voltage. Pure, tested in tests/zeromark.test.mjs.
// The mark goes away on a voltage or range change, because the zero belongs to both (owner 12-18).

/** When and for what the current was zeroed. `range` null: every range. */
export interface ZeroAt { at: number; v: number | null; range: number | null }
/** Zero error that gets a warning, A. */
export const DRIFT = 10e-9;
/** After a voltage step the reading is within 0.5 mV from here on, s (owner 12-17). */
export const SETTLE_S = 5;
/** Quiet time with the output off before a drift is read, and how much of it is averaged, s. */
export const QUIET_S = 5, DRIFT_S = 2;

/** Null when the zero no longer belongs to what is measured. */
export function keepZero(z: ZeroAt | null, now: { v: number | null; range: number }): ZeroAt | null {
  if (!z) return null;
  if (z.v !== now.v) return null;
  return z.range !== null && z.range !== now.range ? null : z;
}

export interface DriftRows { n: number; a: ArrayLike<number>; cnt: ArrayLike<number> }
/** Mean of every valid sample, NaN without one. With the output off the true current is zero, so this is the error. */
export function meanOf(r: DriftRows | null): number {
  let s = 0, n = 0;
  if (r) for (let i = 0; i < r.n; i++) if (r.cnt[i] > 0) { s += r.a[i] * r.cnt[i]; n += r.cnt[i]; }
  return n ? s / n : NaN;
}
/** The mean when it is a drift worth a warning, else null. Only the LOW range resolves it. */
export const driftOf = (r: DriftRows | null, range: number): number | null => { const m = meanOf(r); return range === 0 && Math.abs(m) > DRIFT ? m : null; };
