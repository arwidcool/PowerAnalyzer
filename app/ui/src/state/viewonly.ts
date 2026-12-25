// View only (mockup screen 05): the user connects to look, and nothing they click can change the unit. The link guard
// (link/guard.ts) refuses every line that is not a plain question. Pure apart from the stored choice.
import { signal } from '@preact/signals';
import { parseBool, parseLine } from './scpi.ts';

const KEY = 'pa.connect.view';
const load = () => { try { return globalThis.localStorage?.getItem(KEY) === '1'; } catch { return false; } };
export const viewOnly = signal(load());
export function setViewOnly(on: boolean) {
  viewOnly.value = on;
  try { globalThis.localStorage?.setItem(KEY, on ? '1' : '0'); } catch { /* session only */ }
}

/** `?view`: another unit's page passed the choice on. Kept like one made here, so it leaves the address. */
if (globalThis.location && new URLSearchParams(location.search).has('view')) {
  setViewOnly(true);
  const u = new URL(location.href); u.searchParams.delete('view'); history.replaceState(history.state, '', u);
}

/** Another client drives the unit (SYST:COMM:DRIV? answers 2) and the user did not take control: only questions pass,
 *  as the unit's own page rule has it. Output off always goes through. */
export const drivenElsewhere = signal(false);
export const DRIVEN = 'Another client drives the unit.';
export const drivenRefusal = (line: string): string | null =>
  (parseLine(line).every(c => c.query || c.key === '*CLS' || (c.key === 'OUTP' && parseBool(c.args) === false)) ? null : DRIVEN);

/** Questions that move the pins of the logic port, or take bytes that then are gone. */
const ACTS = new Set(['DIG:SPI:TRAN', 'DIG:I2C:SCAN', 'DIG:I2C:READ', 'DIG:I2C:WRRD', 'DIG:UART:READ']);
/** Why a line may not go in View only, or null. *CLS clears the error list of this link only. */
export const viewRefusal = (line: string): string | null =>
  (parseLine(line).every(c => (c.query && !c.keys.some(k => ACTS.has(k))) || c.key === '*CLS') ? null : 'View only. Connect again to change settings.');

/** Questions that change something for the user: they empty the error list, or restart the largest drop or the count of limits. */
const TAKES = new Set(['SYST:ERR', 'SYST:ERR:ALL', '*STB', '*ESR', 'STAT:OPER', 'STAT:QUES', 'SOUR:BATT', 'OUTP:MODE:EVEN']);
/** Why an agent that may only read cannot send a line, or null. */
export function readRefusal(line: string): string | null {
  const c = parseLine(line);
  if (!c.length) return 'Empty line.';
  if (c.some(x => !x.query)) return 'Read only. The user must allow control.';
  const bad = c.find(x => !x.keys.length || x.keys.some(k => TAKES.has(k) || ACTS.has(k)));
  return bad ? `${bad.header}? is not allowed when reading only.` : null;
}
