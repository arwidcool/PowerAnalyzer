import type { Capture } from './capture';

/** "1,200,128 current, 600,064 voltage" of a recording. The unit takes four current samples and one voltage sample in five,
 * two current samples make one of 400 kSPS. An older firmware took as many of each: known by all readings of both a second, `rate`. */
export function samplesText(total: number, means: boolean, rate: number): string {
  const n = (x: number) => Math.round(x).toLocaleString('en');
  if (means || !(rate >= 9e5 && rate < Infinity)) return `${n(total / 2)} per channel`;
  return `${n(total * 0.4)} current, ${n(total * 0.2)} voltage`;
}
export const samplesOf = (c: Pick<Capture, 'counters' | 't0' | 't1' | 'means' | 'missing'>): string => {
  const k = c.counters, s = c.t1 - c.t0 - c.missing.lost / 4e5; // the time the unit was there, and all it took in it
  return samplesText(k[7]!, !!c.means, (k[7]! + k[8]! + k[9]!) / s);
};
/** "1 sample", "2,048 samples". */
export const nSamples = (n: number) => `${n.toLocaleString('en')} ${n === 1 ? 'sample' : 'samples'}`;
