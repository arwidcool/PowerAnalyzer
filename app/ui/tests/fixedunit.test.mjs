// A reading in a unit that does not change shows the same digits as the best unit, never a rounded 0.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { ampParts, engParts, partsIn } from '../src/shell/format.ts';

const t = (...a) => partsIn(...a).join(' ');
test('auto is the figure as before', () => { for (const v of [0, 4.21e-6, 0.1178, 2.5, -3e-7, NaN]) { assert.deepEqual(partsIn(v, 'V', '', 5), engParts(v, 'V', 5)); assert.deepEqual(partsIn(v, 'A', '', 3, 0.3), ampParts(v, 0.3, 3)); } });
test('fixed units', () => {
  assert.equal(t(4.21e-6, 'A', 'mA', 3, 0.3), '0.00421 mA');
  assert.equal(t(4.21e-6, 'A', 'A', 3, 0.3), '0.00000421 A');
  assert.equal(t(4.21e-6, 'A', 'nA', 3, 0.3), '4210 nA');
  assert.equal(t(0.117869, 'A', 'µA', 3, 0.3), '117869 µA');
  assert.equal(t(2.5, 'A', 'mA', 3, 0.3), '2500 mA');
  assert.equal(t(-3.3e-7, 'A', 'µA', 3, 0.3), '-0.330 µA');
  assert.equal(t(3.30004, 'V', 'mV', 5), '3300.0 mV');
  assert.equal(t(13.86e-6, 'W', 'mW', 4), '0.01386 mW');
  assert.equal(t(1e-9, 'A', 'A', 3, 0.3), '0 A');
  assert.equal(t(0, 'V', 'mV', 5), '0.0 mV'); assert.equal(t(NaN, 'V', 'mV', 5), '- ');
});
test('the value is right to half the last digit of the best unit', () => {
  for (let i = 0; i < 4000; i++) {
    const v = (i % 2 ? 1 : -1) * 10 ** (-8 + (i * 7919 % 4000) / 4000 * 8.4), k = { A: 1, mA: 1e-3, 'µA': 1e-6, nA: 1e-9 };
    const [n, p] = ampParts(v, 0.3, 4), last = k[p] * 10 ** -(n.split('.')[1] ?? '').length;
    for (const u of Object.keys(k)) { const [m, q] = partsIn(v, 'A', u, 4, 0.3); assert.equal(q, u); assert.ok(Math.abs(m * k[u] - v) <= last * 0.5001 + 5.001e-9, `${v} ${n} ${p} ${m} ${q}`); assert.ok(v === 0 || Number(m) !== 0 || Number(n) === 0); }
  }
});
