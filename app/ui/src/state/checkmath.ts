// Pass and fail checks (screen 61). Pure. Lost samples in the span never give Pass: a value already over its limit
// stays Fail when the lost samples cannot have undone it (peak, lowest voltage, total charge, a whole pulse), and
// every other result is Unknown. The same for what the unit did not measure for over 100 µs. Its short pauses, a supply
// check or a range change, change nothing.
import { nSamples } from './samplecount.ts';

export type CheckKind = 'peak' | 'mean' | 'sleep' | 'pulse' | 'charge' | 'vmin';
export interface Check { id: number; kind: CheckKind; limit: number; /** Pulse name, for a charge per pulse check. */ pulse?: string }
export interface Measured {
  /** True when the span holds samples at all. */
  data: boolean; lost: number;
  /** Samples of longer runs without a value, not lost. */
  none?: number;
  peak: number; mean: number; vmin: number; charge: number;
  /** Mean current between the pulses, NaN with none found. */
  sleep: number;
  /** Largest charge of one whole pulse by name. */
  pulses: { name: string; q: number }[];
}
export type Result = 'pass' | 'fail' | 'unknown';
export interface Outcome { value: number; result: Result; why: string }

export const KINDS: { id: CheckKind; label: string; unit: 'A' | 'C' | 'V'; max: boolean }[] = [
  { id: 'peak', label: 'Peak current', unit: 'A', max: true },
  { id: 'mean', label: 'Mean current', unit: 'A', max: true },
  { id: 'sleep', label: 'Sleep current', unit: 'A', max: true },
  { id: 'pulse', label: 'Charge per pulse', unit: 'C', max: true },
  { id: 'charge', label: 'Total charge', unit: 'C', max: true },
  { id: 'vmin', label: 'Lowest voltage', unit: 'V', max: false },
];
/** What was kept, by any version, or is in a project: only checks this one can judge. */
export const readChecks = (v: unknown): Check[] => (Array.isArray(v) ? v.filter(c => c && typeof c.id === 'number' && typeof c.limit === 'number' && isFinite(c.limit) && KINDS.some(k => k.id === c.kind)) : []);
export const kindOf = (k: CheckKind) => KINDS.find(x => x.id === k)!;
export const checkName = (c: Check) => (c.kind === 'pulse' ? `Charge per ${c.pulse ? `${c.pulse.toLowerCase()} ` : ''}pulse` : kindOf(c.kind).label);

export function evaluate(c: Check, m: Measured): Outcome {
  const k = kindOf(c.kind);
  const p = c.kind === 'pulse' ? m.pulses.find(x => x.name === c.pulse) : undefined;
  const value = c.kind === 'peak' ? m.peak : c.kind === 'mean' ? m.mean : c.kind === 'sleep' ? m.sleep : c.kind === 'charge' ? m.charge : c.kind === 'vmin' ? m.vmin : p ? p.q : NaN;
  if (!m.data || !isFinite(value)) {
    const why = !m.data ? 'No data.' : c.kind === 'pulse' ? 'No such pulse in the span.' : c.kind === 'sleep' ? 'No sleep time.' : 'No data.';
    return { value: NaN, result: 'unknown', why };
  }
  const bad = k.max ? value > c.limit * (1 + 1e-9) : value < c.limit * (1 - 1e-9);
  // any loss in the span counts, also for one pulse type: a lost stretch can hide or cut a pulse
  const lost = m.lost, none = m.none ?? 0;
  if (lost > 0 || none > 0) {
    const certain = bad && (c.kind === 'peak' || c.kind === 'vmin' || c.kind === 'charge' || c.kind === 'pulse');
    return { value, result: certain ? 'fail' : 'unknown', why: lost > 0 ? `${nSamples(lost)} lost.` : `${nSamples(none)} not measured.` };
  }
  return { value, result: bad ? 'fail' : 'pass', why: '' };
}
/** "1 of 4 failed", "2 of 4 unknown", "All 4 passed". */
export function summary(r: Result[]): { text: string; result: Result } {
  const n = r.length, f = r.filter(x => x === 'fail').length, u = r.filter(x => x === 'unknown').length;
  if (f) return { text: `${f} of ${n} failed`, result: 'fail' };
  if (u || !n) return { text: n ? `${u} of ${n} unknown` : 'No checks', result: 'unknown' };
  return { text: n === 1 ? '1 of 1 passed' : `All ${n} passed`, result: 'pass' };
}
