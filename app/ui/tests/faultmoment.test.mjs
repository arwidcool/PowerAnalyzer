import test from 'node:test';
import assert from 'node:assert/strict';
import { faultMoment } from '../src/state/faultmoment.ts';
// rows every 1 ms, voltage and current as functions of the row number
const rows = (n, v, a = () => 0.001, cnt = () => 40) => {
  const g = f => Array.from({ length: n }, (_, i) => f(i));
  return { n, t: g(i => 10 + i / 1000), vmin: g(v), vmax: g(v), amax: g(a), cnt: g(cnt) };
};
test('over-voltage: rises to 3.62 V, falls at row 700', () => {
  const v = i => (i < 695 ? 3.3 : i < 700 ? 3.3 + (i - 694) * 0.064 : i < 702 ? 1 : 0.0004);
  const m = faultMoment(rows(1000, v));
  assert.equal(m.t, 10.7); assert.ok(Math.abs(m.volts - 3.62) < 1e-9);
});
test('current: the spike before the cut is the value, an older one is not', () => {
  const m = faultMoment(rows(1000, i => (i < 500 ? 5 : 0), i => (i === 495 ? 0.515 : i === 100 ? 2 : i < 500 ? 0.01 : 0)));
  assert.equal(m.t, 10.5); assert.equal(m.amps, 0.515); assert.equal(m.volts, 5);
});
test('the last of two cuts', () => { assert.equal(faultMoment(rows(1000, i => (i < 200 || (i > 400 && i < 800) ? 3.3 : 0))).t, 10.8); });
test('no cut in the rows is null, never a guess', () => {
  assert.equal(faultMoment(rows(1000, () => 3.3)), null);
  assert.equal(faultMoment(rows(1000, () => 0.0004)), null);
  assert.equal(faultMoment(rows(0, () => 0)), null);
  assert.equal(faultMoment(rows(1000, i => (i < 500 ? 0 : 3.3))), null, 'turned on, not off');
});
test('gap rows are skipped', () => {
  const m = faultMoment(rows(1000, i => (i >= 498 && i < 502 ? NaN : i < 500 ? 3.3 : 0), undefined, i => (i >= 498 && i < 502 ? 0 : 40)));
  assert.equal(m.t, 10.502);
});
test('no current measured during the fall (unit, 12-23): the voltage still counts', () => {
  const m = faultMoment(rows(1000, i => (i < 500 ? 3.0 : Math.max(0.08, 3.0 - (i - 500) * 0.12)), undefined, i => (i >= 500 && i < 760 ? 0 : 40)));
  assert.equal(m.t, 10.513); assert.equal(m.volts, 3); assert.equal(m.amps, 0.001);
});
