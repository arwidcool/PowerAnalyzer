// Check of a sequence before it runs (mockup 04), and the texts of its preview. Pure, tests/seqcheck.test.mjs.
import { stepSeconds, wave, type Step } from './seqmath.ts';

/** Shortest step and shortest sine or square period the unit makes, seconds. */
export const STEP_MIN = 0.00025, PERIOD_MIN = 0.001;
/** Longest ramp and longest hold. */
export const TIME_MAX = 36000;
/** One step of the set voltage (16-bit DAC) and of the current limit (12-bit DAC). */
export const V_STEP = 237.9e-6, I_STEP = 839e-6;

export interface SeqLimits { v: number; i: number; trip: number | null }
/** What is wrong, one line per problem. Empty: nothing. */
export function checkSequence(steps: Step[], l: SeqLimits): string[] {
  if (!steps.length) return ['No steps.'];
  const out: string[] = [];
  steps.forEach((s, k) => {
    const say = (t: string) => out.push(`Step ${k + 1}: ${t}.`);
    if (!(s.v >= 0 && s.v <= l.v)) say(`over the ${+l.v.toFixed(3)} V ceiling`);
    else if (l.trip !== null && s.v >= l.trip) say(`reaches the ${+l.trip.toFixed(3)} V trip`);
    if (!(s.i >= 0 && s.i <= l.i)) say(`over the ${+l.i.toFixed(3)} A ceiling`);
    else if (s.i < 1e-6) say('current limit is 0');
    if (s.ramp > TIME_MAX || s.hold > TIME_MAX) say('longer than 10 h');
    if (stepSeconds(s) < STEP_MIN) say('shorter than 250 µs');
    if (wave(s.shape) && s.ramp < PERIOD_MIN) say('period under 1 ms');
    else if (wave(s.shape) && s.hold < s.ramp) say('shorter than its period');
    if (s.stopA !== null && s.stopA > s.i) say('stop current over its limit');
  });
  return out;
}
/** "2 A, then 1 A", or the span when it changes more often. */
export function limitWords(steps: Step[]): string {
  const c: number[] = [];
  for (const s of steps) if (c[c.length - 1] !== s.i) c.push(s.i);
  return c.length <= 2 ? c.map(x => `${x} A`).join(', then ') : `${Math.min(...c)} to ${Math.max(...c)} A`;
}
/** Times for the axis: 1, 2 or 5 steps, at most `max` after the zero, none past the end. */
export function timeTicks(total: number, max = 8): number[] {
  if (!(total > 0)) return [0];
  const raw = total / max, d = 10 ** Math.floor(Math.log10(raw)), step = [1, 2, 5, 10].map(k => k * d).find(s => s >= raw * (1 - 1e-9))!;
  const out: number[] = [];
  for (let k = 0; k * step <= total * (1 + 1e-9); k++) out.push(+(k * step).toPrecision(12));
  return out;
}
