import { test } from 'node:test';
import assert from 'node:assert/strict';
import { edgeRow, powerAfter } from '../src/state/poweron.ts';

test('the first row where the voltage has risen', () => {
  assert.equal(edgeRow([0, 0.001, 0.02, 1.2, 3.3], 5, 3.3), 3);
  assert.equal(edgeRow([0, 0.2, 0.4, 3.3], 4, 3.3), 2);
});
test('an output already on, or never on, has no edge', () => {
  assert.equal(edgeRow([3.3, 3.3, 3.3], 3, 3.3), -1);
  assert.equal(edgeRow([0, 0, 0], 3, 3.3), -1);
  assert.equal(edgeRow([], 0, null), -1);
});
test('a low set voltage keeps a 50 mV level, rows with no reading are passed over', () => {
  assert.equal(edgeRow([0.01, 0.03, NaN, 0.2], 4, 0.3), 3);
  assert.equal(edgeRow([NaN, 3.3], 2, 3.3), -1);
});
test('only the rows asked for are read', () => { assert.equal(edgeRow([0, 0, 3.3], 2, 3.3), -1); });
test('a part that starts later keeps the edge only when it holds it', () => {
  assert.equal(powerAfter(0.3, 0.1).toFixed(3), '0.200');
  assert.equal(powerAfter(0.3, 0.5), undefined);
  assert.equal(powerAfter(undefined, 0), undefined);
});
