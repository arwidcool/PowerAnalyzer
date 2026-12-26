import test from 'node:test'; import assert from 'node:assert/strict';
import { addOwn, cutOwn, readOwn } from '../src/state/ownspan.ts';
test('pieces that touch are one time, others stay apart', () => {
  const l = []; addOwn(l, [400, 1423]); addOwn(l, [1424, 2447, 900000, 901023]);
  assert.deepEqual(l, [[0.001, 2448 / 4e5], [2.25, 901024 / 4e5]]);
});
test('shift, cut and a bad file', () => {
  const l = []; addOwn(l, [0, 399999], 5); assert.deepEqual(l, [[5, 6]]);
  assert.deepEqual(cutOwn(l, 5.5, 9), [[0, 0.5]]); assert.deepEqual(cutOwn(l, 7, 9), []);
  assert.deepEqual(readOwn([[1, 2], [3], 'x', [2, 1]]), [[1, 2]]); assert.deepEqual(readOwn(null), []);
});
