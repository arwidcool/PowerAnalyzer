// The trips beside Set and Limit in the header: "OVP 5.200 V" and "OCP 1.000 A", three decimals (owner 12-29).
// The unit always holds a value for both. At the highest one nobody set a trip: 16 V, the start value, and 3.3 A, where
// the unit does not watch the current at all (Protect::foldSample). Both show 0.
import type { LimitKind } from './limits.ts';

export const TRIP_TOP = { V: 16, I: 3.3 } as const;

/** Set by somebody: under the highest value. */
export const tripSet = (k: LimitKind, v: number) => v > 0 && v < TRIP_TOP[k] - 5e-7;

/** What a field of a trip shows: 0 when not set, as the header does. */
export const tripShown = (k: LimitKind, v: number) => (tripSet(k, v) ? v : 0);
/** What a typed trip sends: 0 takes it away. */
export const tripSend = (k: LimitKind, v: number) => (v === 0 ? TRIP_TOP[k] : v);

/** "OVP 5.200 V", "OCP 1.000 A", 0 when not set, "-" while the unit gave no value. */
export function tripText(k: LimitKind, v: number | null): string {
  const name = k === 'V' ? 'OVP' : 'OCP';
  if (v === null || !isFinite(v)) return `${name} -`;
  return tripSet(k, v) ? `${name} ${v.toFixed(3)} ${k === 'V' ? 'V' : 'A'}` : `${name} 0`;
}
