// The Measure tab's rows as text, from the engine's numbers (pa-dsp measure.rs) or, without raw samples, from the
// exact means and extremes of the rows. A value that cannot be given says why. Pure, for the node tests.
import { engx } from './formula.ts';

export type Id = 'mean' | 'rms' | 'min' | 'max' | 'pp' | 'freq' | 'duty' | 'rise' | 'fall' | 'settle';
/** Text, `why` true when it is a reason and not a value. */
export interface Cell { s: string; why: boolean }
export const OUT = 18, UNITS = ['A', 'V', 'W'] as const;
export interface Basic { mean: number; min: number; max: number }
const why = (s: string): Cell => ({ s, why: true }), val = (s: string): Cell => ({ s, why: false });
export const NEEDS = 'Needs raw samples';

/** `m`: the 18 numbers of one channel. `ab`: the span was chosen, so several edges are counted, not asked for. */
export function cell(id: Id, ch: number, m: ArrayLike<number> | null, b: Basic | null, ab: boolean, sig: number, dt: number): Cell {
  const u = UNITS[ch], d = ch === 1 ? sig + 2 : sig;
  if (!m) {
    if (!b) return why('-');
    switch (id) {
      case 'mean': return val(engx(b.mean, u, d));
      case 'min': return val(engx(b.min, u, d));
      case 'max': return val(engx(b.max, u, d));
      case 'pp': return val(engx(b.max - b.min, u, sig));
      case 'duty': return why(ch ? '' : NEEDS);
      default: return why(NEEDS);
    }
  }
  if (!(m[0] > 0)) return why('No data');
  const time = (v: number, w: number, none: string): Cell => {
    switch (w) {
      case 0: return v < 2 * dt ? val(`Under ${engx(2 * dt, 's', 1)}`) : val(engx(v, 's', sig));
      case 1: return why('No clear edge');
      case 2: return why(none);
      case 3: return why(ab ? `${m[6] + m[7]} edges` : 'Set A and B');
      case 4: return why('Samples lost');
      case 5: return why('Edge cut off');
      case 7: return why('Not measured');
      default: return why('Not settled');
    }
  };
  switch (id) {
    case 'mean': return val(engx(m[1], u, d));
    case 'rms': return val(engx(m[2], u, d));
    case 'min': return val(engx(m[3], u, d));
    case 'max': return val(engx(m[4], u, d));
    case 'pp': return val(engx(m[4] - m[3], u, sig));
    case 'freq': return isFinite(m[9]) ? val(engx(m[9], 'Hz', sig)) : why(m[5] ? 'No full period' : 'No clear edge');
    case 'duty': return ch ? why('') : val(`${+(m[10] * 100).toPrecision(3)} %`);
    case 'rise': return time(m[12], m[13], 'No rising edge');
    case 'fall': return time(m[14], m[15], 'No falling edge');
    case 'settle': return time(m[16], m[17], 'No edge');
  }
}
