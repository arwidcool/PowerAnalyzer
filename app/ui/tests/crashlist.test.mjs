import { test } from 'node:test';
import assert from 'node:assert/strict';
import { fileEnd, offerList, lengthText, sizeText, TAIL } from '../src/state/crashlist.ts';
import { encodeFrame } from '../src/link/pas1.ts';

const N = 2000, FB = 64 + 3 * N;                       // 2.5 ms per frame at 800 000 samples a second
const frame = (seq, first) => { const f = encodeFrame({ seq }, new Uint16Array(N), new Uint8Array(N)); if (first !== undefined) new DataView(f.buffer).setUint32(20, first >>> 0, true); return f; };
const file = (n, cut = 0, first) => {
  const head = new TextEncoder().encode('PACAP1\n{"a":1}\n'), b = new Uint8Array(head.length + n * FB + cut);
  b.set(head);
  for (let k = 0; k < n; k++) b.set(frame(k, first?.(k)), head.length + k * FB);
  if (cut) b.set(frame(n, first?.(n)).subarray(0, cut), head.length + n * FB);
  return { b, hl: head.length };
};
const end = ({ b, hl }) => fileEnd(b.subarray(hl, hl + 64), hl, b.subarray(Math.max(0, b.length - TAIL)), b.length);

test('a whole file ends at its end', () => {
  const f = file(400);
  assert.deepEqual(end(f), { end: f.b.length, seconds: 1 });
});
test('a half-written file ends at its last whole frame', () => {
  for (const cut of [1, 30, 64, 100, 3000, FB - 1]) {
    const f = file(400, cut), r = end(f);
    assert.equal(r.end, f.hl + 400 * FB, `cut ${cut}`); assert.equal(r.seconds, 1);
  }
});
test('nothing or only a header recorded', () => {
  assert.deepEqual(end(file(0)), { end: 15, seconds: 0 });
  assert.deepEqual(end(file(0, 50)), { end: 15, seconds: 0 });
});
test('one frame, and lost frames counted by the sample numbers', () => {
  assert.equal(end(file(1)).seconds, 0.0025);
  // every second frame lost: 400 frames hold 1 s of samples, spread over 2 s less the last hole
  assert.ok(Math.abs(end(file(400, 0, k => 5e6 + 2 * k * N)).seconds - (2 - 0.0025)) < 1e-9);
});
test('sample numbers that start over at 2^32', () => {
  assert.equal(end(file(400, 0, k => 2 ** 32 - 10 * N + k * N)).seconds, 1);
});
test('the magic by chance inside sample data does not end the search', () => {
  const f = file(60); f.b.set([0x50, 0x41, 0x53, 0x31, 0, 0, 0, 0, 0xff, 0xff], f.hl + 59 * FB + 500);
  assert.equal(end(f).end, f.b.length);
});

const L = (file, at, seconds = 6, bytes = 14.6e6) => ({ file, at, seconds, bytes, end: bytes });
test('crash list: unfinished first, in use left out, closed ones unticked', () => {
  const now = 1e12, r = offerList([L('a.pacap', now - 5000), L('b.pacap', now - 9000), L('c.pacap', now), L('d.pacap', now - 100)],
    { 'a.pacap': { saved: true }, 'c.pacap': {}, 'd.pacap': { saved: true, closed: true } }, new Set(['c.pacap']), now);
  assert.deepEqual(r.map(x => [x.name, x.unfinished, x.on]), [['b', true, true], ['d', false, false], ['a', false, true]]);
});
test('a closed recording is asked about after a day, never dropped', () => {
  const now = 1e12, f = { 'a.pacap': { saved: true, closed: true } };
  assert.equal(offerList([L('a.pacap', now - 1000)], f, new Set(), now).length, 0);
  assert.deepEqual(offerList([L('a.pacap', now - 9e7)], f, new Set(), now).map(x => x.on), [false]);
});
test('asked about before is no longer "while recording"', () => {
  assert.equal(offerList([L('a.pacap', 1)], { 'a.pacap': { seen: true } }, new Set(), 2)[0].unfinished, false);
});
test('texts of mockup 74', () => {
  assert.equal(`${lengthText(728)}, ${sizeText(1.77e9)}`, '12 min 08 s, 1.77 GB');
  assert.equal(`${lengthText(6)}, ${sizeText(14.6e6)}`, '6.00 s, 14.6 MB');
  assert.equal(lengthText(3725), '1 h 02 min'); assert.equal(lengthText(0), 'No samples');
});
