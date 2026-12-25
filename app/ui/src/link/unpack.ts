// Packed frames of /ws/stream6 back to plain PAS1 frames, exact to the bit (firmware src/net/Pack.h has the layout).
// Everything behind the socket reads plain frames only: the live view, recordings, the zoom.
const PLAIN = 0x31534150, PACKED = 0x315a4150, HDR = 64, LAG = 25;

/** Whole frames in, whole plain frames out. A message without a packed frame comes back as it is. */
export function unpack(m: ArrayBuffer): ArrayBuffer {
  const v = new DataView(m), at: number[] = [];
  let size = 0, any = false;
  for (let p = 0; p < m.byteLength;) {
    const fb = p + HDR <= m.byteLength ? v.getUint32(p + 8, true) : 0, magic = fb ? v.getUint32(p, true) : 0;
    if (fb < HDR || p + fb > m.byteLength || (magic !== PLAIN && magic !== PACKED)) { if (!any) return m; break; }
    any ||= magic === PACKED;
    at.push(p); size += magic === PACKED ? plainBytes(v, p) : fb;
    p += fb;
  }
  if (!any) return m;
  const out = new ArrayBuffer(size), src = new Uint8Array(m), dst = new Uint8Array(out);
  let q = 0;
  for (const p of at) {
    if (v.getUint32(p, true) === PACKED) q += frame(v, src, p, out, dst, q);
    else { const fb = v.getUint32(p + 8, true); dst.set(src.subarray(p, p + fb), q); q += fb; }
  }
  return out;
}

const lines = (v: DataView, p: number) => (v.getUint8(p + 27) ? v.getUint16(p + 24, true) >> 1 : 0);
const plainBytes = (v: DataView, p: number) => v.getUint16(p + 6, true) + 3 * v.getUint16(p + 24, true) + lines(v, p);

function frame(v: DataView, src: Uint8Array, p: number, out: ArrayBuffer, dst: Uint8Array, q: number): number {
  const n = v.getUint16(p + 24, true), hb = v.getUint16(p + 6, true), ln = lines(v, p), size = plainBytes(v, p), h = new DataView(out, q);
  dst.set(src.subarray(p, p + hb), q);
  h.setUint32(0, PLAIN, true); h.setUint32(8, size, true); h.setUint32(52, hb, true); h.setUint32(56, hb + 2 * n, true);
  const co = q + hb, fo = co + 2 * n;
  words(v, p + v.getUint32(p + 56, true), h, fo - q, n >> 2, LAG, ln);
  const was = new Uint16Array(8);
  let r = p + v.getUint32(p + 52, true);
  for (let k = 0; k < n;) {
    let ws = src[r++];
    for (let e = 0; e < 2; e++, ws >>= 4) {
      const w = (ws & 15) === 15 ? 16 : ws & 15, mask = (1 << w) - 1;
      let acc = 0, bits = 0;
      for (let j = 0; j < 8; j++, k++) {
        while (bits < w) { acc |= src[r++] << bits; bits += 8; }
        const z = acc & mask, c = dst[fo + k] & 7;
        acc >>>= w; bits -= w;
        const x = (was[c] += (z >>> 1) ^ -(z & 1));
        dst[co + 2 * k] = x; dst[co + 2 * k + 1] = x >> 8;
      }
    }
  }
  return size;
}

/** The marks at `to` in `h`, `n` words of them, and `ln` bytes of the lines behind them. */
function words(v: DataView, r: number, h: DataView, to: number, n: number, lag: number, ln: number) {
  for (let k = 0; k < n; k += 32) {
    const m = v.getUint32(r, true); r += 4;
    for (let j = 0; j < 32; j++) {
      const i = k + j;
      let x = i >= lag ? h.getUint32(to + 4 * (i - lag), true) : 0;
      if ((m >>> j) & 1) { x = v.getUint32(r, true); r += 4; }
      h.setUint32(to + 4 * i, x, true);
    }
  }
  if (ln) words(v, r, h, to + 4 * n, ln >> 2, 1, 0);
}
