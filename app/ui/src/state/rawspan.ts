// Which raw samples a view of a recording needs, and how they become drawn points. Pure, tests/rawspan.test.mjs.
import type { Bins } from '../engine/live/detail';
import { captureKind, mark, settleQuiet, NOT_MEASURED } from './gapkind.ts';

const SPS = 400_000;
/** First bin, bins, samples in a bin. */
export interface Span { b0: number; n: number; per: number }

/** Null when blocks of `block` samples already draw the line the samples would: three or more to a column. */
export function rawSpan(t0: number, t1: number, cols: number, block: number): Span | null {
  const col = (t1 - t0) * SPS / cols;
  if (!(block > 1) || !(col > 0) || block * 3 <= col) return null;
  const per = Math.max(1, Math.floor(col / 3)), b0 = Math.max(0, Math.floor(t0 * SPS / per));
  return { b0, n: Math.floor(t1 * SPS / per) + 1 - b0, per };
}

interface Rows { t: ArrayLike<number>; n: number; rate: number; gaps: ArrayLike<number>; gapN: ArrayLike<number>; range: ArrayLike<number>; find(t: number): number }
/** The lowest and highest sample of each bin, current, voltage, power. An empty bin takes its reason from the row it lies in. */
export function rawBins(m: { mn: Float64Array; mx: Float64Array }[], s: Span, cap: Rows): Bins {
  const y = new Float64Array(s.n * 6), g = new Uint8Array(s.n);
  for (let i = 0; i < s.n; i++) for (let k = 0; k < 3; k++) { y[i * 6 + 2 * k] = m[k].mn[i]; y[i * 6 + 2 * k + 1] = m[k].mx[i]; }
  for (let i = 0; i < s.n; i++) {
    if (y[i * 6] === y[i * 6]) continue;
    const t = (s.b0 + i) * s.per / SPS, r = Math.min(cap.n - 1, Math.max(0, cap.find(t + 1e-9) - 1)), kind = cap.n ? captureKind(cap, r) : 0;
    // One sample the unit did not measure is no gap: the row around it has none either.
    mark(g, i, kind || NOT_MEASURED, !kind);
  }
  settleQuiet(g, i => y[i * 6 + 2] !== y[i * 6 + 2]);
  return { b0: s.b0, n: s.n, per: s.per, y, g, from: 0 };
}
