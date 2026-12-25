import test from 'node:test';
import assert from 'node:assert/strict';
import { faultWords, refusalWords } from '../src/state/faultwords.ts';
test('the unit\'s code words become words', () => {
  assert.equal(faultWords('ovp_trip'), 'Over-voltage'); assert.equal(faultWords('ilim_trip'), 'Over-current');
  assert.equal(faultWords('new_thing'), 'New thing', 'not known yet'); assert.equal(faultWords('Over-voltage'), 'Over-voltage');
  for (const s of ['Off at the limit.', 'Watchdog. Output off.']) assert.equal(faultWords(s), s, 'a sentence stays as sent');
});

test('a refusal of the unit says what is in the way', () => {
  assert.equal(refusalWords('Settings conflict; discharge on.'), 'Discharge is running. Try again when it ends.');
  assert.equal(refusalWords('Settings conflict; no steps.'), 'No steps.');
  assert.equal(refusalWords('Data out of range; 0 to 15.'), 'Data out of range; 0 to 15.');
});
