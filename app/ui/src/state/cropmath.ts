// Crop and downsample maths, pure (no app state: runs in the node tests).
//
// Crop of a raw recording: the PAS1 frames are cut at a sample, not at a frame, so the new recording holds exactly the
// raw samples of the span. Only its two ends are cut: a frame in between is copied whole, whichever channel it starts
// with. It starts on a whole point, so the two channels keep their places in it. Codes and flags are copied byte for byte. Time follows the engine's Pairer: sample k of a frame is point floor((agg + k) / 2), lost
// samples keep their slots, and so do the pauses of the unit's ADC (pa-dsp pair.rs, the same rule).
// Downsample of rows: block min and max stay min and max, means are weighted by each row's valid samples.
import { covered, type Rows } from './pyramid.ts';
import { captureKind, LOST, SKIPPED, withKind, worse } from './gapkind.ts';

const MAGIC = 0x3153_4150, HDR = 64, F_PREV_BAD = 0x20;
const dropped = (fl: number) => (fl >> 4 & 3) === 1;
/** Slots of the pause before sample k of a frame: pause_before() in pa-dsp pair.rs. */
function pauseBefore(first: number, fl: Uint8Array, k: number): number {
  if (!dropped(fl[k])) return 0;
  if (k > 0 ? dropped(fl[k - 1]) : fl.length >= 3 && !(dropped(fl[1]) && dropped(fl[2]))) return 0;
  return Math.floor(((first + k) >>> 0) / 76) % 41 * 8 % 41 > 32 ? 6 : 4;
}
/** Time of a slot, in 0.25 us: a point is 10. `sps` 1,000,000 is the order with two current readings a point. */
const slotOf = (sps: number) => sps === 1_000_000 ? 4 : 5;
/** In that order bits 7, 6 and 3 of the flag byte: whole microseconds the clock ran on before the sample. */
const ranOn = (fl: number) => fl >> 5 & 6 | fl >> 3 & 1;
/** Before sample k: after a 7 the rest is in the samples right behind it. */
const ranBefore = (fl: Uint8Array, k: number) => {
  if (k > 0 && ranOn(fl[k - 1]) === 7) return 0;
  let us = ranOn(fl[k]);
  for (let j = k; ranOn(fl[j]) === 7 && j + 1 < fl.length;) us += ranOn(fl[++j]);
  return us;
};
export const SPS = 400000;

export interface CropInfo {
  /** Raw samples kept (both channels). */
  samples: number;
  /** Point index (at 400 kSPS) of the first and last kept sample, in the source's time. */
  first: number; last: number;
  /** The source changes run inside the span: time is not continuous. */
  multiRun: boolean;
  frames: number;
}

/** Cuts PAS1 frames to the points T0..T1 (inclusive, indices at 400 kSPS in the engine's time, shift not included). */
export class FrameCutter {
  parts: Uint8Array[] = [];
  info: CropInfo = { samples: 0, first: -1, last: -1, multiRun: false, frames: 0 };
  done = false;
  private buf = new Uint8Array(0);
  private agg = 0; private run: number | null = null; private seq = -1; private started = false;
  private empty: Uint8Array[] = [];
  private T0: number; private T1: number;
  constructor(T0: number, T1: number) { this.T0 = T0; this.T1 = T1; }

