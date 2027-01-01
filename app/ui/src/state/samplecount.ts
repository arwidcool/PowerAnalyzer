import type { Capture } from './capture';

/** "1,200,128 current, 600,064 voltage" of a recording. The unit takes four current samples and one voltage sample in five,
 * two current samples make one of 400 kSPS. An older firmware took as many of each: known by the total a second. */
export function samplesText(total: number, seconds: number, means: boolean): string {
  const n = (x: number) => Math.round(x).toLocaleString('en');
  if (means || !(seconds > 0) || total / seconds < 9e5) return `${n(total / 2)} per channel`;
  return `${n(total * 0.4)} current, ${n(total * 0.2)} voltage`;
}
export const samplesOf = (c: Pick<Capture, 'counters' | 't0' | 't1' | 'means'>): string => samplesText(c.counters[7]!, c.t1 - c.t0, !!c.means);
/** "1 sample", "2,048 samples". */
export const nSamples = (n: number) => `${n.toLocaleString('en')} ${n === 1 ? 'sample' : 'samples'}`;
