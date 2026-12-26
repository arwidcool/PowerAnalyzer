import test from 'node:test'; import assert from 'node:assert/strict';
import { rowBins } from '../src/state/rowbins.ts';
const rows = (n, f) => { const r = { n, find: t => { let i = 0; while (i < n && r.t[i] < t) i++; return i; } }; for (const k of ['t', 'a', 'v', 'p', 'amin', 'amax', 'vmin', 'vmax', 'pmin', 'pmax', 'cnt', 'gaps', 'gapN', 'range']) r[k] = Float64Array.from({ length: n }, (_, i) => f(i)[k] ?? 0); return r; };
const r = rows(100, i => ({ t: i * 40 / 4e5, a: i, v: 5, p: 5 * i, amin: i - 1, amax: i + 1, vmin: 4, vmax: 6, pmin: 0, pmax: 9, cnt: i === 3 ? 0 : i === 5 ? 20 : 40, gaps: i === 3 ? 2 : 0 }));
test('the mean weighs each row by its samples', () => {
  const b = rowBins(r, 0, 0.0099, 400, false);
  let q = 0, k = 0; for (let i = 0; i < 10; i++) { const n = i === 3 ? 0 : i === 5 ? 20 : 40; q += i * n; k += n; }
  assert.equal(b.n, 10); assert.ok(Math.abs(b.y[0] - q / k) < 1e-12); assert.equal(b.y[0], b.y[1]); assert.equal(b.y[2], 5); assert.equal(b.g[0] & 15, 0);
});
test('extremes keep the lowest and highest', () => { const b = rowBins(r, 0, 0.0099, 400, true); assert.deepEqual([...b.y.slice(0, 6)], [-1, 10, 4, 6, 0, 9]); });
test('the charge of a view is the same at every rate', () => {
  const sum = per => { const b = rowBins(rows(100, i => ({ t: i * 40 / 4e5, a: Math.sin(i), v: 1, p: 1, cnt: 40 })), 0, 0.00999, per, false); let s = 0; for (let i = 0; i < b.n; i++) s += b.y[i * 6] * per; return s; };
  assert.ok(Math.abs(sum(400) - sum(40)) < 1e-9 && Math.abs(sum(4000) - sum(40)) < 1e-9);
});
