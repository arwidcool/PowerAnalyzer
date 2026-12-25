// What a recording's header says about the unit at its start (mockups 02 and 51), and how it reads. A field the unit did
// not tell is left out, never guessed. Pure, tests/rechead.test.mjs.
import { eng } from '../shell/format.ts';

export interface HeadExtra { firmware?: string; calDate?: string; zeroPoints?: number; rangeAuto?: boolean; range?: string; lowA?: number; midA?: number; mode?: 'CV' | 'CC' }

/** `cal`: the unit's CAL:STAT? answer, date and zero points last: "0,NONE,0,0.000000,0,20261201,251". */
export function headExtra(u: { firmware: string; rangeAuto: boolean | null; range: number; cal?: string; low?: string; mid?: string; mode: string | null }): HeadExtra {
  const h: HeadExtra = {}, c = (u.cal ?? '').split(',').map(x => x.trim());
  if (u.firmware) h.firmware = u.firmware;
  const d = /^(20\d\d)(\d\d)(\d\d)$/.exec(c[5] ?? '');
  if (d) h.calDate = `${d[1]}-${d[2]}-${d[3]}`;
  if (c.length > 6 && /^\d+$/.test(c[6])) h.zeroPoints = Number(c[6]);
  if (u.rangeAuto !== null) {
    h.rangeAuto = u.rangeAuto;
    if (!u.rangeAuto && u.range >= 0) h.range = ['LOW', 'MID', 'HIGH'][u.range];
    if (u.rangeAuto && Number(u.low) > 0 && Number(u.mid) > 0) { h.lowA = Number(u.low); h.midA = Number(u.mid); }
  }
  if (u.mode === 'CV' || u.mode === 'CC') h.mode = u.mode;
  return h;
}
const short = (a: number) => eng(a, 'A', 3).replace(/\.0+ /, ' ');
export const calText = (h: HeadExtra | null) => (h?.calDate ? `${h.calDate}${h.zeroPoints ? `, ${h.zeroPoints} zero points` : ''}` : '-');
export const rangeText = (h: HeadExtra | null) => (!h || h.rangeAuto === undefined ? '-' : !h.rangeAuto ? `Fixed${h.range ? `, ${h.range}` : ''}` : h.lowA && h.midA ? `Auto, LOW up to ${short(h.lowA)}, MID up to ${short(h.midA)}` : 'Auto');

/** RMS of every raw sample of a record, from the engine's totals: 0 mean, 3 sd, 4 mean V, 8 mean P, 9 count, 14 V and 15 P
 *  rms. NaN where the record holds rows only. */
export function rmsOf(t: ArrayLike<number>): { a: number; v: number; p: number } {
  const n = t[9], a = n > 0 ? Math.sqrt(t[0] * t[0] + (n > 1 ? t[3] * t[3] * (n - 1) / n : 0)) : NaN;
  return { a, v: t[14] > 0 ? t[14] : NaN, p: t[15] > 0 ? t[15] : NaN };
}
