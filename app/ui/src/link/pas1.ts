// PAS1 frame encoder, the same layout as crates/pa-proto encode_frame and firmware src/board/Usb.h.
// Used by the demo link only: real frames come from the unit.
export const MAGIC = 0x31534150;
export const HDR = 64;
export const F_ON = 0x10;
/** The correction fields are valid (docs/CORRECTION-FIRMWARE-SPEC.md). */
export const F_CORR = 0x40;

export interface Hdr { seq: number; first?: number; run?: number; flags?: number; lostGap?: number; sps?: number; g24?: number; corrNa?: number; /** Lines the logic bytes hold, D0 is bit 0. The high byte of the header flags. */ logicMask?: number }


export function encodeFrame(h: Hdr, codes: Uint16Array, flags: Uint8Array, /** One byte per pair of samples, behind the flags. */ logic?: Uint8Array): Uint8Array {
  const n = codes.length, co = HDR, fo = co + 2 * n, lo = fo + n, fb = lo + (logic?.length ?? 0);
  const b = new Uint8Array(fb), d = new DataView(b.buffer);
  d.setUint32(0, MAGIC, true);
  d.setUint16(6, HDR, true);
  d.setUint32(8, fb, true);
  d.setUint32(12, h.seq >>> 0, true);
  d.setUint32(16, h.run ?? 1, true);
  d.setUint32(20, h.first ?? 0, true);
  d.setUint16(24, n, true);
  d.setUint16(26, (h.flags ?? 0) | (logic ? (h.logicMask ?? 0) << 8 : 0), true);
  d.setUint32(28, h.lostGap ?? 0, true);
  d.setUint32(40, h.sps ?? 800000, true);
  d.setUint32(48, (h.g24 ?? 0) << 8, true);
  d.setUint32(52, co, true);
  d.setUint32(56, fo, true);
  d.setInt32(60, h.corrNa ?? 0, true);
  for (let k = 0; k < n; k++) d.setUint16(co + 2 * k, codes[k], true);
  b.set(flags, fo);
  if (logic) b.set(logic, lo);
  return b;
}
