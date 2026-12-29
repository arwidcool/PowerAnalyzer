// The big figures: as much as the range resolves 10 times a second, nA, µA, mA or A by size (owner 12-25). The same cases as the unit's
// display, firmware test/panel_test.cpp.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { eng, engParts, rangeParts } from '../src/shell/format.ts';
const t = (v, u, r, to) => rangeParts(v, u, r, to)?.join(' ') ?? null;
test('the same figures as the display of the unit', () => {
  // nA or nW, range 1 to 3 as the unit counts them
  for (const [n, r, v, u] of [[-96000, 3, '-100', 'µA'], [-40000, 3, '-40', 'µA'], [-4000, 3, '0', 'µA'], [7000, 3, '10', 'µA'], [994000, 3, '990', 'µA'], [996000, 3, '1.00', 'mA'], [26026000, 3, '26.03', 'mA'], [999994000, 3, '999.99', 'mA'], [999996000, 3, '1.0000', 'A'], [2512340000, 3, '2.5123', 'A'], [-500000000, 3, '-500.00', 'mA'], [-39988840, 2, '-39.989', 'mA'], [-131963000, 2, '-131.96', 'mW'], [0, 2, '0.0', 'µA'], [7000, 2, '7.0', 'µA'], [-40, 2, '0.0', 'µA'], [-400, 2, '-0.4', 'µA'], [512340, 2, '512.3', 'µA'], [999940, 2, '999.9', 'µA'], [999960, 2, '1.0000', 'mA'], [26224440, 2, '26.2244', 'mA'], [39999960, 2, '40.0000', 'mA'], [0, 1, '0', 'nA'], [2, 1, '0', 'nA'], [-22, 1, '-20', 'nA'], [422, 1, '420', 'nA'], [994, 1, '995', 'nA'], [998, 1, '1.000', 'µA'], [7123, 1, '7.125', 'µA'], [399994, 1, '399.995', 'µA'], [999998, 1, '1.000', 'mA'], [111900000, 3, '111.90', 'mW'], [960000, 3, '960', 'µW'], [30100, 2, '30', 'µW'], [4224440, 2, '4.224', 'mW'], [4979080000, 3, '4.9791', 'W']]) assert.equal(t(n * 1e-9, u.at(-1), r - 1), `${v} ${u}`);
});
test('LOW in 5 nA steps, both signs', () => {
  for (const [n, v, u] of [[0, '0', 'nA'], [2, '0', 'nA'], [3, '5', 'nA'], [5, '5', 'nA'], [7, '5', 'nA'], [8, '10', 'nA'], [12, '10', 'nA'], [995, '995', 'nA'], [1000, '1.000', 'µA'], [9995, '9.995', 'µA'], [10000, '10.000', 'µA']]) {
    assert.equal(t(n * 1e-9, 'A', 0), `${v} ${u}`);
    assert.equal(t(-n * 1e-9, 'A', 0), `${n < 3 ? '' : '-'}${v} ${u}`);
  }
  assert.equal(t(118.004e-6, 'A', 0), '118.005 µA'); assert.equal(t(-118.004e-6, 'A', 0), '-118.00 µA'); assert.equal(t(-99.994e-6, 'A', 0), '-99.995 µA');
  assert.equal(t(999.995e-6, 'A', 0), '999.995 µA'); assert.equal(t(-999.995e-6, 'A', 0), '-1.000 mA'); assert.equal(t(1.005e-6, 'A', 0, 'mA'), '0.001005 mA');
});
test('a voltage, a power in LOW and a range not known stay as they were', () => {
  assert.equal(rangeParts(4.21e-6, 'A', -1), null); assert.equal(rangeParts(4.21e-6, 'W', 0), null); assert.equal(engParts(-1e-13, 'A', 3)[0].startsWith('-'), false);
  assert.equal(rangeParts(3.3, 'V', 2), null); assert.equal(eng(4.21e-6, 'A', 3, 0), '4.210 µA'); assert.equal(eng(4.21e-6, 'A', 3), '4.21 µA'); assert.equal(eng(NaN, 'A', 3, 2), '-');
});
test('a unit picked in Settings keeps the last digit of the range', () => {
  assert.equal(t(0.02634, 'A', 2, 'A'), '0.02634 A'); assert.equal(t(0.02634, 'A', 2, 'µA'), '26340 µA'); assert.equal(t(0.0262244, 'A', 1, 'µA'), '26224.4 µA'); assert.equal(t(420e-9, 'A', 0, 'µA'), '0.420 µA'); assert.equal(t(5e-6, 'A', 2, 'mA'), '0.01 mA');
});
