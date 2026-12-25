// What if (screen 60): the mean current when a pulse type comes at another period or the sleep current changes. Pure.
export interface BudgetPulse { /** Charge of one pulse, C. */ q: number; /** Its length, s. */ len: number; /** Time between starts, s. */ every: number }

/** Mean current = sum(charge / period) + sleep current * the share of time not in pulses. NaN when a period is missing
 *  or the pulses would fill more than all the time. */
export function whatIfMean(pulses: BudgetPulse[], sleepA: number): number {
  let q = 0, busy = 0;
  for (const p of pulses) {
    if (!(p.every > 0)) return NaN;
    q += p.q / p.every; busy += p.len / p.every;
  }
  if (!(sleepA >= 0) || busy > 1 + 1e-9) return NaN;
  return q + sleepA * Math.max(0, 1 - busy);
}
