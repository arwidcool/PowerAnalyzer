import { test } from 'node:test';
import assert from 'node:assert/strict';
import { markSpans } from '../src/state/markmath.ts';

const m = (id, t, text) => ({ id, t, text });
test('fewer than two marks: no stretch', () => {
  assert.deepEqual(markSpans([]), []);
  assert.deepEqual(markSpans([m(1, 2, 'a')]), []);
});
test('two marks: one stretch, no total row', () => {
  assert.deepEqual(markSpans([m(2, 3, 'b'), m(1, 1, 'a')]), [{ key: '1-2', from: 'a', to: 'b', t0: 1, t1: 3 }]);
});
test('each mark to the next in time order, then first to last', () => {
  const s = markSpans([m(3, 9, 'c'), m(1, 1, 'a'), m(2, 4, 'b')]);
  assert.deepEqual(s.map(x => [x.from, x.to, x.t0, x.t1]), [['a', 'b', 1, 4], ['b', 'c', 4, 9], ['a', 'c', 1, 9]]);
  assert.equal(s.at(-1).all, true);
});
test('two marks at one time give no empty stretch', () => {
  assert.deepEqual(markSpans([m(1, 1, 'a'), m(2, 1, 'b'), m(3, 2, 'c')]).map(x => x.key), ['2-3']);
});
