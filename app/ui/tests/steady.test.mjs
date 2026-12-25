import test from 'node:test';
import assert from 'node:assert/strict';
import { steady } from '../src/state/steady.ts';
const run = (f, s = null, t0 = 0, t1 = 20) => { let n = 0; for (let t = t0; t < t1; t += 1 / 60) { const hi = f(t), k = steady(s, [0, hi], [-0.1 * hi, 1.25 * hi], t); if (s && (k.lo !== s.lo || k.hi !== s.hi)) n++; assert.ok(k.hi >= hi && k.lo <= 0, 'data cut off'); s = k; } return [s, n]; };

test('pulses once a second and noise do not move the scale', () => {
  const [, n] = run(t => (t % 1 < 0.2 ? 0.118 : 4e-6) * (1 + 0.01 * Math.sin(t * 971)));
  assert.ok(n <= 2, `${n} changes in 20 s`);
});
test('it grows at once and shrinks when the load is gone', () => {
  let [s] = run(() => 1); s = steady(s, [0, 2], [0, 2.5], 20.01); assert.equal(s.hi, 2.5);
  [s] = run(() => 0.1, s, 20.02, 30); assert.ok(s.hi < 0.2);
});
