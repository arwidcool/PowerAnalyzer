// A long recording at a lower rate: not the raw samples but the mean, min and max of every block of them. It has a first
// line of its own, so nothing that expects raw samples opens it as such. Behind the two text lines, 88 bytes per block,
// little endian:
//    0 f64  number of the block's first sample, at 400 kSPS
//    8 f64  mean current, 16 f64 mean voltage, 24 f64 mean power, over the samples with a value
//   32 f32  current min, 36 max, 40 voltage min, 44 max, 48 power min, 52 max
//   56 u16  samples with a value, 58 u16 samples in gaps
//   60 u16  samples lost, 62 u16 skipped, 64 u16 not measured: each sample without a value once
//   66 i8   highest current range. Without a value and a gap: -1 not measured, -2 skipped
//   67 u8   what the gap is: 1 only the current has no value, 2 not measured, 3 skipped, 0 anything lost
//   68 f64  what the short pauses of the unit count for charge, 76 f64 for energy: A and W times samples (engine/types.ts)
//   84 u16  the gaps and 86 u16 the lost samples of a long hole: times 65,536 on top of 58 and 60. 0 before 2027. All bits set: a
//           hole of 3 h and longer, its length is the time since the block before
// Mean times samples is the exact sum. Samples without a value in no gap are the short pauses, time that counts, so charge and energy are those of the raw samples. Read by crates/pa-test too.
// Pure, tests/rowfile.test.mjs.
import { ROW } from '../engine/row.ts';
import { KSum } from './pyramid.ts';
import { captureKind, LOST, NO_CURRENT, NOT_MEASURED, rowKind, SKIPPED, withKind, worse } from './gapkind.ts';

export const ROWS_MAGIC = 'PACAV1\n';
export const ROW_FILE = 88;
/** What the header says about the blocks. Known once the recording has stopped: the engine's counters, and over every
 *  raw sample the spread of the current and the RMS of voltage and power. */
export interface RowsHead { what: string; every: number; rate: number; counters?: number[]; rms?: [number, number, number]; corrected?: boolean }
const SPS = 400_000, FULL = 2 ** 32 - 1;
/** Byte 67 of a block. */
const KINDS = [LOST, NO_CURRENT, NOT_MEASURED, SKIPPED];
/** Rates of a recording, per second. 0: every sample. */
export const REC_RATES = [0, 10_000, 1000, 100];
/** The rate as the record controls show it, and what a day of it takes on the disk. */
export const rateName = (r: number) => (!r ? '400 kSPS' : `${r >= 1000 ? `${r / 1000} k` : r} means`);
export const rateHint = (r: number) => (!r ? 'Every sample. 210 GB a day.' : `Mean, min and max, ${r} a second. ${+(r * ROW_FILE * 86400 / 1e9).toPrecision(2)} GB a day.`);
export const rowsHead = (rate: number): RowsHead => ({ what: `Mean, min and max of every ${SPS / rate} samples. No raw samples.`, every: SPS / rate, rate });

/** `k` engine rows as the file holds them. */
export function encodeRows(r: Float64Array, k: number): Uint8Array<ArrayBuffer> {
  const b = new Uint8Array(k * ROW_FILE), v = new DataView(b.buffer);
  for (let i = 0; i < k; i++) {
    const o = i * ROW, p = i * ROW_FILE;
    v.setFloat64(p, r[o], true); v.setFloat64(p + 8, r[o + 1], true); v.setFloat64(p + 16, r[o + 4], true); v.setFloat64(p + 24, r[o + 9], true);
    [2, 3, 5, 6, 10, 11].forEach((c, j) => v.setFloat32(p + 32 + 4 * j, r[o + c], true));
    const gaps = Math.min(Math.trunc(Math.abs(r[o + 7])), FULL), lost = Math.min(r[o + 13], FULL);
    [r[o + 12], gaps, lost, r[o + 14], r[o + 15]].forEach((x, j) => v.setUint16(p + 56 + 2 * j, x, true));
    v.setFloat64(p + 68, r[o + 16], true); v.setFloat64(p + 76, r[o + 17], true);
    v.setUint16(p + 84, gaps / 65536, true); v.setUint16(p + 86, lost / 65536, true);
    v.setInt8(p + 66, r[o + 8]); v.setUint8(p + 67, r[o + 7] ? KINDS.indexOf(rowKind(r[o + 7], r[o + 12], r[o + 8])) : 0);
  }
  return b;
}

