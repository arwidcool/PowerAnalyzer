import { test } from 'node:test';
import assert from 'node:assert/strict';
import { Views } from '../src/state/viewhist.ts';

const v = (t0, t1, follow = false) => ({ follow, t0, t1 });
test('nothing to go back to at first', () => {
  const h = new Views();
  h.note(v(0, 10), 0);
  assert.equal(h.can, false); assert.equal(h.back(1), null);
});
test('each view apart in time is one step back', () => {
  const h = new Views();
  h.note(v(0, 10), 0); h.note(v(2, 4), 1000); h.note(v(2, 3), 2000);
  assert.deepEqual(h.back(3000), v(2, 4));
  h.note(v(2, 4), 3010);
  assert.deepEqual(h.back(4000), v(0, 10));
  assert.equal(h.can, false);
});
test('a drag is one step', () => {
  const h = new Views();
  h.note(v(0, 10), 0); h.note(v(1, 11), 1000); h.note(v(2, 12), 1100); h.note(v(3, 13), 1200);
  assert.deepEqual(h.back(3000), v(0, 10));
});
test('a following plot that only moves with time is not a new view', () => {
  const h = new Views();
  h.note(v(0, 2, true), 0); h.note(v(5, 7, true), 1000); h.note(v(9, 11, true), 2000);
  assert.equal(h.can, false);
  h.note(v(9, 11), 3000);
  assert.deepEqual(h.back(4000), v(0, 2, true));
});
test('the list keeps the last 50', () => {
  const h = new Views();
  for (let i = 0; i < 80; i++) h.note(v(i, i + 1), i * 1000);
  let n = 0; while (h.back(1e6 + n)) n++;
  assert.equal(n, 50);
});
