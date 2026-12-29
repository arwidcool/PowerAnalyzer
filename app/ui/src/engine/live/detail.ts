// The samples of a span read again from the raw bytes, for the plot and the figures of a view that stands still. The
// live rows are 0.1 ms and older ones 1 ms: a zoom in needs the samples themselves. Reads in slices with a pause
// between, so the stream goes on being taken in.
import type { EngineModule } from '../types';
import type { SpanFig } from './protocol';
import type { Part } from './rawkeep';
import { alone } from '../alone.ts';
import { HOLE, mark, markHole, rowKind, settleQuiet } from '../../state/gapkind.ts';

const SPS = 400_000, SLICE_MS = 16, FEED = 32_768;
/** Row length and the Avg values of ../types: the tests run this file as it is, and node takes no enum. */
const ROW = 18, OFF = 0, MINMAX = 2;
/** Read before the span: the capacitor's part of the current needs the voltage before it. */
export const WARM = 0.03;
export interface Want { t0: number; t1: number; /** Samples per bin. */ per: number; rate: number; avg: number; /** Time 0 of the grid of the rate's blocks, samples: a recording's shift. */ grid?: number }
/** Lowest and highest drawn point per bin: current, voltage, power. NaN: none. `g`: why, as state/gapkind.ts
 *  marks it. `r`: highest current range, -1 none; not there where the source has none. */
export interface Bins { b0: number; n: number; per: number; y: Float64Array; g: Uint8Array; from: number; r?: Int8Array;
  /** Sums of current, voltage and power per bin and how many samples: the mean of a column. */ m?: Float64Array }

/** Lets waiting messages in. Not by a message of its own: those kept the others waiting for seconds. */
export const rest = () => new Promise<void>(r => setTimeout(r, 0));

/** Every row of the span, `t` in samples on the live clock. False when it was stopped or no frame could be placed. */
async function rows(eng: EngineModule, parts: Part[], rate: number, avg: number, grid: number, t1: number, seqTime: (s: number) => number, live: () => boolean,
    row: (t: number, b: Float64Array, o: number, was: number) => void): Promise<boolean> {
  const p = alone(new eng.Processor(rate, avg, SPS, OFF)), b = new Float64Array(ROW * 4096);
  let was = NaN, off = NaN, since = performance.now();
  // False: read no further. A long hole gives many rows from one chunk, so the pause comes inside it too.
  const take = async () => {
    for (let k; (k = p.takeLive(b)) > 0;) {
      if (off !== off) { off = Math.round((seqTime(p.firstSeq()) - p.firstTime()) * SPS); if (off !== off) return true; p.setGrid?.(off - grid); /* the rows before are all before the span */ }
      for (let j = 0; j < k; j++) { const t = b[j * ROW] + off; row(t, b, j * ROW, was); was = t; if (t > t1 * SPS) return false; }
      if (performance.now() - since > SLICE_MS) { await rest(); if (!live()) return false; since = performance.now(); }
    }
    return true;
  };
  try {
    for (const x of parts) {
      const c = typeof x === 'function' ? await x() : x;
      if (!c || !live()) return false;
      // A block from the disk is 4 MB: at once it is 640 000 rows, 100 MB, and the engine's memory never shrinks.
      let more = true;
      for (let i = 0; more && i < c.length; i += FEED) {
        p.feed(c.subarray(i, i + FEED));
        more = await take() && live();
        if (more && performance.now() - since > SLICE_MS) { await rest(); more = live(); since = performance.now(); }
      }
      if (!more) break;
    }
    return off === off && live();
  } finally { p.free?.(); }
}

/** What is missing in a row: 0 nothing, 1 samples lost, 2 no value but nothing lost, 3 only the voltage is known. */
export const missing = (b: Float64Array, o: number) => (b[o + 12] > 0 ? 0 : b[o + 7] < 0 || (b[o + 7] > 0 && (b[o + 5] || b[o + 6])) ? 3 : b[o + 7] ? 1 : 2);

