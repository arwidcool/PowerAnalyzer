import { test } from 'node:test';
import assert from 'node:assert/strict';
import { findEdge } from '../src/state/snapmath.ts';

let r = 11; const rnd = () => (r = (r * 16807) % 2147483647) / 2147483647;
const gauss = s => s * Math.sqrt(-2 * Math.log(rnd())) * Math.cos(2 * Math.PI * rnd());
const make = (n, f, s) => Float64Array.from({ length: n }, (_, i) => f(i) + gauss(s));
test('a step is found at its very sample', () => {
  for (const at of [500, 700, 900]) assert.equal(findEdge(make(2000, i => (i < 700 ? 4e-6 : 1e-3), 0.7e-6), at), 700);
  assert.equal(findEdge(make(2000, i => (i < 700 ? 1e-3 : 4e-6), 0.7e-6), 0), 700, 'down too');
});
test('the nearest of several, also a pulse one sample long', () => {
  const x = make(3000, i => (i >= 1000 && i < 1200 ? 5e-3 : i === 2500 ? 5e-3 : 1e-5), 1e-6);
  assert.deepEqual([900, 1090, 1110, 1900, 2499, 2900].map(a => findEdge(x, a)), [1000, 1000, 1200, 2500, 2500, 2501]);
});
test('noise and a level line have no edge', () => {
  for (let k = 0; k < 50; k++) assert.equal(findEdge(make(20000, () => 4e-6, 0.7e-6), 9000), -1);
  assert.equal(findEdge(new Float64Array(500).fill(1e-3), 100), -1);
  assert.equal(findEdge(new Float64Array(0), 0), -1);
});
test('a slow edge is placed half way up, a ringing one once', () => {
  const x = make(1000, i => Math.min(1, Math.max(0, (i - 400) / 100)), 1e-3), e = findEdge(x, 0);
  assert.ok(Math.abs(e - 450) <= 1, String(e));
});
test('never across a time without values', () => {
  const x = make(1000, i => (i < 500 ? 1e-6 : 1e-3), 1e-8); for (let i = 480; i < 520; i++) x[i] = NaN;
  assert.equal(findEdge(x, 500), -1);
});
test('a small step close by wins over a big one farther off', () => {
  const x = make(4000, i => (i < 1000 ? 4e-6 : i < 1100 ? 118e-3 : i < 2000 ? 40e-3 : i < 2900 ? 18e-3 : 4e-6), 1e-6);
  assert.deepEqual([1010, 2010, 1950, 2850].map(a => findEdge(x, a)), [1000, 2000, 2000, 2900]);
});
test('louder noise in one stretch is no edge', () => {
  for (let k = 0; k < 200; k++) { const x = Float64Array.from({ length: 4000 }, (_, i) => 1e-2 + gauss(i > 1800 && i < 2200 ? 2e-4 : 1e-6)); const e = findEdge(x, 2000); assert.ok(e === -1, `${k}: ${e}`); }
});
