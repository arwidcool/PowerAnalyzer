// A change that rounds to nothing has no sign.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { pctText } from '../src/state/selmath.ts';
test('change in percent', () => {
  assert.equal(pctText(-0.02), '0.0 %'); assert.equal(pctText(0.04), '0.0 %'); assert.equal(pctText(-0), '0.0 %');
  assert.equal(pctText(-0.06), '-0.1 %'); assert.equal(pctText(12.34), '+12.3 %'); assert.equal(pctText(NaN), '-');
});
