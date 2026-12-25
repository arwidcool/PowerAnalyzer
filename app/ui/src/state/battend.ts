// The end of a battery by its voltage (pure, tests/battend.test.mjs): the charge left when the voltage under load
// first falls below the cut-off. Load current times the resistance is what the voltage falls below the no-load curve.
import { ocvAt } from './battmath.ts';

export interface BattEnd { /** One cell, 0 to 100 % in equal steps. */ curve: number[]; cells: number; /** One cell, ohm. */ res: number; /** One cell, V. */ cut: number }

/** Percent of the charge still in it when the no-load voltage of one cell falls below `volts`. 0: it never does, 100: from the start. */
export function socAtVolts(curve: number[], volts: number): number {
  const n = curve.length - 1;
  if (curve[n] < volts) return 100;
  for (let i = n - 1; i >= 0; i--) if (curve[i] < volts) return ((i + (volts - curve[i]) / (curve[i + 1] - curve[i])) / n) * 100;
  return 0;
}
/** The same for a battery at a load current. Null when a value is missing. */
export function endSoc(b: BattEnd, amps: number): number | null {
  if (!(b.res >= 0) || !(b.cut >= 0) || !(b.cells >= 1) || !(amps >= 0)) return null;
  return socAtVolts(b.curve, b.cut + amps * b.res);
}
/** Volts of the pack under load. */
export const loadVolts = (b: BattEnd, soc: number, amps: number) => b.cells * (ocvAt(b.curve, soc) - amps * b.res);
