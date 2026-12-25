import test from 'node:test';
import assert from 'node:assert/strict';
import { meanOfLast, voltsOfLast, clampRead, stepOf, readTime, READ_STEPS } from '../src/state/readavg.ts';
// a circle of 8 rows, times 40 samples apart, the oldest overwritten
const ring = () => ({ t: [360, 400, 440, 160, 200, 240, 280, 320], a: [9, 10, 11, 4, 5, 6, 7, 8], v: Array(8).fill(3), p: [27, 30, 33, 12, 15, 18, 21, 24], n: Array(8).fill(40), gaps: Array(8).fill(0), head: 3, count: 8 });
test('one row for one row of time', () => { assert.equal(meanOfLast(ring(), 2, 40).amps, 11); });
test('three rows, across the seam of the circle', () => { const m = meanOfLast(ring(), 2, 120); assert.equal(m.amps, 10); assert.equal(m.watts, 30); assert.equal(m.n, 120); });
test('longer than what is held: everything held', () => { assert.equal(meanOfLast(ring(), 2, 1e9).amps, 7.5); });
test('weighted by valid samples, gaps left out', () => {
  const r = ring(); r.n[1] = 10; r.gaps[0] = 1;
  // rows 11 (40) and 10 (10): (440 + 100) / 50
  assert.equal(meanOfLast(r, 2, 120).amps, 10.8);
});
test('steps go up to 1 s and are found again', () => {
  assert.equal(READ_STEPS.at(-1).s, 1);
  for (const s of READ_STEPS) { assert.equal(stepOf(s.s), s); assert.equal(stepOf(Number(String(s.s))), s); assert.equal(clampRead(s.s), s.s); }
  assert.equal(stepOf(0.037), undefined); assert.equal(readTime(0.037), '37 ms'); assert.equal(readTime(0.0005), '500 µs');
  assert.equal(clampRead(1e-5), 1e-4); assert.equal(clampRead(5), 1);
});
test('the voltage goes on while only the current has no value', () => {
  const r = ring(); r.gaps[2] = -40; r.n[2] = 0; r.v[2] = 9;
  assert.equal(voltsOfLast(r, 2, 40), 9); assert.equal(voltsOfLast(r, 2, 80), 6);
  assert.equal(meanOfLast(r, 1, 40).amps, 10);
  r.gaps[2] = 40; assert.equal(voltsOfLast(r, 1, 40), 3); // lost samples have no voltage either
});