  feed(chunk: Uint8Array) {
    if (this.done) return;
    let b = chunk;
    if (this.buf.length) { b = new Uint8Array(this.buf.length + chunk.length); b.set(this.buf); b.set(chunk, this.buf.length); }
    let p = 0;
    while (!this.done) {
      if (b.length - p < HDR) break;
      const v = new DataView(b.buffer, b.byteOffset + p);
      if (v.getUint32(0, true) !== MAGIC) { p = this.resync(b, p); continue; }
      const fb = v.getUint32(8, true), n = v.getUint16(24, true), co = v.getUint32(52, true), fo = v.getUint32(56, true), ln = v.getUint8(27) ? n >> 1 : 0;
      if (fb < HDR || fb > 65536 || (n > 0 && (co + 2 * n > fb || fo + n + ln > fb))) { p += 4; continue; }
      if (b.length - p < fb) break;
      this.frame(b.subarray(p, p + fb), v, n, co, fo);
      p += fb;
    }
    this.buf = b.slice(p);
  }
  private resync(b: Uint8Array, p: number): number {
    for (let i = p + 1; i + 4 <= b.length; i++) if (b[i] === 0x50 && b[i + 1] === 0x41 && b[i + 2] === 0x53 && b[i + 3] === 0x31) return i;
    return Math.max(p + 1, b.length - 3);
  }
  private was = { n: 0, us: 0, sps: 0 };
  /** gone_before_idle() in pa-proto lib.rs. */
  private goneBeforeIdle(gone: number, us: number): number {
    const { n, sps } = this.was; if (!n || !gone) return 0;
    const each = n * 1e6 / (sps || 800_000), idle = Math.round((((us - this.was.us) >>> 0) - gone * each) / (100_000 - each));
    return (gone - Math.min(gone, Math.max(0, idle))) * n;
  }
  private frame(f: Uint8Array, v: DataView, n: number, co: number, fo: number) {
    const run = v.getUint32(16, true), seq = v.getUint32(12, true), gone = this.seq < 0 || run !== this.run ? 0 : (seq - this.seq - 1) >>> 0;
    this.seq = seq;
    if (this.run !== run) { if (this.run !== null) { this.info.multiRun = true; } this.run = run; this.agg = 0; }
    // Frames that never came, without a word of the unit: as long as this one each (pa-proto lib.rs, the same rule).
    const us = v.getUint32(44, true), sps = v.getUint32(40, true);
    const lost = v.getUint32(28, true) || (gone < 1 << 20 ? (n ? gone * n : this.goneBeforeIdle(gone, us)) : 0);
    this.was = { n, us, sps };
    const S = slotOf(v.getUint32(40, true)), NEW = S === 4;
    this.agg += S * (NEW || n ? lost : lost - lost % 2);
    if (n === 0) {
      // Its lost samples are time, and a number that is missing counts as a lost frame: kept until the next frame with samples is in the crop too.
      if (this.started) { const o = f.slice(0, HDR), ov = new DataView(o.buffer); ov.setUint16(6, HDR, true); ov.setUint32(8, HDR, true); ov.setUint32(28, lost, true); this.empty.push(o); }
      return;
    }
    const start = this.agg, fl = f.subarray(fo, fo + n), num = v.getUint32(20, true);
    // Slot of each sample.
    const at = new Float64Array(n);
    let slot = start;
    for (let k = 0; k < n; k++) { slot += NEW ? 4 * ranBefore(fl, k) : 5 * pauseBefore(num, fl, k); at[k] = slot; slot += S; }
    this.agg = slot;
    const tFirst = Math.floor(start / 10), tLast = Math.floor((slot - 1) / 10);
    if (tLast < this.T0) return;
    if (tFirst > this.T1) { this.done = true; return; }
    let ks = 0;
    // Never from inside a dropped run: it would not be told from the pause before a new one.
    // The new order starts a point on a slot every 2 points: up to 4 points early, the logic byte of the pair with it.
    if (!this.started) while (ks < n && (NEW ? at[ks] < 10 * this.T0 - 40 || at[ks] % 20 !== 0 || ks % 2 !== 0 || ranOn(fl[ks]) > 0 : at[ks] < 10 * this.T0 || at[ks] % 10 !== 0 || dropped(fl[ks]))) ks++;
    let ke = n - 1;
    while (ke >= 0 && at[ke] >= 10 * (this.T1 + 1)) ke--;
    const ends = 10 * (this.T1 + 1) <= slot - S;
    if (ke < ks) { if (ends) this.done = true; return; }
    // Logic bytes, one per pair, stay with their samples.
    const lo = fo + n, logic = v.getUint8(27) ? f.subarray(lo + (ks >> 1), lo + (ks >> 1) + (((ke - ks) + 1) >> 1)) : null;
    const hb = v.getUint16(6, true) >= HDR ? Math.min(v.getUint16(6, true), 256) : HDR;
    const m = ke - ks + 1, fb = hb + 3 * m + (logic?.length ?? 0);
    const o = new Uint8Array(fb);
    o.set(f.subarray(0, hb));
    const ov = new DataView(o.buffer);
    ov.setUint32(8, fb, true);
    ov.setUint32(20, (v.getUint32(20, true) + ks) >>> 0, true);
    ov.setUint16(24, m, true);
    ov.setUint32(28, this.started && ks === 0 ? lost : 0, true);
    if (!this.started) ov.setUint16(26, ov.getUint16(26, true) & ~F_PREV_BAD, true);
    ov.setUint16(6, hb, true); ov.setUint32(52, hb, true); ov.setUint32(56, hb + 2 * m, true);
    o.set(f.subarray(co + 2 * ks, co + 2 * (ke + 1)), hb);
    o.set(f.subarray(fo + ks, fo + ke + 1), hb + 2 * m);
    if (logic) o.set(logic, hb + 3 * m);
    this.parts.push(...this.empty, o); this.empty = [];
    const i0 = Math.floor(at[ks] / 10), i1 = Math.floor(at[ke] / 10);
    if (!this.started) { this.started = true; this.info.first = i0; }
    this.info.last = i1; this.info.samples += m; this.info.frames++;
    if (ends) this.done = true;
  }
}

