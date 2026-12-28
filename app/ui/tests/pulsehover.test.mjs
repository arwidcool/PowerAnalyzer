import { test } from 'node:test';
import assert from 'node:assert/strict';
import { pulseAt } from '../src/state/pulsehover.ts';

const p = (t0, t1) => ({ t0, t1 });
const list = [p(1, 2), p(5, 5.001), p(9, 10)];
test('inside a pulse, with the one after it', () => {
  const r = pulseAt(list, 1.5, 0);
  assert.equal(r.p, list[0]); assert.equal(r.next, list[1]);
  assert.equal(pulseAt(list, 9.5, 0).next, null);
});
test('a narrow pulse is found within the slack, none between pulses', () => {
  assert.equal(pulseAt(list, 5.02, 0.03).p, list[1]);
  assert.equal(pulseAt(list, 3, 0.03), null);
  assert.equal(pulseAt([], 3, 1), null);
});
test('of two within reach the nearer one', () => {
  assert.equal(pulseAt([p(1, 2), p(2.2, 3)], 2.15, 0.5).p.t0, 2.2);
});
