// The auto scale while zooming, following and standing still (owner 12-27 17:40).
import test from 'node:test';
import assert from 'node:assert/strict';
import { AutoScale, BACK } from '../src/state/autoscale.ts';
import { fitScale, leastHeight } from '../src/state/plotmath.ts';
let seed = 11; const rnd = () => (seed = seed * 16807 % 2147483647) / 2147483647;
const size = r => r[1] - r[0], LOW = [0];
/** A signal: level with noise, pulses of several heights and periods, and one lone spike. */
const signal = t => { let v = 4e-6; for (const [p, l, a] of [[0.25, 0.0063, 2.2e-3], [1, 0.01, 0.118], [7, 0.2, 0.03]]) if (t % p < l) v = Math.max(v, a); return t > 31 && t < 31.0004 ? 2.8 : v; };
const DT = 2e-4, N = 60 / DT, S = Float64Array.from({ length: N }, (_, i) => signal(i * DT) + (rnd() - 0.5) * 2e-6);
const span = (a, b) => { let lo = Infinity, hi = -Infinity; for (let i = Math.max(0, Math.floor(a / DT)); i <= Math.min(N - 1, Math.ceil(b / DT)); i++) { if (S[i] < lo) lo = S[i]; if (S[i] > hi) hi = S[i]; } return [lo, hi]; };
const want = d => fitScale(d[0], d[1], [0, 3], leastHeight('I', d[0], d[1], LOW, 1), false);

test('standing still: a longer view never gives a smaller scale, a shorter one never a larger one', () => {
  for (let k = 0; k < 60; k++) {
    const c = 5 + rnd() * 50, f = rnd(), q = new AutoScale(); let w = 2, was = null;
    for (let i = 0; i < 120; i++) {
      const out = i % 40 >= 20; const w1 = Math.min(50, Math.max(1e-3, w * (out ? 1.25 : 0.8))), d = span(c - f * w1, c + (1 - f) * w1), s = q.step(d, want(d), w1, false);
      assert.ok(s[0] <= d[0] && s[1] >= d[1], 'data cut off');
      if (was) { if (w1 > w) assert.ok(size(s) >= size(was) * (1 - 1e-9), `out ${w} to ${w1}: smaller`); if (w1 < w) assert.ok(size(s) <= size(was) * (1 + 1e-9), `in ${w} to ${w1}: larger`); }
      was = s; w = w1;
    }
  }
});
test('following pulses once a second in any window: the scale is set once and stays', () => {
  for (const w of [0.05, 0.2, 2, 10]) {
    const q = new AutoScale(); let n = 0, was = null;
    for (let t = 12; t < 29; t += 1 / 30) { const b = Math.max(w, BACK), d = span(t - b, t), s = q.step(d, want(d), w, true); if (was && (s[0] !== was[0] || s[1] !== was[1])) n++; was = s; }
    assert.ok(n <= 1, `${w} s: ${n} changes in 17 s`);
  }
});
test('a load that ends: the scale follows once, 5 s later', () => {
  const q = new AutoScale(), at = t => (t < 10 ? 0.1 : 1e-5); let n = 0, was = null, when = 0;
  for (let t = 6; t < 25; t += 1 / 30) { const d = [0, at(t - BACK)], s = q.step(d, want(d), 2, true); if (was && s[1] !== was[1]) { n++; when = t; } was = s; }
  assert.equal(n, 1); assert.ok(Math.abs(when - 15) < 0.1);
});
test('small changes do not move it, something past it does at once', () => {
  const q = new AutoScale(), a = q.step([0, 1], want([0, 1]), 2, false);
  for (const v of [0.95, 0.8, 0.7, 1.05]) assert.deepEqual(q.step([0, v], want([0, v]), 1.9, false), a);
  assert.ok(q.step([0, 3], want([0, 3]), 1.9, false)[1] > 3);
  assert.ok(q.step([0, 0.1], want([0, 0.1]), 1, false)[1] < 0.2);
});
