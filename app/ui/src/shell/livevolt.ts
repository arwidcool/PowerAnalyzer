// The live voltage and power as measured, output on or off (owner, 12-23). Only the output button says it is off.
import { readParts } from '@/state/units';

export const voltParts = (v: number, d = 5): [string, string] => readParts(v, 'V', d);
export const wattParts = (w: number, d = 4, range = -1): [string, string] => readParts(w, 'W', d, undefined, range);
export const wattText = (w: number, d = 4, range = -1) => wattParts(w, d, range).filter(Boolean).join(' ');
export const voltText = (v: number, d = 5) => voltParts(v, d).filter(Boolean).join(' ');
