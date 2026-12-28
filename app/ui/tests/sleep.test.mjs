// The sleep current: charge between the pulses over the time between them.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { meanOf } from '../src/state/pulses.ts';

test('mean of a part', () => {
  assert.equal(meanOf(8.4e-6, 2), 4.2e-6);
  assert.equal(meanOf(0, 2), 0);
});
test('no time gives no figure, never zero', () => {
  for (const t of [0, -1, NaN]) assert.ok(Number.isNaN(meanOf(1e-6, t)));
});
