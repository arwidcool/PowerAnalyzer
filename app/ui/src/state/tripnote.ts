// The trips beside Set and Limit in the header: "OV 5.2" and "OC 50 mA", two digits.
// The unit always holds a value for both. At the highest one nobody set a trip: 16 V, the start value, and 3.3 A, where
// the unit does not watch the current at all (Protect::foldSample). Both show 0.
import type { LimitKind } from './limits.ts';

export const TRIP_TOP = { V: 16, I: 3.3 } as const;

/** Two digits: 12, 5.2, 0.52. Counted in millionths, so 1.15 does not turn into 1.1. */
function two(v: number): string {
  const u = Math.round(v * 1e6);
  if (u <= 0) return '0';
  let d = Math.max(0, 8 - String(u).length);
  let n = Math.round(u / 10 ** (6 - d));
  if (n >= 100 && d > 0) { d--; n = Math.round(u / 10 ** (6 - d)); }   // 9.96 is 10
  return (n / 10 ** d).toFixed(d);
}
/** Set by somebody: under the highest value. */
export const tripSet = (k: LimitKind, v: number) => v > 0 && v < TRIP_TOP[k] - 5e-7;

/** "OV 5.2", "OC 1.0 A", "OC 50 mA", 0 when not set, "-" while the unit gave no value. Amps from 0.1 A on. */
export function tripText(k: LimitKind, v: number | null): string {
  const name = k === 'V' ? 'OV' : 'OC';
  if (v === null || !isFinite(v)) return `${name} -`;
  if (!tripSet(k, v)) return `${name} 0`;
  if (k === 'V') return `${name} ${two(v)}`;
  return v < 0.0995 ? `${name} ${two(v * 1000)} mA` : `${name} ${two(v)} A`;
}
