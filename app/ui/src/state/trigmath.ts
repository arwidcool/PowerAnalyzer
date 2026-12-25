// Trigger history: what is kept, and the traces laid over each other. Pure, tests/trighist.test.mjs.

export interface Trace { mn: Float32Array; mx: Float32Array }
export interface Hit {
  id: number;
  /** Clock time it came. */
  at: Date;
  /** Trigger, start and end, stream seconds. */
  t: number; t0: number; t1: number;
  /** Finest range of its currents, -1 not known. */
  fine?: number;
  /** What fired. */
  why: string;
  /** Taken by Auto with no trigger. */
  forced: boolean;
  /** Over every raw sample of the window. */
  mean: number; peak: number; charge: number; vlow: number; lost: number;
  /** Highest and lowest per column. */
  a: Trace; v: Trace;
  /** The capture: its file, and the stream time of its first frame. */
  file: Blob; start: number;
}
export const COLS = 1024;
export const KEEPS = [10, 50, 100, 200];
/** Raw bytes kept at most. */
export const MAX_BYTES = 512e6;

/** The list with the new hit last. Over the number or the memory: captures without a trigger go first, then the oldest. */
export function keepHits<T extends { forced: boolean; file: { size: number } }>(list: T[], keep: number, maxBytes = MAX_BYTES): T[] {
  const out = list.slice();
  let bytes = out.reduce((n, h) => n + h.file.size, 0);
  while (out.length > 1 && (out.length > keep || bytes > maxBytes)) {
    const k = out.findIndex((h, i) => h.forced && i < out.length - 1);
    bytes -= out.splice(Math.max(0, k), 1)[0].file.size;
  }
  return out;
}
export const toTrace = (c: { mn: Float64Array; mx: Float64Array }): Trace => ({ mn: Float32Array.from(c.mn), mx: Float32Array.from(c.mx) });

/** Common axes: seconds from the trigger, and the values, zero included. Null: nothing to draw. */
export function overlayAxes(list: { t: number; t0: number; t1: number; tr: Trace }[]): { x0: number; x1: number; y0: number; y1: number } | null {
  let x0 = Infinity, x1 = -Infinity, y0 = 0, y1 = -Infinity;
  for (const h of list) {
    x0 = Math.min(x0, h.t0 - h.t); x1 = Math.max(x1, h.t1 - h.t);
    for (let i = 0; i < h.tr.mx.length; i++) { if (h.tr.mx[i] > y1) y1 = h.tr.mx[i]; if (h.tr.mn[i] < y0) y0 = h.tr.mn[i]; }
  }
  if (!isFinite(y1)) return null;
  const pad = (y1 - y0) * 0.06 || 1e-9;
  return { x0, x1, y0: y0 < 0 ? y0 - pad : 0, y1: y1 + pad };
}
/** Lowest, mean and highest of each figure over the triggered captures. */
export function spread(list: { forced: boolean; mean: number; peak: number; charge: number; vlow: number }[]) {
  const l = list.filter(h => !h.forced), of = (k: 'mean' | 'peak' | 'charge' | 'vlow') => {
    const x = l.map(h => h[k]).filter(isFinite);
    return x.length ? { lo: Math.min(...x), mid: x.reduce((a, b) => a + b, 0) / x.length, hi: Math.max(...x) } : null;
  };
  return { n: l.length, mean: of('mean'), peak: of('peak'), charge: of('charge'), vlow: of('vlow') };
}
