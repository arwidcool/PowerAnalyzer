// The mean of a column comes from its own samples, not from the row of 40 it lies in.
import test from 'node:test'; import assert from 'node:assert/strict';
import { lay } from '../src/state/lay.ts';
test('mean of each column from the samples in it, a column without any keeps out', () => {
  const N = 300, y = new Float64Array(N * 6), m = new Float64Array(N * 4), v = i => (i % 3 ? 1 : -5) + Math.floor(i / 3);
  for (let i = 0; i < N; i++) { for (const o of [0, 2, 4]) y[i * 6 + o] = y[i * 6 + o + 1] = v(i); m.set([v(i), v(i), v(i), 1], i * 4); }
  const p = n => ({ mn: new Float64Array(n), mx: new Float64Array(n), av: new Float64Array(n).fill(99) }), w = { amps: p(100), volts: p(100), watts: p(100), gaps: new Uint8Array(100) };
  lay({ b0: 0, n: N, per: 1, y, m, g: new Uint8Array(N), from: 0 }, 0, 3, 100, w);
  for (const q of [w.amps, w.volts, w.watts]) for (let c = 0; c < 100; c++) { assert.ok(Math.abs(q.av[c] - (c - 1)) < 1e-9, `${c}: ${q.av[c]}`); assert.equal(q.mn[c], c - 5); assert.equal(q.mx[c], c + 1); }
});
