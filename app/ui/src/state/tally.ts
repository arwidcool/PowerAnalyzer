// Totals and Statistics, each figure reset by itself: where each one counts from. The engine's sums go on, a reset keeps
// what they were. Pure, tests/tally.test.mjs.
export type TotalQ = 'charge' | 'energy' | 'mean' | 'time';
export const TOTAL_QS: TotalQ[] = ['charge', 'energy', 'mean', 'time'];
/** The engine's charge and energy since its start. */
export interface Sums { q: number; e: number }
export interface Totals { base: { charge: number; energy: number; mean: number }; at: Record<TotalQ, number> }

export const totalsFrom = (now: number): Totals => ({ base: { charge: 0, energy: 0, mean: 0 }, at: { charge: now, energy: now, mean: now, time: now } });
export function resetTotal(t: Totals, k: TotalQ | 'all', s: Sums, now: number): Totals {
  const base = { ...t.base }, at = { ...t.at };
  for (const x of k === 'all' ? TOTAL_QS : [k]) {
    at[x] = now;
    if (x === 'charge' || x === 'mean') base[x] = s.q; else if (x === 'energy') base.energy = s.e;
  }
  return { base, at };
}
/** `meanQ`: the charge of the mean current, over the time since its own reset. */
export const counted = (t: Totals, s: Sums) => ({ coulombs: s.q - t.base.charge, joules: s.e - t.base.energy, meanQ: s.q - t.base.mean });

/** The Statistics cards. `t` in stream seconds, 0 never reset. */
export type StatQ = 'i' | 'p' | 'dur' | 'q' | 'e';
export const STAT_QS: StatQ[] = ['i', 'p', 'dur', 'q', 'e'];
export type StatsFrom = Record<StatQ, { t: number; at: number }>;
export const statsFromStart = (): StatsFrom => ({ i: { t: 0, at: 0 }, p: { t: 0, at: 0 }, dur: { t: 0, at: 0 }, q: { t: 0, at: 0 }, e: { t: 0, at: 0 } });
export function resetStat(f: StatsFrom, k: StatQ | 'all', t: number, at: number): StatsFrom {
  const n = { ...f };
  for (const x of k === 'all' ? STAT_QS : [k]) n[x] = { t, at };
  return n;
}
/** The span a card counts, of the span the others show. Null: nothing since its reset yet. */
export function cardSpan(f: StatsFrom, k: StatQ, shown: [number, number]): [number, number] | null {
  const t0 = Math.max(shown[0], f[k].t);
  return shown[1] > t0 ? [t0, shown[1]] : null;
}
