import assert from 'node:assert/strict'; import test from 'node:test';
import { axisInside, axisMove, axisZoom, sideK, fitScale, inside, isDrag, scaleSpan, wheelK, ZOOM_MIN, zoomAbout, fadeAt, strength, topShare } from '../src/state/plotmath.ts';
const near = (a, b, e = 1e-9) => assert.ok(Math.abs(a - b) <= e, `${a} is not ${b}`);
const line = (n, f) => { const mn = new Float64Array(n), mx = new Float64Array(n); for (let i = 0; i < n; i++) { const [a, b] = f(i); mn[i] = a; mx[i] = b; } return { mn, mx }; };
test('zoom: the time under the pointer stays, also at the shortest and the longest window', () => {
  for (const f of [0, 0.2, 0.73, 1]) for (const [k, min, max] of [[wheelK(-1), 0, 100], [wheelK(1), 0, 100], [0.8, 1.95, 100], [1.25, 0, 2.1]]) {
    const [a, b] = zoomAbout(5, 2, f, k, min, max); near(a + f * (b - a), 5 + 2 * f); near(b - a, Math.min(max, Math.max(min, 2 * k)));
  }
  assert.equal(ZOOM_MIN, 20 / 400000); assert.deepEqual(inside(-1, 1, 0, 10), [0, 2]); assert.deepEqual(inside(9, 11, 0, 10), [8, 10]); assert.deepEqual(inside(-5, 50, 0, 10), [0, 10]);
  assert.ok(isDrag(3, 2)); assert.ok(!isDrag(2, 2));
});
test('scale: one narrow peak does not set it, a wide one does', () => {
  const base = i => [1e-4, 2e-4], with_ = w => line(1600, i => (i >= 700 && i < 700 + w ? [1e-4, 0.014] : base(i)));
  assert.deepEqual(scaleSpan(with_(1)), [1e-4, 2e-4]); assert.deepEqual(scaleSpan(with_(9)), [1e-4, 2e-4]);
  assert.deepEqual(scaleSpan(with_(10)), [1e-4, 0.014]); assert.deepEqual(scaleSpan(with_(1), undefined, true), [1e-4, 0.014]);
});
test('scale: steps between states stay whole beside a start peak of 3 A', () => {
  const c = line(1600, i => (i === 300 ? [0.01, 3] : i < 800 ? [0.0099, 0.0101] : [0.00017, 0.00018]));
  assert.deepEqual(scaleSpan(c), [0.00017, 0.0101]);
});
test('scale: a short dip of the voltage is left out too', () => { assert.deepEqual(scaleSpan(line(1000, i => (i === 5 ? [3.3, 4] : [3.99, 4]))), [3.99, 4]); });
// 12-27 17:25, owner: equal pulses far apart were cut off with a mark on each one. They are the signal: shown whole.
test('scale: a train of pulses sets it, also far apart; one or two single ones do not', () => {
  assert.equal(scaleSpan(line(1600, i => (i % 6 ? [0.01, 0.011] : [0.01, 0.18])))[1], 0.18);
  assert.equal(scaleSpan(line(1600, i => (i % 40 ? [0.0001, 0.0002] : [0.0001, 0.014])))[1], 0.014);
  assert.equal(scaleSpan(line(1600, i => (i === 400 || i === 900 ? [0.0001, 0.014] : [0.0001, 0.0002])))[1], 0.0002);
});
test('scale: zoomed in, one sample many pixels wide counts; columns without a sample do not hide it', () => {
  const c = line(1600, i => (i % 40 ? [NaN, NaN] : i === 800 ? [0.014, 0.014] : [0.0001, 0.0001]));
  assert.deepEqual(scaleSpan(c), [0.0001, 0.014]);
});
test('scale: small peaks stay in, no data is said, margins', () => {
  assert.deepEqual(scaleSpan(line(1600, i => (i === 9 ? [0, 1.3] : [0, 1]))), [0, 1.3]);
  assert.equal(isFinite(scaleSpan(line(1600, () => [NaN, NaN]))[0]), false);
  assert.deepEqual(fitScale(Infinity, -Infinity, [0, 3]), [0, 3]); const [a, b] = fitScale(0, 1, [0, 3]); near(a, -0.1); near(b, 1.4);
});

