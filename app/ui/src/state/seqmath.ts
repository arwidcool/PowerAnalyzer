// Sequence maths (pure, tests/seqmath.test.mjs): the commands a run sends.
export type Shape = 'Step' | 'Ramp' | 'Hold' | 'Sine' | 'Square';
export const SHAPES: Shape[] = ['Step', 'Ramp', 'Hold', 'Sine', 'Square'];
export const MAX_STEPS = 256;
/** `ramp` is the ramp time, or the period of a sine or square step. */
export interface Step { shape: Shape; v: number; i: number; ramp: number; hold: number; rec: boolean; stopA: number | null }
const CODE: Record<Shape, string> = { Step: 'STEP', Ramp: 'RAMP', Hold: 'HOLD', Sine: 'SIN', Square: 'SQU' };
export const wave = (s: Shape) => s === 'Sine' || s === 'Square';
/** Seconds one step takes. A wave runs for its hold time. */
export const stepSeconds = (s: Step) => (wave(s.shape) ? s.hold : s.ramp + s.hold);

/** Sent before a run that turns the output on. The unit first goes to its set voltage and only then to step 1: without
 *  this an old 12 V was on the terminals before a 1 V step. */
export function startCommands(first: Step): string[] {
  return [`VOLT ${first.shape === 'Ramp' ? 0 : +first.v.toFixed(6)}`, `CURR:LIM ${+first.i.toFixed(6)}`];
}

// The unit arms the sequence and waits for the output: OUTP ON starts it.
export function runCommands(steps: Step[], repeat: number): string[] {
  const n = (x: number) => +x.toFixed(6);
  return ['SOUR:SEQ:CLE',
    ...steps.map(s => `SOUR:SEQ:ADD ${CODE[s.shape]},${n(s.v)},${n(s.i)},${n(s.shape === 'Ramp' || wave(s.shape) ? s.ramp : 0)},${n(s.hold)},${n(s.stopA ?? 0)}`),
    `SOUR:SEQ:REP ${Math.round(repeat)}`, 'SOUR:SEQ:STAT ON', 'OUTP ON'];
}