/** Crop a stream held in memory (header lines already taken off). */
export function cropBytes(stream: Uint8Array, T0: number, T1: number): { bytes: Uint8Array; info: CropInfo } {
  const c = new FrameCutter(T0, T1);
  c.feed(stream);
  const bytes = new Uint8Array(c.parts.reduce((s, p) => s + p.length, 0));
  let o = 0; for (const p of c.parts) { bytes.set(p, o); o += p.length; }
  return { bytes, info: c.info };
}

/** Length in bytes of the two text lines at the front of a .pacap (the magic line and the JSON header). */
export function headLen(b: Uint8Array): number {
  const k = b.indexOf(10, b.indexOf(10) + 1);
  return k < 0 ? -1 : k + 1;
}

/* ---------- downsample of rows ---------- */

export const emptyRows = (cap: number): Rows => ({
  n: 0, t: new Float64Array(cap), a: new Float64Array(cap), amin: new Float32Array(cap), amax: new Float32Array(cap),
  v: new Float64Array(cap), vmin: new Float32Array(cap), vmax: new Float32Array(cap), p: new Float64Array(cap), pmin: new Float64Array(cap),
  pmax: new Float64Array(cap), cnt: new Float64Array(cap), gapN: new Float64Array(cap), lostN: new Uint32Array(cap), skipN: new Uint32Array(cap), unmeasN: new Uint32Array(cap), fillA: new Float64Array(cap), fillP: new Float64Array(cap), gaps: new Uint8Array(cap), range: new Int8Array(cap),
});

/** Rows i0..i1 (exclusive) into steps of 1/rate seconds. Min and max of a step are the min and max of its rows, means
 *  are weighted by valid samples, gap samples add up, the range is the highest. A step with no valid sample keeps
 *  its first row's values and its gap flag. Rows of a step are never mixed with another step's. `base`: where the steps start. */