export async function readBins(eng: EngineModule, parts: Part[], w: Want, from: number, seqTime: (s: number) => number, live: () => boolean): Promise<Bins | null> {
  const b0 = Math.floor(w.t0 * SPS / w.per), n = Math.floor(w.t1 * SPS / w.per) - b0 + 1, y = new Float64Array(n * 6).fill(NaN), g = new Uint8Array(n), r = new Int8Array(n).fill(-1), sum = new Float64Array(n * 4);
  const env = w.avg === MINMAX ? 1 : 0;
  const ok = await rows(eng, parts, w.rate, w.avg, w.grid ?? 0, w.t1, seqTime, live, (t, b, o, was) => {
    if (t - was >= HOLE) markHole(g, was - b0 * w.per, t - b0 * w.per, w.per);
    if (t > w.t1 * SPS) return;
    const i = Math.floor(t / w.per) - b0; if (i < 0 || i >= n) return;
    const kind = rowKind(b[o + 7], b[o + 12], b[o + 8]);
    if (kind) mark(g, i, kind, !b[o + 7]);
    const m = missing(b, o); if (m === 1 || m === 2) return;
    if (b[o + 8] > r[i]) r[i] = b[o + 8];
    const c = m === 3 ? 0 : b[o + 12]; if (c > 0) { const k = i * 4; sum[k] += b[o + 1] * c; sum[k + 1] += b[o + 4] * c; sum[k + 2] += b[o + 9] * c; sum[k + 3] += c; }
    for (let s = 0; s < 3; s++) {
      if (m === 3 && s !== 1) continue;
      const q = o + (s === 0 ? 1 : s === 1 ? 4 : 9), lo = b[q + env], hi = b[q + env * 2], k = i * 6 + s * 2;
      if (!(y[k] <= lo)) y[k] = lo; if (!(y[k + 1] >= hi)) y[k + 1] = hi;
    }
  });
  settleQuiet(g, i => y[i * 6 + 2] !== y[i * 6 + 2]);
  return ok ? { b0, n, per: w.per, y, g, from, r, m: sum } : null;
}

/** Mean, min and max over every sample from t0 to t1. */
export async function readSpan(eng: EngineModule, parts: Part[], t0: number, t1: number, seqTime: (s: number) => number, live: () => boolean): Promise<SpanFig | null> {
  let a = 0, v = 0, p = 0, n = 0, gaps = 0, lost = 0, skipped = 0, unmeasured = 0, fa = 0, fp = 0;
  const f: SpanFig = { a: [NaN, Infinity, -Infinity], v: [NaN, Infinity, -Infinity], p: [NaN, Infinity, -Infinity], dur: 0, n: 0, gaps: 0, lost: 0, skipped: 0, unmeasured: 0, q: 0, e: 0, fine: -1 };
  const mm = (q: number[], lo: number, hi: number) => { if (lo < q[1]) q[1] = lo; if (hi > q[2]) q[2] = hi; };
  const ok = await rows(eng, parts, SPS, OFF, 0, t1, seqTime, live, (t, b, o) => {
    if (t < t0 * SPS || t > t1 * SPS) return;
    gaps += Math.trunc(Math.abs(b[o + 7])); lost += b[o + 13]; skipped += b[o + 14]; unmeasured += b[o + 15]; fa += b[o + 16]; fp += b[o + 17];
    const k = b[o + 12];
    if (!(k > 0)) { if (missing(b, o) === 3) mm(f.v, b[o + 5], b[o + 6]); return; }
    a += b[o + 1] * k; v += b[o + 4] * k; p += b[o + 9] * k; n += k;
    if (b[o + 8] >= 0 && (f.fine < 0 || b[o + 8] < f.fine)) f.fine = b[o + 8];
    mm(f.a, b[o + 2], b[o + 3]); mm(f.v, b[o + 5], b[o + 6]); mm(f.p, b[o + 10], b[o + 11]);
  });
  if (!ok) return null;
  if (n) { f.a[0] = a / n; f.v[0] = v / n; f.p[0] = p / n; }
  f.q = (a + fa) / SPS; f.e = (p + fp) / SPS;
  f.n = n; f.gaps = gaps; f.lost = lost; f.skipped = skipped; f.unmeasured = unmeasured;
  f.dur = n ? (n + lost + skipped + unmeasured - gaps) / SPS : 0; // short pauses count as time
  return f;
}
