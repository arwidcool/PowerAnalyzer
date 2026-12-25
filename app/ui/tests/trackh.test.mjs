// Track heights in a small window: they shrink before the plot scrolls.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { floorPx, plotNeed, MIN_PX_DEFAULT, MIN_PX_MIN } from '../src/state/trackh.ts';

const W = [1.6, 1, 1], FIX = 104;
test('the default lowest track gives way until all fit, not below 40 px', () => {
  for (const [h, want, fits] of [[600, 80, true], [392, 80, true], [330, 62, true], [250, 40, true], [200, 40, false]]) {
    const m = floorPx(h, FIX, W, MIN_PX_DEFAULT), n = plotNeed(h, FIX, W, m);
    assert.equal(m, want, `${h}`); assert.equal(n.height <= h + 1e-9, fits, `${h}: ${n.height}`);
  }
  assert.equal(MIN_PX_MIN, 40);
});
test('a height that was typed stays, and the plot scrolls', () => {
  assert.equal(floorPx(250, FIX, W, 100), 100); assert.ok(plotNeed(250, FIX, W, 100).height > 250);
});
