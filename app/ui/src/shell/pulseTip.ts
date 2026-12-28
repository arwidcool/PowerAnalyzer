// Hover a pulse: its width, peak and charge and the time to the next start, under the values in the hover card. Pulses
// are those of the Pulses tab (state/pulses.ts), counted over the part shown.
import { analysis, compute, level, pulsesUsed, levelAuto, searchLater, type Analysis } from '@/state/analysis';
import { pulseAt } from '@/state/pulsehover';
import { packedOf, touching, unpackPulses } from '@/state/pulses';
import { eng, span } from './format';
import { fmtQ } from './Selections';
import { L, R, type HoverInfo } from './plot';

/** A plot that follows moves every frame: counted again this often, ms. */
const AGAIN_MS = 500;
let kept: { a: Analysis; key: string; at: number } | null = null;

/** Null: not searched yet. The live view is searched in the worker: here it held the page up for 20 ms and more, twice a second. */
function found(tab: number, t0: number, t1: number, t: number): Analysis | null {
  // the search of the Pulses tab has it already
  const cur = analysis.peek();
  if (pulsesUsed.peek() && cur && cur.tab === tab && !cur.why && t >= cur.t0 && t <= cur.t1) return cur;
  const key = `${tab}|${levelAuto.peek() ? 'auto' : level.peek()}|${(t1 - t0).toPrecision(6)}`, now = performance.now();
  const same = kept && kept.key === key && kept.a.t0 === t0 && kept.a.t1 === t1;
  if (same) return kept!.a;
  if (kept && kept.key === key && now - kept.at < AGAIN_MS && t >= kept.a.t0 && t <= kept.a.t1) return kept.a;
  if (!tab && searchLater(t0, t1, a => { kept = { a, key, at: performance.now() }; }) !== 'none') return kept && kept.key === key && kept.a.tab === tab && t >= kept.a.t0 && t <= kept.a.t1 ? kept.a : null;
  kept = { a: compute(tab, t0, t1), key, at: now };
  return kept.a;
}

/** The hover card with the pulse's figures, when the pointer is on one. */
export function withPulse(h: HoverInfo | null, tab: number, t0: number, t1: number, cv: HTMLCanvasElement): HoverInfo | null {
  if (!h) return h;
  const pw = cv.clientWidth - L - R; if (!(pw > 10) || !(t1 > t0)) return h;
  const per = (t1 - t0) / pw, t = t0 + (h.x - L) * per;
  const a = found(tab, t0, t1, t); if (!a) return h;
  const x = packedOf(a.found), tol = 3 * per, [i, j] = touching(x, t - tol, t + tol);
  const hit = i < j ? pulseAt(unpackPulses(x, i, Math.min(j + 1, x.length / 10)), t, tol) : null;
  if (!hit) return h;
  const { p, next } = hit, row = (name: string, v: string) => ({ c: 'transparent', name, v, hot: false });
  return { ...h, rows: [...h.rows, row('Pulse width', p.cut ? `over ${span(p.len)}` : span(p.len)), row('Pulse peak', eng(p.peak, 'A', 4)), row('Pulse charge', fmtQ(p.q)),
    row('Next pulse', next ? `after ${span(next.t0 - p.t0)}` : 'not in view')] };
}
