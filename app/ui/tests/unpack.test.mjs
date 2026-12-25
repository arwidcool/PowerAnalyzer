// link/unpack.ts: packed frames (firmware src/net/Pack.h) come back exact to the bit.
import test from 'node:test';
import assert from 'node:assert/strict';
const { unpack } = await import('../src/link/unpack.ts');
let seed = 5; const rnd = n => (seed = (Math.imul(seed, 1103515245) + 12345) >>> 0, (seed >>> 8) % n);
const N = 2048, HB = 88;
function plain(codes, flags, lines) {
  const b = Buffer.alloc(HB + 3 * N + (lines ? N / 2 : 0));
  b.write('PAS1'); b.writeUInt16LE(HB, 6); b.writeUInt32LE(b.length, 8); b.writeUInt32LE(rnd(1e9), 12); b.writeUInt16LE(N, 24); b[27] = lines ? 15 : 0; b[70] = 9;
  b.writeUInt32LE(HB, 52); b.writeUInt32LE(HB + 2 * N, 56);
  for (let k = 0; k < N; k++) { b.writeUInt16LE(codes(k) & 65535, HB + 2 * k); b[HB + 2 * N + k] = flags(k); }
  for (let k = 0; lines && k < N / 2; k++) b[HB + 3 * N + k] = lines(k);
  return b;
}
function pack(b) {
  const out = [], was = new Uint16Array(8), fo = HB + 2 * N;
  for (let k = 0; k < N; k += 16) {
    const head = out.push(0) - 1;
    for (let e = 0; e < 2; e++) {
      const z = [];
      for (let j = 0; j < 8; j++) { const i = k + 8 * e + j, c = b.readUInt16LE(HB + 2 * i), q = b[fo + i] & 7, d = ((c - was[q]) << 16) >> 16; was[q] = c; z.push(d < 0 ? -2 * d - 1 : 2 * d); }
      const w = 32 - Math.clz32(Math.max(...z)), W = w >= 15 ? 16 : w;
      out[head] |= Math.min(w, 15) << (4 * e);
      let v = 0n; z.forEach((x, j) => { v |= BigInt(x) << BigInt(j * W); });
      for (let j = 0; j < W; j++) out.push(Number((v >> BigInt(8 * j)) & 255n));
    }
  }
  const at = out.length, words = (from, n, lag) => {
    for (let k = 0; k < n; k += 32) {
      let m = 0; const w = [];
      for (let j = 0; j < 32; j++) { const x = b.readUInt32LE(from + 4 * (k + j)), p = k + j >= lag ? b.readUInt32LE(from + 4 * (k + j - lag)) : 0; if (x !== p) { m |= 1 << j; w.push(x); } }
      for (const x of [m >>> 0, ...w]) out.push(x & 255, (x >>> 8) & 255, (x >>> 16) & 255, x >>> 24);
    }
  };
  words(fo, N / 4, 25); if (b[27]) words(fo + N, N / 8, 1);
  const p = Buffer.concat([b.subarray(0, HB), Buffer.from(out)]);
  p.write('PAZ1'); p.writeUInt32LE(p.length, 8); p.writeUInt32LE(HB + at, 56);
  return p;
}
const buf = b => new Uint8Array(b).buffer, same = (a, b) => assert.ok(Buffer.compare(Buffer.from(a), b) === 0);
const mark = k => (k % 50 < 25 ? (k % 4 === 1 ? 3 : 2) : k % 5 === 1 ? 3 : 2);
const kinds = [
  plain(k => 30000 + rnd(180), mark), plain(() => rnd(65536), () => rnd(256)), plain(k => (k & 1 ? 65535 : 0), k => k & 7),
  plain(() => 0, () => 0), plain(k => 30000 + rnd(60), mark, () => rnd(16)), plain(k => k * 7, mark, k => k >> 6)];
test('one packed frame of every kind', () => { for (const f of kinds) same(unpack(buf(pack(f))), f); });
test('packed and plain frames together in a message', () => {
  const idle = Buffer.alloc(HB); idle.write('PAS1'); idle.writeUInt16LE(HB, 6); idle.writeUInt32LE(HB, 8);
  same(unpack(buf(Buffer.concat([pack(kinds[0]), idle, pack(kinds[4]), kinds[1]]))), Buffer.concat([kinds[0], idle, kinds[4], kinds[1]]));
});
test('a message without a packed frame stays as it is', () => { const m = buf(kinds[0]); assert.equal(unpack(m), m); });
