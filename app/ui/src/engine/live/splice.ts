// One stream out of several: when the unit starts its sampling again, the link breaks or the unit restarts, its frames
// begin at zero again. Here their numbers go on from the last one, and the time between is written into the header as
// lost samples. So whatever reads the stream keeps what it has and shows a gap of the real length.
//
// The length comes from the unit's clock. After a reconnect the PC's says whether that clock went on: a unit that
// restarted begins at zero, then the PC's own time counts. Pure, tests/splice.test.mjs.
const HDR = 64, MAGIC = 0x31534150;
/** Slots a second when the header says none. */
const SPS = 800_000;
/** The unit sends its correction in turns by the frame number, so a new count starts on a whole turn. */
const TURN = 64;
/** The two clocks agree when they differ by less, seconds. */
const SAME_S = 0.5;
const F_PREV_BAD = 0x20;
/** Most slots one header holds. */
const FAR = 0xfffffffe;

export class Splice {
  private carry: Uint8Array | null = null;
  private run = -1; private ran = -1; private add = 0; private seq = -1;
  private us = 0; private at = 0; private owed = 0; private open = false; private fresh = false;
  /** Joins made, and the slots of time between them: the unit restarted or was away. No sample of it was dropped on the way. */
  joins = 0; away = 0; awayS = 0;
  /** Readings a second, current and voltage together. */
  sps = SPS;
  /** Another connection: its first bytes start a frame. */
  link() { this.carry = null; if (this.run >= 0) this.fresh = this.open = true; }
  /** Takes the bytes as they come, gives back the whole frames in them. `now`: PC time, seconds. */
  feed(b: Uint8Array, now: number): Uint8Array {
    if (this.carry) { const j = new Uint8Array(this.carry.length + b.length); j.set(this.carry); j.set(b, this.carry.length); b = j; this.carry = null; }
    let p = 0;
    while (p < b.length) {
      const v = b.length - p < HDR ? null : new DataView(b.buffer, b.byteOffset + p, HDR), size = v?.getUint32(8, true) ?? 0;
      if (v && (v.getUint32(0, true) !== MAGIC || size < HDR || size > 65536)) { p++; continue; } // the decoder counts it
      if (!v || b.length - p < size) { this.carry = b.slice(p); return b.subarray(0, p); }
      const far = this.frame(v, now);
      if (far) { const j = new Uint8Array(b.length + far.length); j.set(b.subarray(0, p)); j.set(far, p); j.set(b.subarray(p), p + far.length); b = j; p += far.length; }
      p += size;
    }
    return b;
  }
  /** Changes the header. Gives back frames without samples to put before it when the gap is too long for one. */
  private frame(v: DataView, now: number): Uint8Array | null {
    const seq = v.getUint32(12, true), run = v.getUint32(16, true), n = v.getUint16(24, true), us = v.getUint32(44, true);
    this.sps = v.getUint32(40, true) || SPS;
    if (this.run < 0) this.run = this.ran = run;
    else {
      const d = ((us - this.us) >>> 0) / 1e6, pc = Math.max(0, now - this.at);
      this.owed += this.fresh && !(Math.abs(d - pc) < SAME_S) ? pc : d;
      if (run !== this.ran) this.open = true;
      if (this.fresh || run !== this.ran) this.add = Math.ceil((this.seq + 1 - seq) / TURN) * TURN;
      this.fresh = false; this.ran = run;
    }
    this.us = us; this.at = now;
    let far: Uint8Array | null = null;
    v.setUint32(16, this.run, true);
    if (n && this.open) {
      let slots = 2 * Math.max(1, Math.round((this.owed * this.sps - n) / 2));
      const more = Math.floor(slots / FAR);
      if (more) {
        far = new Uint8Array(more * HDR); slots = Math.max(2, slots - more * FAR);
        for (let k = 0; k < more; k++) {
          const f = new DataView(far.buffer, k * HDR, HDR);
          f.setUint32(0, MAGIC, true); f.setUint16(4, v.getUint16(4, true), true); f.setUint16(6, HDR, true); f.setUint32(8, HDR, true);
          f.setUint32(12, (this.seq + 1 + k) >>> 0, true); f.setUint32(16, this.run, true); f.setUint32(28, FAR, true); f.setUint32(40, v.getUint32(40, true), true);
        }
        this.add += Math.ceil(more / TURN) * TURN;
      }
      v.setUint32(28, slots, true); v.setUint16(26, v.getUint16(26, true) & ~F_PREV_BAD, true);
      this.open = false; this.joins++; this.away += slots + more * FAR; this.awayS += this.owed;
    }
    if (n) this.owed = 0;
    this.seq = (seq + this.add) >>> 0; v.setUint32(12, this.seq, true);
    return far;
  }
}
