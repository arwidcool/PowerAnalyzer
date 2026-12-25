// Charge and energy units (state/unitconv.ts): C and J, or Ah and Wh.
import test from 'node:test';
import assert from 'node:assert/strict';
import { chargeIn, energyIn } from '../src/state/unitconv.ts';

const near = (a, b) => assert.ok(Math.abs(a - b) <= 1e-12 * Math.max(1, Math.abs(b)), `${a} != ${b}`);

test('C and J pass the value through', () => {
  assert.deepEqual(chargeIn(7.2, false), [7.2, 'C']);
  assert.deepEqual(energyIn(25, false), [25, 'J']);
});
test('Ah and Wh divide by 3600', () => {
  const [q, qu] = chargeIn(3600, true); near(q, 1); assert.equal(qu, 'Ah');
  const [e, eu] = energyIn(1800, true); near(e, 0.5); assert.equal(eu, 'Wh');
  near(chargeIn(7.854e-3, true)[0], 7.854e-3 / 3600);
});
test('zero and negative values convert too', () => {
  assert.deepEqual(chargeIn(0, true), [0, 'Ah']);
  near(chargeIn(-36, true)[0], -0.01);
});

import { plotNeed, dragPair, sizeOf, SIZE_W } from '../src/state/trackh.ts';

test('track heights: fit when there is room, scroll when not', () => {
  const fit = plotNeed(600, 100, [1.6, 1, 1], 80);
  near(fit.height, 600); near(fit.ppw, 500 / 3.6);
  const scroll = plotNeed(300, 100, [1.6, 1, 1], 80);          // 200 px for 3.6 weight: the 1.0 tracks would get 55 px
  near(scroll.ppw, 80); near(scroll.height, 100 + 80 * 3.6);
  assert.ok(scroll.height > 300);
});
test('dragging a line moves height between two tracks, neither below the minimum', () => {
  const [a, b] = dragPair(1, 1, 40, 200, 80);
  near(a, 1.2); near(b, 0.8);
  const [c, d] = dragPair(1, 1, 500, 200, 80);                  // far past the end: the lower one stops at min / ppw
  near(d, 0.4); near(c, 1.6);
  const [e, f] = dragPair(1, 1, -500, 200, 80);
  near(e, 0.4); near(f, 1.6);
});
test('size letters', () => {
  assert.equal(sizeOf(SIZE_W.S), 'S'); assert.equal(sizeOf(SIZE_W.L), 'L'); assert.equal(sizeOf(1.234), null);
});
