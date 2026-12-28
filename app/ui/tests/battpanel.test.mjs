// One battery panel: when the typed parts show.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { manualOpen } from '../src/state/battmath.ts';

test('open with no pulses, or with something typed', () => {
  assert.equal(manualOpen(false, '', ''), true);
  assert.equal(manualOpen(true, '', ''), false);
  assert.equal(manualOpen(true, '12', ''), true);
  assert.equal(manualOpen(true, '', '4.2'), true);
});
