import test from 'node:test';
import assert from 'node:assert/strict';
import { keepHits, overlayAxes, spread, toTrace } from '../src/state/trigmath.ts';
const h = (id, forced = false, size = 10) => ({ id, forced, file: { size } });
const ids = l => l.map(x => x.id);

test('the number kept: the oldest goes, one without a trigger before it, never the newest', () => {
  assert.deepEqual(ids(keepHits([h(1), h(2), h(3), h(4)], 3)), [2, 3, 4]);
  assert.deepEqual(ids(keepHits([h(1), h(2, true), h(3), h(4)], 3)), [1, 3, 4]);
  assert.deepEqual(ids(keepHits([h(1), h(2), h(3, true)], 2)), [2, 3]);
  assert.deepEqual(ids(keepHits([h(1), h(2), h(3), h(4)], 1)), [4]);
});
test('memory: goes down to the limit, one always stays', () => {
  assert.deepEqual(ids(keepHits([h(1, false, 60), h(2, false, 30), h(3, false, 30)], 10, 70)), [2, 3]);
  assert.deepEqual(ids(keepHits([h(1), h(2, false, 500)], 10, 100)), [2]);
});
test('overlay axes: times from the trigger, every sample in, gaps left out', () => {
  const tr = (mn, mx) => toTrace({ mn: Float64Array.from(mn), mx: Float64Array.from(mx) });
  const a = overlayAxes([{ t: 10, t0: 9.5, t1: 12, tr: tr([1, NaN], [2, NaN]) }, { t: 50, t0: 49, t1: 51, tr: tr([-1, 0], [0, 5]) }]);
  assert.deepEqual([a.x0, a.x1], [-1, 2]); assert.ok(a.y0 < -1 && a.y0 > -1.5 && a.y1 > 5 && a.y1 < 5.5);
  assert.equal(overlayAxes([{ t: 0, t0: 0, t1: 1, tr: tr([NaN], [NaN]) }]), null); assert.equal(overlayAxes([]), null);
});
test('range over the triggered captures only', () => {
  const x = (mean, forced = false) => ({ forced, mean, peak: mean * 2, charge: mean, vlow: NaN });
  const s = spread([x(1), x(3), x(100, true)]);
  assert.equal(s.n, 2); assert.deepEqual(s.mean, { lo: 1, mid: 2, hi: 3 }); assert.deepEqual(s.peak, { lo: 2, mid: 4, hi: 6 }); assert.equal(s.vlow, null);
});
