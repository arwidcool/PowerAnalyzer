// Which parts of a running sequence are recorded, and what happens after its last step. Pure, tests/seqrec.test.mjs.
import { MAX_STEPS, stepSeconds, type Step } from './seqmath.ts';

/** The recording starts this long before a step and ends this long after it: the app learns the unit's place in the
 *  sequence a little late, so the whole step lies inside. Steps closer than JOIN share one recording. */
export const LEAD = 0.3, TAIL = 0.15, JOIN = 1;

/** After the last step: the output goes off, or it stays on at the last voltage. */
export type AtEnd = 'off' | 'stay';
/** How long the unit holds the last voltage by itself, should the app be gone. The longest hold it takes. */
export const STAY_HOLD = 36_000;

/** Does a recorded step reach into the times a to b of the run? */
function recIn(steps: Step[], repeat: number, a: number, b: number): boolean {
  const one = steps.reduce((x, s) => x + stepSeconds(s), 0);
  if (!(one > 0) || !steps.some(s => s.rec)) return false;
  const lo = Math.max(a, 0), hi = Math.min(b, one * repeat);
  if (hi <= lo) return false;
  if (hi - lo >= one) return true;
  for (let r = Math.floor(lo / one); r <= Math.floor(hi / one) && r < repeat; r++) {
    let t = r * one;
    for (const s of steps) { const e = t + stepSeconds(s); if (s.rec && t < hi && e > lo) return true; t = e; }
  }
  return false;
}
/** Record now? `e`: seconds into the run, `on`: recording already. */
export const wantRec = (steps: Step[], repeat: number, e: number, on: boolean) => recIn(steps, repeat, e - TAIL, e + (on ? JOIN : LEAD));

/** Recordings a whole run makes. */
export function recCount(steps: Step[], repeat: number): number {
  const count = (reps: number) => {
    let t = 0, n = 0, end = -Infinity;
    for (let r = 0; r < reps; r++) for (const s of steps) { const e = t + stepSeconds(s); if (s.rec && e > t) { if (t - end >= JOIN + TAIL) n++; end = e; } t = e; }
    return n;
  };
  if (repeat < 3) return count(repeat);
  const two = count(2), three = count(3);
  return two + (repeat - 2) * (three - two);
}

/** The steps the unit gets. To stay on, one long hold at the last voltage follows the last step: the app ends the
 *  sequence there. The unit repeats all its steps, so the repeats are then written out. */
export function sentSteps(steps: Step[], repeat: number, end: AtEnd): { steps: Step[]; repeat: number } {
  if (end === 'off') return { steps, repeat };
  const last = steps[steps.length - 1], out: Step[] = [];
  for (let r = 0; r < repeat; r++) out.push(...steps);
  out.push({ ...last, shape: 'Hold', ramp: 0, hold: STAY_HOLD, rec: false });
  return { steps: out, repeat: 1 };
}
/** What ends such a run. The unit refuses a limit while the sequence runs: it ends first. */
export const stayEnd = (steps: Step[]) => ['SOUR:SEQ:STAT OFF', `CURR:LIM ${+steps[steps.length - 1].i.toFixed(6)}`];
/** Why "Stay on" cannot run, or null. */
export const stayWhy = (n: number, repeat: number): string | null => (n * repeat + 1 > MAX_STEPS ? `Over ${MAX_STEPS} steps with the repeats.` : null);

/** The editor's step and repeat for what the unit answers. `held`: past the last step. */
export function place(n: number, sent: { steps: number; written: boolean } | null, step: number, run: number): { step: number; run: number; held: boolean } {
  if (!sent?.written || step < 1) return { step, run, held: false };
  if (step >= sent.steps) return { step: n, run: Math.floor((sent.steps - 1) / n), held: true };
  return { step: (step - 1) % n + 1, run: Math.floor((step - 1) / n) + 1, held: false };
}