/** A file of blocks after a crash: the end of its last whole block. Null for a file of raw samples. */
export function rowsEnd(head: Uint8Array, headLen: number, size: number): { end: number; every: number } | null {
  const t = new TextDecoder().decode(head.subarray(0, headLen));
  if (!t.startsWith(ROWS_MAGIC)) return null;
  let every = 0; try { every = JSON.parse(t.slice(ROWS_MAGIC.length)).rows.every; } catch { /* no length then */ }
  return { end: headLen + Math.max(0, Math.floor((size - headLen) / ROW_FILE)) * ROW_FILE, every };
}
/** Length in seconds, from its first and last block. */
export function rowsSeconds(first: Uint8Array, last: Uint8Array, every: number): number {
  const t = (b: Uint8Array) => new DataView(b.buffer, b.byteOffset).getFloat64(0, true);
  return (t(last) - t(first) + every) / SPS;
}

/** Bytes of a file in, engine rows out, `join` blocks to a row (1: as recorded). A last block cut by a crash is left out. */
export class RowReader {
  /** Blocks read. */
  n = 0;
  private left: Uint8Array = new Uint8Array(0);
  private buf = new Float64Array(ROW * 1024); private k = 0;
  private key = -1; private t0 = NaN;
  private a = new KSum(); private v = new KSum(); private p = new KSum(); private vo = new KSum(); private fa = new KSum(); private fp = new KSum(); private lostV = 0;
  /** Of the row: samples in gaps, all of them without a current only, the kind of the others and of what is in no gap. */
  private g = 0; private only = true; private kind = 0; private quiet = 0;
  private sum = { a: new KSum(), v: new KSum(), p: new KSum(), fa: new KSum(), fp: new KSum(), n: 0, gaps: 0, lost: 0, skip: 0, unmeas: 0, lo: [Infinity, Infinity, Infinity], hi: [-Infinity, -Infinity, -Infinity] };
  private every: number; private join: number; private out: (rows: Float64Array, k: number) => void;
  constructor(every: number, join: number, out: (rows: Float64Array, k: number) => void) { this.every = every; this.join = join; this.out = out; }

  feed(c: Uint8Array) {
    let b = c;
    if (this.left.length) { b = new Uint8Array(this.left.length + c.length); b.set(this.left); b.set(c, this.left.length); }
    const m = Math.floor(b.length / ROW_FILE), v = new DataView(b.buffer, b.byteOffset, b.length);
    for (let i = 0; i < m; i++) this.block(v, i * ROW_FILE);
    this.left = b.slice(m * ROW_FILE);
    this.give();
  }
  end() { this.close(); this.give(); }

