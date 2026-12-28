// Why the output went off, for the Log line. Only what is known: a new fault, or an order this app sent just before.
import type { LogKind } from './sel';

/** Log filters on at start: range changes come many a second and bury the rest. */
export const LOG_ON: LogKind[] = ['Logic', 'Events', 'Faults'];
/** An order counts this long, milliseconds. */
const FRESH = 3000;
let asked: { why: string; at: number } | null = null;
export function noteOff(why: string, now = Date.now()) { asked = { why, at: now }; }
/** At the moment the output reads off. `faults`: names of faults not there at the last reading. Null: not known. */
export function offCause(faults: string[], now = Date.now()): string | null {
  const a = asked; asked = null;
  if (faults.length) return faults.join(', ');
  return a && now - a.at < FRESH ? a.why : null;
}
