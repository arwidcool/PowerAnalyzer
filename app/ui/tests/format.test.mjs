// Number entry (BS-PARITY gap 18): SI prefixes, the unit and "4k7" style, in the field's own unit.
import test from 'node:test';
import assert from 'node:assert/strict';
import { numIn } from '../src/shell/format.ts';

const near = (a, b) => assert.ok(Math.abs(a - b) <= 1e-9 * Math.max(1, Math.abs(b)), `${a} != ${b}`);

test('bare numbers are in the field unit', () => {
  near(numIn('3.3', 'V'), 3.3); near(numIn('3,3', 'V'), 3.3); near(numIn('40', 'mA'), 40);
});
test('SI prefix and unit convert to the field unit', () => {
  near(numIn('500u', 'mA'), 0.5); near(numIn('0.5 A', 'mA'), 500); near(numIn('40mA', 'mA'), 40);
  near(numIn('500m', 'V'), 0.5); near(numIn('4k7', 'Ω'), 4700); near(numIn('1m5', 'V'), 0.0015); near(numIn('20 µA', 'µA'), 20);
});
test('not a value gives NaN', () => {
  for (const t of ['', 'abc', '3.3x', '4.7k7', '5 V', '1..2']) assert.ok(Number.isNaN(numIn(t, 'mA')), t);
});

test('last digit of a current: 10 nA under 1 s, 1 nA from 1 s', async () => {
  const { ampText } = await import('../src/shell/format.ts');
  assert.equal(ampText(4.2134e-6, 0.1), '4.21 µA'); assert.equal(ampText(4.2134e-6, 0.1, 4), '4.21 µA'); assert.equal(ampText(4.2134e-6, 1, 4), '4.213 µA');
  assert.equal(ampText(23.4e-9, 0.1), '20 nA'); assert.equal(ampText(23.4e-9, 1), '23 nA'); assert.equal(ampText(-3e-9, 0.1), '0 nA'); assert.equal(ampText(-23e-9, 1), '-23 nA');
  assert.equal(ampText(0.996e-6, 0.1), '1.00 µA'); assert.equal(ampText(104.2e-6, 0.1), '104 µA'); assert.equal(ampText(0.1183, 0.1), '118 mA'); assert.equal(ampText(1.2345, 1), '1.23 A');
  assert.equal(ampText(NaN, 1), '-');
});
