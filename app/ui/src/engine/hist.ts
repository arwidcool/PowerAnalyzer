// Counting raw samples into a histogram. Owner rule: raw samples first. Every bin counts raw samples, never block
// means. Runs in the live core for the stream and in the window for a recording; it lets other work in every 8 ms.
import { loadEngine } from './wasm';
import { Avg, ROW } from './types';
import { alone } from './alone';

const SPS = 400_000;
/** Fine bins: 100 per decade from 1 pA to 100 A; the plot merges them to fit its width. */
export const PER_DEC = 100, LO_DEC = -12, HI_DEC = 2, NB = (HI_DEC - LO_DEC) * PER_DEC;

export interface Hist {
  /** Samples per fine bin and range (LOW, MID, HIGH, none). */
  n: Float64Array[]; total: number; zeroOrBelow: number;
  /** Time span the samples cover, seconds. */
  t0: number; t1: number;
  /** Why the histogram covers less than asked, or is empty. */
  note: string | null;
}

export const empty = (note: string | null, t0 = 0, t1 = 0): Hist => ({ n: [0, 1, 2, 3].map(() => new Float64Array(NB)), total: 0, zeroOrBelow: 0, t0, t1, note });

export function add(h: Hist, a: number, r: number) {
  h.total++;
  if (!(a > 0)) { h.zeroOrBelow++; return; }
  const b = Math.floor((Math.log10(a) - LO_DEC) * PER_DEC);
  h.n[r >= 0 && r <= 2 ? r : 3][Math.max(0, Math.min(NB - 1, b))]++;
}

/** Hands the thread back once. A message, not a timer: timers wait at least 4 ms, and 1 s in a hidden window. */
const nextTask = () => new Promise<void>(r => { const c = new MessageChannel(); c.port1.onmessage = () => { c.port1.close(); r(); }; c.port2.postMessage(0); });
/** Let other work in when 8 ms have passed, or `now`. */
export function breather() {
  let since = performance.now();
  return async (now = false) => { if (now || performance.now() - since > 8) { await nextTask(); since = performance.now(); } };
}

/** Raw bytes through a fresh engine at the full rate with no averaging: one row per raw sample. `align` maps the
 *  engine's sample times onto the caller's (live: the stream's, from the first frame number). */
export async function fromRaw(parts: (Uint8Array | Blob)[], t0: number, t1: number, align: ((seq: number) => number) | null, skipHeader: boolean): Promise<Hist> {
  const eng = await loadEngine(), rest = breather();
  const p = alone(new eng.Processor(SPS, Avg.Off, 10, Avg.Off));
  const h = empty(null, Infinity, -Infinity);
  const rows = new Float64Array(ROW * 4096);
  let shift = 0, aligned = !align, head = skipHeader ? 2 : 0;
  const take = () => {
    let k: number;
    while ((k = p.takeLive(rows)) > 0) {
      for (let j = 0; j < k; j++) {
        const o = j * ROW, t = rows[o] / SPS + shift;
        if (t < t0 || t > t1 || rows[o + 7] || !rows[o + 12]) continue; // a gap, or a short pause: no sample
        // One raw sample per row: min and max are the sample. A row that holds more is counted at both ends so no
        // sample value is lost, and it is reported (it should never happen at this rate).
        add(h, rows[o + 2], rows[o + 8]);
        if (rows[o + 3] !== rows[o + 2]) { add(h, rows[o + 3], rows[o + 8]); h.note = 'Some rows held more than one sample.'; }
        if (t < h.t0) h.t0 = t; if (t > h.t1) h.t1 = t;
      }
    }
  };
  const feed = async (b: Uint8Array) => {
    // a .pacap file starts with two text lines (PACAP1 and the header): the stream bytes follow them
    while (head > 0 && b.length) { const k = b.indexOf(10); if (k < 0) return; b = b.subarray(k + 1); head--; }
    for (let i = 0; i < b.length; i += 32768) {
      p.feed(b.subarray(i, i + 32768));
      if (!aligned && p.firstSeq() >= 0) {
        const t = align!(p.firstSeq());
        if (isFinite(t)) shift = t - p.firstTime();
        aligned = true;
      }
      take();
      await rest();
    }
  };
  try {
    for (const part of parts) {
      if (!(part instanceof Blob)) { await feed(part); continue; }
      const r = part.stream().getReader();
      for (;;) { const { done, value } = await r.read(); if (done) break; await feed(value); }
    }
    p.finish(); take();
  } finally { p.free?.(); }
  if (!isFinite(h.t0)) { h.t0 = t0; h.t1 = t1; }
  return h;
}
