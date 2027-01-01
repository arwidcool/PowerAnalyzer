// Number entry (BS-PARITY gap 18): SI prefixes, the unit and "4k7" style, in the field's own unit.
import test from 'node:test';
import assert from 'node:assert/strict';
import { numIn, wholeIn } from '../src/shell/format.ts';

const near = (a, b) => assert.ok(Math.abs(a - b) <= 1e-9 * Math.max(1, Math.abs(b)), `${a} != ${b}`);

test('bare numbers are in the field unit', () => {
  near(numIn('3.3', 'V'), 3.3); near(numIn('3,3', 'V'), 3.3); near(numIn('40', 'mA'), 40);
});
test('SI prefix and unit convert to the field unit', () => {
  near(numIn('500u', 'mA'), 0.5); near(numIn('0.5 A', 'mA'), 500); near(numIn('40mA', 'mA'), 40);
  near(numIn('500m', 'V'), 0.5); near(numIn('4k7', 'Ω'), 4700); near(numIn('1m5', 'V'), 0.0015); near(numIn('20 µA', 'µA'), 20);
});
test('not a value gives NaN', () => {
  for (const t of ['', 'abc', '3.3x', '4.7k7', '5 V', '1..2', '1 000', '1 2A', '3 3']) assert.ok(Number.isNaN(numIn(t, 'mA')), t);
});

test('last digit of a current: 5 nA under 1 s, 1 nA from 1 s', async () => {
  const { ampText } = await import('../src/shell/format.ts');
  assert.equal(ampText(4.2134e-6, 0.1), '4.21 µA'); assert.equal(ampText(4.2134e-6, 0.1, 4), '4.215 µA'); assert.equal(ampText(4.2134e-6, 1, 4), '4.213 µA');
  assert.equal(ampText(23.4e-9, 0.1), '25 nA'); assert.equal(ampText(23.4e-9, 1), '23 nA'); assert.equal(ampText(-2e-9, 0.1), '0 nA'); assert.equal(ampText(-23e-9, 1), '-23 nA');
  assert.equal(ampText(0.998e-6, 0.1), '1.00 µA'); assert.equal(ampText(104.2e-6, 0.1), '104 µA'); assert.equal(ampText(0.1183, 0.1), '118 mA'); assert.equal(ampText(1.2345, 1), '1.23 A');
  assert.equal(ampText(1.0049e-6, 0.1), '1.00 µA'); // three figures: rounded once, not by way of 1.005
  assert.equal(ampText(NaN, 1), '-');
  // 5 nA in LOW only: with MID or HIGH fixed the step stays 10 nA
  assert.equal(ampText(23.4e-9, 0.1, 4, 0), '25 nA'); assert.equal(ampText(23.4e-9, 0.1, 4, 1), '20 nA'); assert.equal(ampText(4.2134e-6, 0.1, 4, 2), '4.21 µA');
});

test('a current in 5 nA steps, both signs', async () => {
  const { ampText } = await import('../src/shell/format.ts');
  for (const [n, want] of [[0, '0 nA'], [2, '0 nA'], [3, '5 nA'], [5, '5 nA'], [7, '5 nA'], [8, '10 nA'], [12, '10 nA'], [995, '995 nA'], [1000, '1.000 µA'], [9995, '9.995 µA'], [10000, '10.00 µA']]) {
    assert.equal(ampText(n * 1e-9, 0.1, 4), want);
    assert.equal(ampText(-n * 1e-9, 0.1, 4), n < 3 ? want : `-${want}`);
  }
});
test('a whole number of the Logic tab is read whole or not at all', () => {
  for (const [t, u, v] of [['115200', 'baud', 115200], ['1.5M', 'baud', 1.5e6], ['400 kHz', 'Hz', 400_000], ['400k', 'Hz', 400_000], ['9600 baud', 'baud', 9600], ['50 ms', 'ms', 50], ['20 µs', 'µs', 20]]) assert.equal(wholeIn(t, u), v, t);
  for (const [t, u] of [['115 200', 'baud'], ['1 000', 'µs'], ['1 ms', 'µs'], ['5x', 'bytes'], ['', 'Hz'], ['k', 'Hz']]) assert.ok(Number.isNaN(wholeIn(t, u)), t);
});
test('counts have their thousands apart', async () => {
  const { count } = await import('../src/shell/format.ts');
  assert.equal(count(2469440), '2,469,440'); assert.equal(count(0), '0'); assert.equal(count(NaN), '-'); assert.equal(count(undefined), '-');
});