test('axis: the wheel keeps the value under the pointer, a drag moves all, both on a log axis too', () => {
  for (const up of [0, 0.3, 1]) { const [a, b] = axisZoom([2, 6], up, 0.8); near(a + up * (b - a), 2 + up * 4); near(b - a, 3.2); }
  const m = axisMove([2, 6], 0.25); near(m[0], 1); near(m[1], 5);
  const l = axisZoom([1e-6, 1e-2], 0.5, 0.5, true); near(Math.log10(l[0]), -5); near(Math.log10(l[1]), -3); near(Math.log10(axisMove([1e-6, 1e-2], 0.25, true)[0]), -7);
  const s = axisZoom([1, 1 + 1e-8], 0.5, 0.8); near(s[1] - s[0], 1e-8, 1e-12); assert.deepEqual(axisZoom([0.01, 0.02], 0.5, 0.1, true), [0.01, 0.02]);
});

test('axis: no scale under -20 mA; a move stops there and keeps its length, a zoom is cut', () => {
  assert.deepEqual(axisInside('I', [-0.5, 1]), [-0.02, 1]); const m = axisInside('I', [-0.3, 0.7], true); near(m[0], -0.02); near(m[1], 0.98);
  const n = axisInside('I', [-0.01, 0.02], true); near(n[0], -0.01); near(n[1], 0.02); assert.deepEqual(axisInside('I', [-3, -1]), [-0.02, 5]);
  assert.ok(sideK(60) < 1 && sideK(-60) > 1 && sideK(0) === 1); near(sideK(50) * sideK(-50), 1);
});

test('intensity: only zoomed out, by the time spent', () => {
  const px = f => Float64Array.from({ length: 1000 }, (_, i) => f(i)), top = px(() => 0);
  const all = (f, v) => assert.ok(f.fade.every(x => x === v));
  all(fadeAt(top, px(() => 80), 1000), 1); // every column hides a pulse
  assert.equal(fadeAt(top, px(i => (i % 20 ? 2 : 80)), 1000), null);
  for (const d of [1.2, 1.5, 1.75, 2, 2.5, 3]) all(fadeAt(top, px(i => (Math.floor((i + 1) / d) > Math.floor(i / d) ? 80 : 2)), 1000), 1); // a pulse in every other column too
  const part = fadeAt(top, px(i => (i > 400 && i < 600 && i % 2 ? 80 : i % 20 ? 2 : 80)), 1000); assert.equal(part.fade[500], 1); assert.equal(part.fade[200], 0); // a burst by itself // only the edges are tall
  const noise = px(i => 30 + i * 7919 % 60); // a few samples a column: the line itself, nothing spread over its neighbours (owner 12-28)
  for (const per of [1, 3, 10]) assert.equal(fadeAt(top, noise, 1000, per), null);
  const mid = fadeAt(top, noise, 1000, 21); assert.ok(mid.fade[500] > 0.4 && mid.fade[500] < 0.6); assert.deepEqual(fadeAt(top, noise, 1000, 32), fadeAt(top, noise, 1000)); // from 200 ms on as before
  near(topShare(0.01, 0.21, 0.02), 0.05); assert.equal(topShare(1, 1, 1), 0.5);
  assert.equal(strength(0.95, 1), 1); assert.equal(strength(0.5, 1), 1);
  const a = strength(0.02, 1), b = strength(0.1, 1), c = strength(0.3, 1);
  assert.ok(a > 0.15 && a < b && b < c && c < 1); assert.equal(strength(0.02, 0), 1);
});
