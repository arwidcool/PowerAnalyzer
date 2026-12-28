// The trips beside Set and Limit in the header (state/tripnote.ts).
import test from 'node:test';
import assert from 'node:assert/strict';
import { tripText, tripSet } from '../src/state/tripnote.ts';

test('three decimals, always with the unit', () => {
  for (const [v, x] of [[4.5, 'OVP 4.500 V'], [5.2, 'OVP 5.200 V'], [12, 'OVP 12.000 V'], [0.1, 'OVP 0.100 V'], [15.999, 'OVP 15.999 V']]) assert.equal(tripText('V', v), x);
  for (const [a, x] of [[1, 'OCP 1.000 A'], [0.05, 'OCP 0.050 A'], [0.001, 'OCP 0.001 A'], [3.299, 'OCP 3.299 A']]) assert.equal(tripText('I', a), x);
});
test('not set is 0: the highest value of the unit', () => {
  assert.equal(tripText('V', 16), 'OVP 0'); assert.equal(tripText('I', 3.3), 'OCP 0'); assert.equal(tripText('I', 0), 'OCP 0');
  assert.equal(tripSet('V', 16), false); assert.equal(tripSet('V', 15.999), true); assert.equal(tripSet('I', 3.3), false); assert.equal(tripSet('I', 3.299), true);
});
test('no value from the unit is not the same as not set', () => {
  assert.equal(tripText('V', null), 'OVP -'); assert.equal(tripText('I', null), 'OCP -'); assert.equal(tripText('V', NaN), 'OVP -');
});
test('every step of the unit shows as it is', () => {
  for (let mv = 100; mv < 16000; mv++) assert.equal(tripText('V', mv / 1000), `OVP ${(mv / 1000).toFixed(3)} V`);
  for (let ma = 1; ma < 3300; ma++) assert.equal(tripText('I', ma / 1000), `OCP ${(ma / 1000).toFixed(3)} A`);
});
