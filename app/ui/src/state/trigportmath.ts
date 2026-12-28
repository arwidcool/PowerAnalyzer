// The trigger port in plain values, tests/trigport.test.mjs.
/** off, on, seq: by the unit itself. The rest by the app. */
export type InAct = 'none' | 'mark' | 'rec' | 'stop' | 'toggle' | 'on' | 'off' | 'seq';
/** trig, rec: sent by the app. */
export type OutWhen = 'none' | 'trig' | 'rec' | 'on' | 'off' | 'limit' | 'step' | 'fault';
const ACT: Partial<Record<InAct, string>> = { on: 'ON', off: 'OFF', seq: 'SEQ' };
const WHEN: Partial<Record<OutWhen, string>> = { on: 'ON', off: 'OFF', limit: 'LIM', step: 'STEP', fault: 'FAUL' };
export const unitAct = (a: InAct) => ACT[a] ?? 'NONE';
export const unitWhen = (w: OutWhen) => WHEN[w] ?? 'BUS';
const back = <T extends string>(m: Partial<Record<T, string>>, s: string | undefined) => (Object.keys(m) as T[]).find(k => m[k] === s?.trim().toUpperCase());
export const actOf = (unit: string | undefined, own: string): InAct => back(ACT, unit) ?? (['mark', 'rec', 'stop', 'toggle'].includes(own) ? own as InAct : 'none');
export const whenOf = (unit: string | undefined, pulse: boolean, recPulse: boolean): OutWhen => back(WHEN, unit) ?? (pulse ? 'trig' : recPulse ? 'rec' : 'none');

/** What the app itself does on a pulse in, several at once. '': not. */
export interface OwnActs { mark: boolean; rec: '' | 'start' | 'stop' | 'toggle'; volt: number | null; zero: boolean }
export const NO_ACTS: OwnActs = { mark: false, rec: '', volt: null, zero: false };
/** The kept ones. Up to 0.1.39 it was one word. */
export function readOwn(text: string | null | undefined): OwnActs {
  if (text === 'mark') return { ...NO_ACTS, mark: true };
  if (text === 'rec' || text === 'stop' || text === 'toggle') return { ...NO_ACTS, rec: text === 'rec' ? 'start' : text };
  try {
    const o = JSON.parse(text ?? '') as Partial<OwnActs>;
    return { mark: o.mark === true, rec: o.rec === 'start' || o.rec === 'stop' || o.rec === 'toggle' ? o.rec : '', volt: typeof o.volt === 'number' && o.volt >= 0 && o.volt <= 15 ? o.volt : null, zero: o.zero === true };
  } catch { return { ...NO_ACTS }; }
}

/** TRIG:EVEN?: run, how many pulses since the unit started, and the newest ones first. */
export interface Pulses { run: number; n: number; at: number[] }
export function readPulses(s: string | null): Pulses | null {
  const x = (s ?? '').split(',').map(Number);
  return x.length < 2 || x.some(v => !isFinite(v)) ? null : { run: x[0], n: x[1], at: x.slice(2) };
}
/** The ones after `had`, oldest first, and how many of them the unit no longer holds. `had` under 0: none is new. */
export function newPulses(p: Pulses, had: number): { at: number[]; missed: number } {
  // Fewer than before: the unit started again.
  const n = had < 0 ? 0 : p.n < had ? p.n : p.n - had, at = p.at.slice(0, n).reverse();
  return { at, missed: n - at.length };
}
