// Frames as the unit sends them: voltage and LOW or MID current in turn, pauses and blanks now and then, none with `whole`.
export function encode(k, n = 2048, more = {}) {
  const total = 64 + 3 * n, b = new Uint8Array(total), v = new DataView(b.buffer);
  v.setUint32(0, 0x31534150, true); v.setUint16(4, 1, true); v.setUint16(6, 64, true); v.setUint32(8, total, true);
  v.setUint32(12, k, true); v.setUint32(16, more.run ?? 1, true); v.setUint32(20, (k * n) % 2 ** 32, true); v.setUint16(24, n, true); v.setUint32(40, 800000, true);
  v.setUint32(44, (more.us ?? (k + 1) * n / 0.8) % 2 ** 32, true); v.setUint32(52, 64, true); v.setUint32(56, 64 + 2 * n, true);
  for (let j = 0; j < n; j++) {
    const i = (k % 977) * n + j, h = i >> 1, lost = !more.whole && h % 9001 < 200 ? 0x10 : 0, mid = (h % 50000) > 40000 ? 1 : 0;
    v.setUint16(64 + 2 * j, j & 1 ? 15000 + (h * 7919) % 20000 : 20000 + (h * 104729) % 30000, true);
    b[64 + 2 * n + j] = (j & 1 ? 3 : mid) | lost;
  }
  return b;
}
