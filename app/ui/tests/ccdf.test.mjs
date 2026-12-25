import { test } from 'node:test';
import assert from 'node:assert/strict';
import { above, shareText } from '../src/state/ccdf.ts';
import { digitsOf } from '../src/shell/digits.ts';

const PER = 100, LO = -12, NB = 1400;
test('share above a current: the same as counting the samples', () => {
  const n = [0, 1, 2, 3].map(() => new Float64Array(NB)), xs = []; let r = 5, zero = 0;
  for (let i = 0; i < 20000; i++) {
    r = (r * 16807) % 2147483647; const v = i % 10 ? 10 ** (-6 + 4 * r / 2147483647) : i % 20 ? 0 : -1e-6; xs.push(v);
    if (v > 0) n[i % 4][Math.floor((Math.log10(v) - LO) * PER)]++; else zero++;
  }
  const up = above({ n }, NB);
  for (const i of [0, 650, 777, 900, 999, 1100]) { const a = 10 ** (i / PER + LO); assert.equal(up[i], xs.filter(v => v > 0 && Math.log10(v) >= i / PER + LO).length, String(a)); }
  assert.equal(up[0], 20000 - zero); assert.equal(up[NB], 0);
});
test('shares in words', () => {
  assert.deepEqual([1, 0.5, 0.12345, 0.01, 0.001234, 1e-5, 2.5e-6, 0].map(shareText), ['100 %', '50 %', '12.3 %', '1 %', '0.123 %', '0.001 %', '0.00025 %', '0 %']);
});
test('level digits: what was typed is what is shown', () => {
  const show = (mA, min) => mA.toFixed(digitsOf(mA, min));
  assert.deepEqual([[0.005, 2], [10, 2], [0.0005, 2], [12.345, 2], [3.3, 3], [0, 2], [5e-6 * 1e3, 2], [1500, 0], [0.1, 0]].map(a => show(...a)), ['0.005', '10.00', '0.0005', '12.345', '3.300', '0.00', '0.005', '1500', '0.1']);
});
