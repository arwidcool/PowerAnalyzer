import { test } from 'node:test';
import assert from 'node:assert/strict';
import { step, rangeStep } from '../src/state/navmath.ts';

const L = [{ t: 3 }, { t: 1 }, { t: 2 }];
test('next and previous leave the one we are on', () => {
  assert.equal(step(L, 2, 1).t, 3); assert.equal(step(L, 2, -1).t, 1); assert.equal(step(L, 3, 1), null); assert.equal(step(L, 0, 1).t, 1);
});
test('range changes: same walking up, down and by hand', () => {
  const range = [0, 0, 1, 1, -1, 1, 2, 0, 0, 2, 2], gaps = [0, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0];
  const rows = { n: 11, t: range.map((_, i) => i / 10), range, gaps, find(t) { let i = 0; while (i < 11 && this.t[i] < t) i++; return i; } };
  const want = [0.2, 0.6, 0.7, 0.9];
  const up = [], down = [];
  for (let t = -1, e; (e = rangeStep(rows, t, 1)); t = e.t) up.push(e.t);
  for (let t = 5, e; (e = rangeStep(rows, t, -1)); t = e.t) down.unshift(e.t);
  assert.deepEqual(up, want); assert.deepEqual(down, want);
  assert.deepEqual(rangeStep(rows, 0.65, 1), { t: 0.7, from: 2, to: 0 });
  assert.deepEqual(rangeStep(rows, 0.65, -1), { t: 0.6, from: 1, to: 2 });
});
