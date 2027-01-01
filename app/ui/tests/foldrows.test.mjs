// A recording without a set length: its rows are joined two by two, so a night of it fits. Nothing of a sample is lost by that.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { ROW } from '../src/engine/row.ts';

const need = { skip: !built && 'wasm pkg not built', timeout: 120_000 };
const near = (a, b, e, what) => assert.ok(a === b || Math.abs(a - b) <= e * Math.max(Math.abs(a), Math.abs(b)), `${what} ${a} ${b}`);

test('hours of rows without a set length stay under twice MAX_ROWS, with every figure as before', need, async () => {
  await state();
  const C = await import('../src/state/capture.ts'), { colsScan } = await import('../src/state/pyramid.ts');
  const cap = await C.newCapture('x', 60 * 2_430_000); cap.folds = true; cap.start({});
  const per = Math.round(4e5 / cap.rate), K = 4096, N = 2440, b = new Float64Array(ROW * K);
  assert.equal(per, 12);
  // Every kind of row: whole, a part lost, only the current missing, a pause, nothing at all, a hole.
  let t = 7 * per, x = 1, q = 0, n = 0, lost = 0, gaps = 0, lo = Infinity, hi = -Infinity, vhi = -Infinity, fill = 0, c = 0; const t0 = t;
  const rnd = () => { x = Math.imul(x, 1103515245) + 12345 >>> 0; return x / 2 ** 32; };
  for (let k = 0; k < N; k++) {
    b.fill(0);
    for (let j = 0; j < K; j++, t += per) {
      const o = j * ROW, r = rnd(), a = 1e-3 + 1e-3 * rnd(), v = 3 + rnd(); let m = per;
      if (r < 0.001) { m = 5; b[o + 7] = 7; b[o + 13] = 7; lost += 7; gaps += 7; }
      else if (r < 0.002) { m = 0; b[o + 7] = -per; b[o + 15] = per; gaps += per; }
      else if (r < 0.003) { m = 9; b[o + 14] = 3; b[o + 16] = 3 * a; fill += 3 * a; }
      else if (r < 0.004) { m = 0; b[o + 15] = per; }
      b[o] = t; b[o + 8] = m ? k % 3 : -1;
      if (m || r < 0.002) { b[o + 4] = v; b[o + 5] = v - 0.1; b[o + 6] = v + 0.1; vhi = Math.max(vhi, Math.fround(v + 0.1)); }
      if (m) { b[o + 1] = a; b[o + 2] = a / 2; b[o + 3] = a * 2; b[o + 9] = a * v; b[o + 10] = a; b[o + 11] = 4 * a; b[o + 12] = m; q += a * m; n += m; lo = Math.min(lo, Math.fround(a / 2)); hi = Math.max(hi, Math.fround(a * 2)); }
      if (++c === 3_000_000) t += 400_000 * 5; // 5 s without rows
    }
    cap.addRows(b, K); cap.rowsDone();
    assert.ok(cap.n <= 2 * C.MAX_ROWS, `${cap.n} rows`);
  }
  cap.end();
  assert.ok(cap.n >= C.MAX_ROWS && cap.t.length <= 4.2e6, `${cap.n} rows, room for ${cap.t.length}`);
  assert.equal(cap.rate, 4e5 / 48);
  for (let i = 1; i < cap.n; i++) if (!(cap.t[i] > cap.t[i - 1])) assert.fail(`time goes back at row ${i}`);
  assert.equal(cap.t[0], t0 / 4e5);
  for (const s of [cap.cols(cap.t0, cap.t1, 1000).stats, colsScan(cap, cap.t0, cap.t1, 1000, 4e5).stats]) {
    assert.equal(s.n, n); assert.equal(s.lost, lost); assert.equal(s.gaps, gaps); assert.equal(s.a[1], lo); assert.equal(s.a[2], hi); assert.equal(s.v[2], vhi);
    near(s.q, (q + fill) / 4e5, 1e-12, 'charge'); near(s.a[0], q / n, 1e-12, 'mean');
  }
});
test('the rows are those of the file opened again', need, async () => {
  const C = await import('../src/state/capture.ts'), { loadEngine } = await import('../src/engine/wasm.ts'), { encode } = await import('./unitframes.mjs');
  const P = (await loadEngine()).Processor, one = new C.Capture('a', new P(4e5 / 12, 1, 10, 0), 4e5 / 12), two = new C.Capture('b', new P(4e5 / 24, 1, 10, 0), 4e5 / 24);
  one.start({}); two.start({}); one.folds = true; let first = true;
  for (let k = 0; k < 200; k++) { const f = encode(k); if (k === 90) continue; one.push(f); two.push(f); if (k > 20 && first) { one.halve(); first = false; } }
  one.end(); two.end();
  assert.equal(one.n, two.n); assert.equal(one.rate, two.rate);
  for (let i = 0; i < one.n; i++) {
    for (const k of ['t', 'amin', 'amax', 'vmin', 'vmax', 'cnt', 'gapN', 'lostN', 'skipN', 'unmeasN', 'gaps', 'range']) assert.equal(one[k][i], two[k][i], `${k} of row ${i}`);
    for (const k of ['a', 'v', 'p', 'fillA', 'fillP']) near(one[k][i], two[k][i], 1e-12, `${k} of row ${i}`);
  }
});
