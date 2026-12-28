// Trigger on time: what the engine watches (crates/pa-wasm/src/lasting.rs) and its words. Pure, tests/trigtime.test.mjs.
export type TrigKind = 'edge' | 'long' | 'short' | 'miss';
/** What Processor.watchTime takes. */
export interface TimeWatch { src: number; kind: number; high: boolean; level: number; hyst: number; seconds: number }
export interface TimeSet { src: 'I' | 'V' | 'P' | 'D' | 'X'; line: number; kind: TrigKind; /** A pulse is over the level. */ high: boolean; level: number; /** Part of the level a pulse must fall back to end. */ hyst: number; time: number }

/** One sample time and the longest time taken, seconds. */
export const TIME_MIN = 2.5e-6, TIME_MAX = 3600;
const KINDS: TrigKind[] = ['long', 'short', 'miss'];
export function timeWatch(s: TimeSet): TimeWatch | null {
  if (s.kind === 'edge' || s.src === 'X') return null;
  return { src: s.src === 'D' ? 10 + s.line : 'IVP'.indexOf(s.src), kind: KINDS.indexOf(s.kind), high: s.high, level: s.level, hyst: Math.abs(s.level) * s.hyst, seconds: s.time };
}
/** Edges in rows of lowest and highest value. An edge needs the value to have been past the level by `hyst` on the other
 *  side first: noise on a slow fall through the level is no rise. */
export class EdgeWatch {
  private below = false; private above = false;
  reset() { this.below = this.above = false; }
  row(lo: number, hi: number, level: number, hyst: number): { rise: boolean; fall: boolean } {
    const rise = this.below && hi >= level, fall = this.above && lo <= level;
    if (rise) this.below = false;
    if (fall) this.above = false;
    if (lo < level - hyst) this.below = true;
    if (hi > level + hyst) this.above = true;
    return { rise, fall };
  }
}
/** "Current over 10 mA for more than 5 ms." `level` and `time` as shown. */
export function timeWords(s: TimeSet, level: string, time: string): string {
  const what = s.src === 'D' ? `D${s.line} ${s.high ? 'high' : 'low'}` : `${s.src === 'I' ? 'Current' : s.src === 'V' ? 'Voltage' : 'Power'} ${s.high ? 'over' : 'under'} ${level}`;
  return s.kind === 'long' ? `${what} for ${time} or more.` : s.kind === 'short' ? `${what} for less than ${time}.` : `${what} not seen for ${time}.`;
}
