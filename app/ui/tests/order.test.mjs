// Header sps 1,000,000: ten slots of 1 us, channel in the flag byte, pause before a sample in bits 7, 6 and 3.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { cropBytes } from '../src/state/cropmath.ts';
import { Splice } from '../src/engine/live/splice.ts';

// The voltage twice in ten slots, or with gaps of five times 4 and five times 6 us.
const TENS = i => i % 10 === 1 || i % 10 === 5, FIVES = i => [1, 5, 9, 13, 17, 21, 27, 33, 39, 45].includes(i % 50);
function frame(seq, n, { volt = TENS, pause = () => 0, lost = 0, run = 1, us = 0, sps = 1_000_000 } = {}) {
  const b = new Uint8Array(64 + 3 * n), v = new DataView(b.buffer);
  v.setUint32(0, 0x31534150, true); v.setUint16(4, 1, true); v.setUint16(6, 64, true); v.setUint32(8, b.length, true);
  v.setUint32(12, seq, true); v.setUint32(16, run, true); v.setUint32(20, seq * n, true); v.setUint16(24, n, true);
  v.setUint32(28, lost, true); v.setUint32(40, sps, true); v.setUint32(44, us, true); v.setUint32(52, 64, true); v.setUint32(56, 64 + 2 * n, true);
  for (let k = 0; k < n; k++) {
    const i = seq * n + k, l = pause(i);
    v.setUint16(64 + 2 * k, i & 0xffff, true);
    b[64 + 2 * n + k] = (volt(i) ? 3 : 0) | (l & 6) << 5 | (l & 1) << 3;
  }
  return b;
}
const join = a => { const o = new Uint8Array(a.reduce((s, x) => s + x.length, 0)); let p = 0; for (const x of a) { o.set(x, p); p += x.length; } return o; };
const codes = b => { const o = []; let p = 0; while (p < b.length) { const v = new DataView(b.buffer, b.byteOffset + p), n = v.getUint16(24, true); for (let k = 0; k < n; k++) o.push(v.getUint16(64 + 2 * k, true)); p += v.getUint32(8, true); } return o; };

for (const volt of [TENS, FIVES]) test('a crop keeps the points asked for, at most 4 more before them', () => {
  const s = join([0, 1, 2, 3].map(q => frame(q, 2048, { volt })));
  for (const [a, b] of [[0, 100], [817, 1000], [818, 2500], [1001, 1001]]) {
    const { bytes, info } = cropBytes(s, a, b), c = codes(bytes);
    assert.ok(info.first <= a && info.first >= a - 4, `${a}: ${info.first}`);
    assert.equal(info.last, b);
    assert.equal(c[0], info.first * 2.5);
    assert.equal(c.at(-1), Math.ceil((b + 1) * 2.5) - 1);
    assert.ok(c.every((x, k) => x === c[0] + k), 'no sample missing');
  }
});

test('a pause before a sample moves the points after it', () => {
  const s = join([0, 1].map(q => frame(q, 2048, { pause: i => i === 1000 ? 5 : 0 })));
  const { bytes, info } = cropBytes(s, 700, 710);
  assert.ok(info.first >= 696 && info.first <= 700);
  assert.equal(codes(bytes)[0], info.first * 2.5 - 5);
});

test('a gap between two runs has the length of the unit clock in 1 us slots', () => {
  const s = new Splice();
  s.feed(frame(0, 2048, { us: 10_000 }), 1);
  const b = s.feed(frame(0, 2048, { run: 2, us: 1_012_048 }), 2.002);
  const lost = new DataView(b.buffer, b.byteOffset).getUint32(28, true);
  assert.ok(Math.abs(lost - 1_000_000) <= 2, String(lost));
});
