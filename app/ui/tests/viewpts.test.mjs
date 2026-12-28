// Points of the live plot: every column is the lowest and highest point in it, at any window length.
import test from 'node:test';
import assert from 'node:assert/strict';
import { ViewPts } from '../src/state/viewpts.ts';
const SPS = 400000; let seed = 7; const rnd = () => (seed = seed * 16807 % 2147483647) / 2147483647;
const cols = n => ({ mn: new Float64Array(n).fill(-9), mx: new Float64Array(n).fill(9) });

for (const [rate, secs, win] of [[10000, 100, 2], [10000, 100, 90], [1000, 700, 600], [100, 7000, 5000], [10, 7000, 60]]) test(`${rate} per second, ${win} s window`, () => {
  const p = new ViewPts(), N = rate * secs, a = new Float32Array(N);
  for (let i = 0; i < N; i++) { a[i] = rnd(); p.add(i * SPS / rate, a[i], a[i], 2 * a[i], 2 * a[i], 3 * a[i], 3 * a[i]); }
  const n = 100, A = cols(n), V = cols(n), P = cols(n), t0 = secs - win; p.draw(t0, secs, n, A, V, P);
  // One column of slack: long windows are drawn from bins, whose edges need not meet the column's.
  for (let c = 1; c < n - 1; c++) {
    let lo = 9, hi = -9, wlo = 9, whi = -9;
    for (let i = Math.max(0, Math.ceil((t0 + (c - 0.13) * win / n) * rate)); i < N && i / rate < t0 + (c + 1.13) * win / n; i++) { wlo = Math.min(wlo, a[i]); whi = Math.max(whi, a[i]); }
    for (let i = Math.ceil((t0 + (c + 0.13) * win / n) * rate); i < N && i / rate < t0 + (c + 0.87) * win / n; i++) { lo = Math.min(lo, a[i]); hi = Math.max(hi, a[i]); }
    if (lo === 9) continue;
    assert.ok(A.mn[c] <= lo && A.mn[c] >= wlo && A.mx[c] >= hi && A.mx[c] <= whi, `column ${c}: ${A.mn[c]} to ${A.mx[c]}, points ${lo} to ${hi}`);
    assert.ok(V.mn[c] <= 2 * lo + 1e-6 && P.mx[c] >= 3 * hi - 1e-6);
  }
});

test('before the first point and after the newest one the history stays, and a reset empties it', () => {
  const p = new ViewPts(); for (let i = 0; i < 10; i++) p.add((5 + i / 10) * SPS, 1, 1, 1, 1, 1, 1);
  const A = cols(10); p.draw(0, 10, 10, A, cols(10), cols(10));
  assert.deepEqual([...A.mn].map(x => (x === x ? x : null)), [-9, -9, -9, -9, -9, 1, -9, -9, -9, -9]);
  p.reset(); const B = cols(10); p.draw(0, 10, 10, B, cols(10), cols(10)); assert.equal(B.mn[7], -9);
});

for (const rate of [10000, 100]) test(`a time without a current keeps its voltage and never spoils its neighbours, ${rate} per second`, () => {
  const p = new ViewPts(), N = rate * 20; // no current from 8 s to 9 s
  for (let i = 0; i < N; i++) { const no = i / rate >= 8 && i / rate < 9, a = no ? NaN : 1; p.add(i * SPS / rate, a, a, 5, 5, a, a); }
  for (const n of [15, 200]) {
    const A = cols(n), V = cols(n), P = cols(n); p.draw(0, 20, n, A, V, P);
    assert.ok(V.mn.every(x => x === 5) && V.mx.every(x => x === 5), 'voltage in every column');
    for (let c = 0; c < n; c++) {
      const t0 = c * 20 / n, t1 = t0 + 20 / n, inside = t0 >= 8 && t1 <= 9, clear = t1 < 7.9 || t0 > 9.1 || (t0 < 7.8 && t1 > 8);
      if (inside) assert.ok(A.mn[c] !== A.mn[c]); else if (clear) assert.equal(A.mn[c], 1, `column ${c}`);
    }
  }
});

test('points that ended stay in place, after them the history stands', () => {
  const p = new ViewPts(); for (let i = 0; i < 20; i++) p.add((2 + i / 10) * SPS, 1, 1, 1, 1, 1, 1);
  const A = cols(10); p.draw(0, 10, 10, A, cols(10), cols(10), true);
  assert.deepEqual([...A.mn], [-9, -9, 1, -9, -9, -9, -9, -9, -9, -9]);
});

test('points farther apart than the columns: one line through them, over the edges of the window, no other value', () => {
  const p = new ViewPts(1000, 40000), y = i => (i % 2 ? 3 : 1); for (let i = 0; i < 50; i++) p.add(i * 40000, y(i), y(i), 5, 5, y(i), y(i));   // 10 a second
  const n = 200, at = t => { const i = Math.floor(t * 10), f = t * 10 - i; return y(i) + (y(i + 1) - y(i)) * f; };
  for (const [t0, w] of [[2.0304, 0.001], [2.05, 0.02], [2.05, 0.3], [2.0001, 1]]) {
    const A = cols(n), V = cols(n); p.draw(t0, t0 + w, n, A, V, cols(n), false, 40000);
    for (let c = 0; c < n; c++) { const t = t0 + (c + 0.5) * w / n; assert.ok(A.mn[c] === A.mn[c], `${w} s, column ${c} empty`); assert.ok(Math.abs(A.mn[c] - at(t)) <= 20 * w / n + 1e-5, `${w} s, column ${c}: ${A.mn[c]} for ${at(t)}`); assert.equal(V.mx[c], 5); }
  }
});
test('the newest point goes on until the next one, a hole of two points stays empty', () => {
  const p = new ViewPts(1000, 40000); for (const i of [0, 1, 2, 6, 7]) p.add(i * 40000, i, i, i, i, i, i);
  const A = cols(10); p.draw(0.75, 0.85, 10, A, cols(10), cols(10), false, 40000); assert.ok(A.mn.every(x => x === 7));
  const C = cols(10); C.mn.fill(1); p.draw(0.75, 0.85, 10, null, A, C, false, 40000); assert.ok(C.mn.every(x => x === 7));
  const D = cols(10); p.draw(0.75, 0.85, 10, null, D, null, false, 40000); assert.deepEqual([...D.mn], [...A.mn], 'a trace left out changes no other');
  const B = cols(10); p.draw(0.35, 0.45, 10, B, cols(10), cols(10), false, 40000); assert.ok(B.mn.every(x => x !== x));
});
