// Known samples as the unit sends them. Law, by hand from crates/pa-dsp/src/convert.rs (no correction sent: the plain law):
//   volts = code * 2.5 / 65536 / 0.153976        amps = (code * 2.5e6 / 65536 - 50080) * 1e-6 / gain, gain 4000, 40, 0.4 V/A
export const VOLT = c => c * 2.5 / 65536 / 0.153976;
export const AMPS = (c, r) => (c * 2.5e6 / 65536 - 50080) * 1e-6 / [4000, 40, 0.4][r];
/** One frame. ch(k): 0..2 current range, 3 voltage. code(k), state(k): 0 good, 1 skipped, 2 not measured. */
export function frame({ seq, first, n, sps, ch, code, state = () => 0, lostGap = 0, lostTotal = 0, flags = 0x10 }) {
  const b = new Uint8Array(64 + 3 * n), v = new DataView(b.buffer);
  v.setUint32(0, 0x31534150, true); v.setUint16(4, 1, true); v.setUint16(6, 64, true); v.setUint32(8, b.length, true);
  v.setUint32(12, seq, true); v.setUint32(20, first >>> 0, true); v.setUint16(24, n, true); v.setUint16(26, flags, true);
  v.setUint32(28, lostGap, true); v.setUint32(32, lostTotal, true); v.setUint32(40, sps, true); v.setUint32(52, 64, true); v.setUint32(56, 64 + 2 * n, true);
  for (let k = 0; k < n; k++) { v.setUint16(64 + 2 * k, code(k), true); b[64 + 2 * n + k] = ch(k) | state(k) << 4; }
  return b;
}
