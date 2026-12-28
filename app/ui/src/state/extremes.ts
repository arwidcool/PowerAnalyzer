// The lowest and highest per column of the plot, for a copy or a file. The plot may draw means: their extremes are not
// those of the samples, so the history is used wherever it has every sample behind a column.
import { Avg } from '@/engine/types';
import { histStep, liveAvg, liveRate, SPS, windowCols } from './stream';
import { envelope } from './peakmath';
import type { Capture } from './capture';

type W = ReturnType<typeof windowCols>;
/** `drawn`: what the plot shows of t0 to t1. `real` false: the columns are finer than the history and hold means. */
export function extremes(cap: Capture | undefined, t0: number, t1: number, drawn: W): { w: W; real: boolean } {
  const n = drawn.amps.mn.length, per = (t1 - t0) * SPS / n;
  if (per >= (cap ? SPS / cap.rate : histStep(t0 * SPS)) - 1e-6) return { w: cap ? cap.cols(t0, t1, n) as W : windowCols(t0, t1, n), real: true };
  const e = envelope(t1 - t0, n, liveRate.peek(), liveAvg.peek(), Infinity);
  return { w: drawn, real: e.avg !== Avg.Mean || e.rate >= SPS };
}
