import test from 'node:test';
import assert from 'node:assert/strict';
import { Glide, between } from '../src/state/glide.ts';
const near = (a, b, e = 1e-9) => assert.ok(Math.abs(a - b) <= e * Math.max(1, Math.abs(b)), `${a} ${b}`);

test('the scale glides: every frame a small step, there in under 0.7 s, exactly', () => {
  const g = new Glide(), a = [0, 0.16], b = [-1e-6, 6e-6]; let t = 0, was = g.step(a, t, 2), worst = 0, end = 0;
  for (t = 1 / 60; t < 1.5; t += 1 / 60) { const s = g.step(b, t, 2); worst = Math.max(worst, (was[1] - was[0]) / (s[1] - s[0])); was = s; if (!g.moving && !end) end = t; }
  assert.deepEqual(was, b); assert.ok(end < 0.7, `${end} s`); assert.ok(worst < 2.3, `one frame ${worst} times: 23,000 times in all`);
});
test('it never overshoots and one value stands still', () => {
  const a = [0, 10], b = [4, 5]; for (let f = 0, w = 10; f <= 1; f += 0.05) { const s = between(a, b, f); assert.ok(s[0] >= -1e-9 && s[1] <= 10 + 1e-9 && s[1] - s[0] <= w + 1e-9); w = s[1] - s[0]; const fix = 40 / 9; near((fix - s[0]) / (s[1] - s[0]), 4 / 9, 1e-6); }
  assert.deepEqual(between([1, 2], [3, 4], 0.5), [2, 3]);
});
test('while the time is zoomed it does not get smaller, after it rests it does; larger comes at once', () => {
  const g = new Glide(); let t = 0, w = 2; g.step([0, 0.1], t, w);
  for (let i = 0; i < 40; i++) { t += 1 / 60; if (i % 4 === 0) w *= 0.8; const s = g.step(i % 6 < 3 ? [0, 1e-3] : [0, 0.1], t, w); near(s[1], 0.1); assert.ok(g.moving || i % 6 >= 3); }
  let s; for (let i = 0; i < 90; i++) { t += 1 / 60; s = g.step([0, 1e-3], t, w); } assert.deepEqual(s, [0, 1e-3]);
  t += 1 / 60; s = g.step([0, 0.5], t, w * 2); assert.ok(s[1] > 1e-3);
});
test('typed limits are there at once, a plot that stood still glides too', () => {
  const g = new Glide(); g.step([0, 1], 0, 2); assert.deepEqual(g.step([0, 5], 0.1, 2, true), [0, 5]);
  const s = g.step([0, 1], 9, 2); assert.ok(s[1] > 1 && s[1] < 5);
});