export function downRows(s: Rows, i0: number, i1: number, rate: number, base = s.t[i0]): Rows {
  const out = emptyRows(Math.max(1, Math.min(i1 - i0, Math.ceil((s.t[i1 - 1] - s.t[i0]) * rate) + 2)));
  if (i1 <= i0) return out;
  let cur = -1, k = -1, wa = 0, wv = 0, wp = 0, vlo = Infinity, vhi = -Infinity, vo = 0, vn = 0, kind = 0;
  const fin = () => {
    if (k < 0) return;
    if (!(out.cnt[k] > 0) && !out.gaps[k]) out.gaps[k] = 2;
    if (out.gaps[k] === 1) out.gapN[k] = withKind(out.gapN[k], kind);
    if (vlo <= vhi) { out.vmin[k] = vlo; out.vmax[k] = vhi; }
    if (!(out.cnt[k] > 0) && vn > 0) out.v[k] = vo / vn;
    if (out.cnt[k] > 0) { out.a[k] = wa / out.cnt[k]; out.v[k] = wv / out.cnt[k]; out.p[k] = wp / out.cnt[k]; }
  };
  for (let i = i0; i < i1; i++) {
    const b = Math.floor((s.t[i] - base) * rate + 1e-6);
    if (b !== cur) {
      fin(); cur = b; k = out.n++; wa = wv = wp = vo = vn = kind = 0; vlo = Infinity; vhi = -Infinity;
      out.t[k] = s.t[i]; out.a[k] = s.a[i]; out.amin[k] = s.amin[i]; out.amax[k] = s.amax[i]; out.v[k] = s.v[i]; out.vmin[k] = s.vmin[i]; out.vmax[k] = s.vmax[i];
      out.p[k] = s.p[i]; out.pmin[k] = s.pmin[i]; out.pmax[k] = s.pmax[i]; out.cnt[k] = 0; out.gapN[k] = 0; out.gaps[k] = 0; out.range[k] = s.range[i];
    }
    out.lostN[k] += s.lostN[i]; out.skipN[k] += s.skipN[i]; out.unmeasN[k] += s.unmeasN[i]; out.fillA[k] += s.fillA[i]; out.fillP[k] += s.fillP[i];
    out.gapN[k] += Math.trunc(s.gapN[i]); if (s.gaps[i] === 1) { out.gaps[k] = 1; kind = worse(kind, captureKind(s, i)); }
    else if (s.gaps[i] === 3) { // only the current has no value
      if (!out.gaps[k]) out.gaps[k] = 3;
      if (!(s.cnt[i] > 0)) { vo += s.v[i] * s.gapN[i]; vn += s.gapN[i]; }
    }
    if (s.cnt[i] > 0 || s.gaps[i] === 3) { vlo = Math.min(vlo, s.vmin[i]); vhi = Math.max(vhi, s.vmax[i]); }
    if (s.range[i] > out.range[k]) out.range[k] = s.range[i];
    const c = s.cnt[i];
    if (c > 0) {
      if (out.cnt[k] === 0) { out.amin[k] = s.amin[i]; out.amax[k] = s.amax[i]; out.vmin[k] = s.vmin[i]; out.vmax[k] = s.vmax[i]; out.pmin[k] = s.pmin[i]; out.pmax[k] = s.pmax[i]; }
      else {
        out.amin[k] = Math.min(out.amin[k], s.amin[i]); out.amax[k] = Math.max(out.amax[k], s.amax[i]);
        out.vmin[k] = Math.min(out.vmin[k], s.vmin[i]); out.vmax[k] = Math.max(out.vmax[k], s.vmax[i]);
        out.pmin[k] = Math.min(out.pmin[k], s.pmin[i]); out.pmax[k] = Math.max(out.pmax[k], s.pmax[i]);
      }
      wa += s.a[i] * c; wv += s.v[i] * c; wp += s.p[i] * c; out.cnt[k] += c;
    }
  }
  fin();
  return out;
}

export const ROW_KEYS = ['t', 'a', 'amin', 'amax', 'v', 'vmin', 'vmax', 'p', 'pmin', 'pmax', 'cnt', 'gapN', 'lostN', 'skipN', 'unmeasN', 'fillA', 'fillP', 'gaps', 'range'] as const;
/** A copy of rows i0..i1 (exclusive). */
export function sliceRows(s: Rows, i0: number, i1: number): Rows {
  const out = emptyRows(Math.max(1, i1 - i0));
  out.n = Math.max(0, i1 - i0);
  for (const key of ROW_KEYS) (out[key] as any).set((s[key] as any).subarray(i0, i1));
  return out;
}

/** Bytes per row as kept in memory and in a project file. */
export const ROW_BYTES = 8 * 10 + 4 * 7 + 2;

/** Rows kept without what their short pauses count for charge and energy: the mean of the row's own samples, else of the
 *  rows beside it. */
export function meanFill(r: Rows) {
  for (let i = 0; i < r.n; i++) {
    const k = covered(r, i) - r.cnt[i]; if (!(k > 0)) continue;
    const has = (r.cnt[i] > 0 ? [i] : [i - 1, i + 1]).filter(j => j >= 0 && j < r.n && r.cnt[j] > 0);
    for (const j of has) { r.fillA[i] += r.a[j] * k / has.length; r.fillP[i] += r.p[j] * k / has.length; }
  }
}

/** The counts by kind of rows kept before 12-23, from their gap count. Those rows did not count the short pauses. */
export function countKinds(r: Rows) {
  for (let i = 0; i < r.n; i++) {
    const k = captureKind(r, i), n = Math.trunc(r.gapN[i]);
    (k === LOST ? r.lostN : k === SKIPPED ? r.skipN : r.unmeasN)[i] = n;
  }
}
