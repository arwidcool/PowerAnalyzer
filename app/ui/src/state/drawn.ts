// What the live plot draws at a zoom. Hard rule (owner 12-25: "even if i set 10sps if i keep zooming it goes to higer
// sample rate"): the picked rate is what is drawn, at every zoom, never a higher or a lower one. At 400 kSPS that is every
// raw sample (owner 12-23): each one, or the lowest and highest of them per column. Blocks of samples with three or more to
// a column draw the same line as the samples, for a fraction of the points.
const SPS = 400_000, ROWS = 10_000, OFF = 0, MINMAX = 2;
/** From this many samples per column on, the 0.1 ms extremes of the history give the same line as the samples. */
const FEW = 120;
/** Samples in a block. */
const BLOCKS = [1, 2, 4, 10, 20];
/** `keep`: the longest window these points are drawn in, seconds, 0 for any. */
export interface Drawn { rate: number; avg: number; raw: boolean; keep: number }
/** The plot is of the samples of the picked rate, not of the 400 kSPS behind them: the history's lowest and highest are not
 *  drawn then, only the points of that rate. Min/max keeps the raw extremes by its own meaning. */
export const ofRate = (rate: number, avg: number) => rate < SPS && avg !== MINMAX;
/** `span` seconds in `n` columns. */
export function drawn(span: number, n: number, rate: number, avg: number): Drawn {
  const col = span * SPS / n;
  if (rate < SPS) return { rate, avg, raw: false, keep: 0 };
  if (col >= FEW) return { rate: ROWS, avg: MINMAX, raw: true, keep: 0 };
  const k = Math.max(0, BLOCKS.filter(b => b * 3 <= col).length - 1), per = BLOCKS[k];
  return { rate: SPS / per, avg: per > 1 ? MINMAX : OFF, raw: true, keep: (k + 1 < BLOCKS.length ? BLOCKS[k + 1] * 3 : FEW) * n / SPS };
}
