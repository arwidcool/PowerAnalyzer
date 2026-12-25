// Avg, Min and Max since their reset.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { Since } from '../src/state/since.ts';
test('mean by samples, lowest and highest of all of them', () => {
  const s = new Since(); s.add('a', 1, 0, 9, 10, 2); s.add('a', 4, -3, 5, 30, 1); const g = s.get('a');
  assert.equal(g.avg, 3.25); assert.equal(g.lo, -3); assert.equal(g.hi, 9); assert.equal(g.fine, 1); assert.ok(Number.isNaN(s.get('v').avg));
});
test('a spike before the reset is gone, the other figures stay', () => {
  const s = new Since(); for (const k of ['v', 'a', 'p']) s.add(k, 5, 1, 100, 40);
  s.reset('a', 'mm', 7); assert.ok(Number.isNaN(s.get('a').hi)); assert.equal(s.get('a').avg, 5); assert.equal(s.get('a').mmAt, 7); assert.equal(s.get('p').hi, 100); assert.equal(s.get('v').hi, 100);
  s.add('a', 2, 1.5, 2.5, 40); assert.equal(s.get('a').hi, 2.5); assert.equal(s.get('a').avg, 3.5);
  s.reset('a', 'avg', 9); assert.ok(Number.isNaN(s.get('a').avg)); assert.equal(s.get('a').hi, 2.5); s.add('a', 2, 2, 2, 1); assert.equal(s.get('a').avg, 2);
});
test('a voltage without a current: its lowest and highest count, no mean', () => { const s = new Since(); s.add('v', 3, 2, 4, 0); assert.equal(s.get('v').lo, 2); assert.ok(Number.isNaN(s.get('v').avg)); });
test('a day of samples keeps its digits', () => { const s = new Since(); for (let i = 0; i < 2e6; i++) s.add('a', i & 1 ? 1e-6 : 1.00000002e-6, 1e-6, 2e-6, 40000); assert.ok(Math.abs(s.get('a').avg - 1.00000001e-6) < 1e-18); });