  /** Time of the block before. */ private was = 0;
  private block(d: DataView, p: number) {
    const t = d.getFloat64(p, true), n = d.getUint16(p + 56, true), full = d.getUint16(p + 60, true) + d.getUint16(p + 86, true) * 65536 === FULL;
    const more = full ? Math.max(0, t - this.was - this.every - FULL) : 0, g = d.getUint16(p + 58, true) + d.getUint16(p + 84, true) * 65536 + more, kind = KINDS[d.getUint8(p + 67)] ?? LOST, only = g > 0 && kind === NO_CURRENT, rg = d.getInt8(p + 66);
    if (this.n++ === 0) this.t0 = t;
    this.was = t;
    const key = Math.floor((t - this.t0) / (this.every * this.join) + 1e-9), r = this.buf;
    if (key !== this.key) {
      this.close();
      if (this.k === r.length / ROW) this.give();
      this.key = key;
      const o = this.k * ROW;
      r.fill(0, o, o + ROW); r[o] = t;
      for (const c of [2, 5, 10]) { r[o + c] = Infinity; r[o + c + 1] = -Infinity; }
    }
    const o = this.k * ROW, w = [d.getFloat64(p + 8, true), d.getFloat64(p + 16, true), d.getFloat64(p + 24, true)], s = this.sum;
    if (g) { this.g += g; if (!only) { this.only = false; this.kind = worse(this.kind, kind); } }
    else if (!n) this.quiet = worse(this.quiet, rg === -2 ? SKIPPED : NOT_MEASURED);
    s.gaps += g;
    ([[13, 60, 'lost'], [14, 62, 'skip'], [15, 64, 'unmeas']] as const).forEach(([c, at, k]) => { const x = d.getUint16(p + at, true) + (k === 'lost' ? d.getUint16(p + 86, true) * 65536 + more : 0); r[o + c] += x; s[k] += x; });
    const fa = d.getFloat64(p + 68, true), fp = d.getFloat64(p + 76, true);
    this.fa.add(fa); this.fp.add(fp); s.fa.add(fa); s.fp.add(fp);
    if (n > 0 || only) {
      r[o + 5] = Math.min(r[o + 5], d.getFloat32(p + 40, true)); r[o + 6] = Math.max(r[o + 6], d.getFloat32(p + 44, true));
      r[o + 8] = Math.max(r[o + 8], rg);
    }
    if (only && !n) { this.vo.add(w[1] * g); this.lostV += g; }
    if (!(n > 0)) return;
    this.a.add(w[0] * n); this.v.add(w[1] * n); this.p.add(w[2] * n); r[o + 12] += n;
    s.a.add(w[0] * n); s.v.add(w[1] * n); s.p.add(w[2] * n); s.n += n;
    r[o + 2] = Math.min(r[o + 2], d.getFloat32(p + 32, true)); r[o + 3] = Math.max(r[o + 3], d.getFloat32(p + 36, true));
    r[o + 10] = Math.min(r[o + 10], d.getFloat32(p + 48, true)); r[o + 11] = Math.max(r[o + 11], d.getFloat32(p + 52, true));
    [32, 40, 48].forEach((c, i) => { s.lo[i] = Math.min(s.lo[i], d.getFloat32(p + c, true)); s.hi[i] = Math.max(s.hi[i], d.getFloat32(p + c + 4, true)); });
  }
  private close() {
    if (this.key < 0) return;
    const o = this.k * ROW, r = this.buf, n = r[o + 12];
    if (n > 0) { r[o + 1] = this.a.get() / n; r[o + 4] = this.v.get() / n; r[o + 9] = this.p.get() / n; }
    else if (this.lostV) r[o + 4] = this.vo.get() / this.lostV;
    if (this.g) r[o + 7] = this.only ? -this.g : withKind(this.g, this.kind);
    else if (!n) r[o + 8] = this.quiet === SKIPPED ? -2 : -1;
    r[o + 16] = this.fa.get(); r[o + 17] = this.fp.get(); this.fa = new KSum(); this.fp = new KSum();
    this.g = 0; this.only = true; this.kind = 0; this.quiet = 0;
    for (const c of [2, 5, 10]) if (r[o + c] > r[o + c + 1]) r[o + c] = r[o + c + 1] = 0;
    this.a = new KSum(); this.v = new KSum(); this.p = new KSum(); this.vo = new KSum(); this.lostV = 0;
    this.k++; this.key = -1;
  }
  private give() { if (this.k) { const k = this.k; this.k = 0; if (this.key >= 0) { this.out(this.buf, k); this.buf.copyWithin(0, k * ROW, (k + 1) * ROW); } else this.out(this.buf, k); } }

  /** The engine's totals over every block (engine/types.ts). The blocks hold no RMS, only the header does. */
  totals(h: RowsHead): Float64Array {
    const s = this.sum, t = new Float64Array(16), n = s.n || NaN, m = (k: KSum) => k.get() / n;
    t.set([m(s.a), s.lo[0], s.hi[0], NaN, m(s.v), (s.a.get() + s.fa.get()) / SPS, (s.p.get() + s.fp.get()) / SPS, s.gaps, m(s.p), s.n, s.lo[2], s.hi[2], s.lo[1], s.hi[1]]);
    if (h.rms) [t[3], t[14], t[15]] = h.rms;
    return t;
  }
  /** The engine's counters. What a recording that was cut off does not tell is not a number. */
  counters(h: RowsHead): Float64Array {
    const c = new Float64Array(10).fill(NaN);
    if (h.counters) c.set(h.counters.slice(0, 10));
    c[7] = 2 * this.sum.n;
    return c;
  }
}
