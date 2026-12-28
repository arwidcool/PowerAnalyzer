// The trips beside Set and Limit in the header (state/tripnote.ts).
import test from 'node:test';
import assert from 'node:assert/strict';
import { tripText, tripSet } from '../src/state/tripnote.ts';

test('over-voltage: two digits', () => {
  for (const [v, t] of [[4.5, 'OV 4.5'], [5.2, 'OV 5.2'], [3.6, 'OV 3.6'], [5, 'OV 5.0'], [12, 'OV 12'], [15.2, 'OV 15'], [0.1, 'OV 0.10'], [0.5, 'OV 0.50'], [1.15, 'OV 1.2'], [9.94, 'OV 9.9'], [9.96, 'OV 10'], [0.996, 'OV 1.0'], [15.999, 'OV 16']])
    assert.equal(tripText('V', v), t);
});
test('over-current: two digits, always with its unit', () => {
  for (const [a, t] of [[1, 'OC 1.0 A'], [0.05, 'OC 50 mA'], [0.001, 'OC 1.0 mA'], [0.0055, 'OC 5.5 mA'], [0.00996, 'OC 10 mA'], [0.0994, 'OC 99 mA'], [0.0996, 'OC 0.10 A'], [0.1, 'OC 0.10 A'], [0.22, 'OC 0.22 A'], [0.996, 'OC 1.0 A'], [2.5, 'OC 2.5 A'], [3.299, 'OC 3.3 A']])
    assert.equal(tripText('I', a), t);
});
test('not set is 0: the highest value of the unit', () => {
  assert.equal(tripText('V', 16), 'OV 0'); assert.equal(tripText('I', 3.3), 'OC 0'); assert.equal(tripText('I', 0), 'OC 0');
  assert.equal(tripSet('V', 16), false); assert.equal(tripSet('V', 15.999), true); assert.equal(tripSet('I', 3.3), false); assert.equal(tripSet('I', 3.299), true);
});
test('no value from the unit is not the same as not set', () => {
  assert.equal(tripText('V', null), 'OV -'); assert.equal(tripText('I', null), 'OC -'); assert.equal(tripText('V', NaN), 'OV -');
});
test('every step of the unit: two digits and within half a step of them', () => {
  const check = (k, x, unit) => {
    const m = /^O[VC] ([0-9.]+)(?: (A|mA))?$/.exec(tripText(k, x)); assert.ok(m, `${x}`);
    assert.equal(m[2], unit?.(x), `${x}`);
    assert.equal(m[1].replace('.', '').replace(/^0+/, '').length, 2, `${x}: ${m[0]}`);
    const v = Number(m[1]) / (m[2] === 'mA' ? 1000 : 1); assert.ok(Math.abs(v - x) <= x * 0.05 + 1e-9, `${x}: ${m[0]}`);
  };
  for (let mv = 100; mv < 16000; mv++) check('V', mv / 1000);
  for (let ma = 1; ma < 3300; ma++) check('I', ma / 1000, x => (x < 0.0995 ? 'mA' : 'A'));
});
