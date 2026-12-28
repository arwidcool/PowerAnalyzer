// Drawn points read again from the raw samples, put into the plot's columns. Pure.
import type { Bins } from '../engine/live/detail';
import { isQuiet, kindOf, mark, settle } from './gapkind.ts';

const SPS = 400_000;
interface Pair { mn: Float64Array; mx: Float64Array; av?: Float64Array }
/** `before`: the range just before the first column and how long a point is, seconds, once samples are laid in. */
export interface Drawing { amps: Pair; volts: Pair; watts: Pair; gaps: Uint8Array; range?: Int8Array; before?: [number, number] }
const mm = (c: Pair, i: number, lo: number, hi: number) => { if (!(c.mn[i] <= lo)) c.mn[i] = lo; if (!(c.mx[i] >= hi)) c.mx[i] = hi; };

/** The bins in place of the rows, from where they are whole on. `a`: first sample of the plot, `col`: samples a column. */
export function lay(z: Bins, a: number, col: number, n: number, w: Drawing) {
  const c0 = Math.max(0, Math.ceil((z.from * SPS - a) / col)), mid = z.per === 1 ? 0 : z.per / 2;
  if (c0 >= n) return;
  for (const q of [w.amps, w.volts, w.watts]) { q.mn.fill(NaN, c0); q.mx.fill(NaN, c0); }
  w.gaps.fill(0, c0);
  const rg = z.r && w.range, m = z.m, all = [w.amps.av, w.volts.av, w.watts.av];
  let at = -1, k = 0; const sum = [0, 0, 0];
  // The mean of a column from its own samples: a row of 40 gave a dozen columns the same one, and their shades came in blocks.
  const mean = () => { if (at >= 0) for (let s = 0; s < 3; s++) if (all[s]) all[s]![at] = k ? sum[s] / k : NaN; k = 0; sum.fill(0); };
  if (rg) {
    rg.fill(-1, c0);
    if (!c0) { let i = Math.min(z.n, Math.floor(a / z.per) - z.b0) - 1; while (i >= 0 && z.r![i] < 0) i--; if (i >= 0) w.before = [z.r![i], z.per / SPS]; }
  }
  for (let i = Math.max(0, Math.floor(a / z.per) - z.b0); i < z.n; i++) {
    const c = Math.floor(((z.b0 + i) * z.per + mid - a) / col);
    if (c >= n) break; if (c < c0) continue;
    if (m) { if (c !== at) { mean(); at = c; } const j = i * 4; if (m[j + 3] > 0) { for (let s = 0; s < 3; s++) sum[s] += m[j + s]; k += m[j + 3]; } }
    if (z.g[i]) mark(w.gaps, c, kindOf(z.g[i]), isQuiet(z.g[i]));
    if (rg && z.r![i] > rg[c]) rg[c] = z.r![i];
    const o = i * 6, y = z.y;
    if (y[o] === y[o]) mm(w.amps, c, y[o], y[o + 1]);
    if (y[o + 2] === y[o + 2]) mm(w.volts, c, y[o + 2], y[o + 3]);
    if (y[o + 4] === y[o + 4]) mm(w.watts, c, y[o + 4], y[o + 5]);
  }
  if (m) mean();
  settle(w.gaps, c => w.volts.mn[c] !== w.volts.mn[c]);
}
