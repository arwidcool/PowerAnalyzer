import { test } from 'node:test';
import assert from 'node:assert/strict';
import { refChanges } from '../src/state/selmath.ts';

const st = (peak, q, e, dur = 10) => ({ a: [q / dur, 0, peak], v: [3.3, 3.3, 3.3], p: [e / dur, 0, 0], dur, n: 100, gaps: 0, q, e, fine: 0, lost: 0, skipped: 0, unmeasured: 0 });

test('peak, charge, energy and length against the reference', () => {
  assert.deepEqual(refChanges(st(0.12, 3e-3, 9.9e-3), st(0.1, 2e-3, 6.6e-3), 12, 10).map(x => Math.round(x)), [20, 50, 50, 20]);
});
test('a reference that covers part of the view gives no charge or energy change', () => {
  const r = refChanges(st(0.1, 3e-3, 9e-3, 10), st(0.1, 1e-3, 3e-3, 4), 10, 4);
  assert.equal(r[0], 0); assert.ok(Number.isNaN(r[1])); assert.ok(Number.isNaN(r[2]));
});
test('Live has no length, no data gives no figure', () => {
  assert.ok(Number.isNaN(refChanges(st(0.1, 1e-3, 3e-3), st(0.1, 1e-3, 3e-3), NaN, 10)[3]));
  assert.ok(refChanges(null, st(0.1, 1e-3, 3e-3), NaN, NaN).every(Number.isNaN));
});
