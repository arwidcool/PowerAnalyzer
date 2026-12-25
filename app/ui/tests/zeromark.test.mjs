import test from 'node:test';
import assert from 'node:assert/strict';
import { keepZero, driftOf, meanOf } from '../src/state/zeromark.ts';
const z = (range) => ({ at: 1, v: 3.3, range });

test('a zero ends with the voltage or the range it was made for', () => {
  assert.ok(keepZero(z(0), { v: 3.3, range: 0 }));
  assert.equal(keepZero(z(0), { v: 3.301, range: 0 }), null);
  assert.equal(keepZero(z(0), { v: 3.3, range: 1 }), null);
  assert.ok(keepZero(z(null), { v: 3.3, range: 2 }));
  assert.equal(keepZero(z(null), { v: 1, range: 2 }), null);
  assert.equal(keepZero(null, { v: 1, range: 0 }), null);
});
test('drift: the mean of every valid sample, over 10 nA, in LOW only', () => {
  const r = { n: 3, a: [12e-9, 9, 6e-9], cnt: [300, 0, 100] };
  assert.ok(Math.abs(meanOf(r) - 10.5e-9) < 1e-15);
  assert.ok(driftOf(r, 0) > 10e-9);
  assert.equal(driftOf(r, 1), null);
  assert.equal(driftOf({ n: 1, a: [-9e-9], cnt: [5] }, 0), null);
  assert.ok(driftOf({ n: 1, a: [-11e-9], cnt: [5] }, 0) < 0);
  assert.equal(driftOf(null, 0), null);
});
