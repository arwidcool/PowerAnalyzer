// When a check fails: what to do and when. Judges the live view's window up to now, whatever tab is open. Pure,
// tests/checkact.test.mjs. The switches and the doing are in checkrun.ts.
import { evaluate, type Check, type CheckKind, type Measured } from './checkmath.ts';

export type Act = 'sound' | 'save' | 'stop' | 'off';
export type Acts = Record<Act, boolean>;
export const NONE: Acts = { sound: false, save: false, stop: false, off: false };
/** Seconds of raw samples one save holds, and saves before it stops by itself. */
export const SAVE_GAP = 30, SAVE_MAX = 10;
/** The voltage has this long to come up after the output goes on. */
export const V_SETTLE = 0.5;
/** Pulses are looked for in this many seconds at most. */
export const PULSE_MAX = 20;

export interface ActState {
  /** Samples from here on count: the output was last seen off, or it was turned off for a failed check. */
  since: number;
  /** The output was seen to go on, NaN while off. */
  onAt: number;
  /** End of the last look: nothing between two looks is missed. */
  last: number;
  /** A fail was acted on and the window has not been clean since. */
  failing: boolean; lastFail: number;
  lastSave: number; saves: number;
}
export const fresh = (now: number): ActState => ({ since: now, onAt: NaN, last: now, failing: false, lastFail: -Infinity, lastSave: -Infinity, saves: 0 });

/** The span a check is judged on now, null: not yet. A mean needs its whole window, a peak does not. */
export function spanFor(k: CheckKind, s: ActState, now: number, win: number): [number, number] | null {
  if (k === 'mean') return now - win >= s.since ? [now - win, now] : null;
  if (k === 'sleep' || k === 'pulse') { const w = Math.min(win, PULSE_MAX); return k === 'pulse' ? [Math.max(s.since, now - w), now] : now - w >= s.since ? [now - w, now] : null; }
  if (k === 'charge') return [Math.max(s.since, now - win), now];
  const from = k === 'vmin' ? Math.max(s.since, s.onAt + V_SETTLE) : s.since, t0 = Math.max(from, Math.min(now - win, s.last));
  return t0 < now ? [t0, now] : null;
}
export interface Failed { c: Check; value: number }
export function failed(list: Check[], s: ActState, now: number, win: number, measure: (t0: number, t1: number, k: CheckKind) => Measured): Failed[] {
  const out: Failed[] = [];
  for (const c of list) {
    const w = spanFor(c.kind, s, now, win); if (!w) continue;
    const o = evaluate(c, measure(w[0], w[1], c.kind));
    if (o.result === 'fail') out.push({ c, value: o.value });
  }
  return out;
}
/** One look: with the output off nothing is judged. `look` gives the failed checks. */
export function decide(s0: ActState, now: number, win: number, acts: Acts, output: boolean, look: (s: ActState) => Failed[]): { s: ActState; todo: Act[]; fails: Failed[] } {
  const s = now < s0.last ? fresh(now) : { ...s0 }; // a new link counts from zero
  if (!output) return { s: { ...s, since: now, onAt: NaN, last: now, failing: false }, todo: [], fails: [] };
  if (isNaN(s.onAt)) s.onAt = now;
  const fails = look(s), todo: Act[] = [];
  s.last = now;
  if (fails.length) {
    s.lastFail = now;
    if (acts.off) todo.push('off');
    if (!s.failing) {
      if (acts.sound) todo.push('sound');
      if (acts.stop) todo.push('stop');
      if (acts.save && now - s.lastSave >= SAVE_GAP && s.saves < SAVE_MAX) { todo.push('save'); s.lastSave = now; s.saves++; }
    }
    s.failing = true;
    if (acts.off) s.since = now;
  } else if (now - s.lastFail >= win) s.failing = false;
  return { s, todo, fails };
}
