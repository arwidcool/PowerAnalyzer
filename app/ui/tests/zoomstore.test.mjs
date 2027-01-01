// Hard rule (owner 12-25): whatever rate is shown, zooming never brings a lower one, not for a moment, on a busy PC too.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { ZoomStore } from '../src/state/zoomstore.ts';
import { drawn } from '../src/state/drawn.ts';
const SPS = 400_000, RATES = [400_000, 100_000, 10_000, 1000, 100, 10], N = 1800;
const bins = q => { const b0 = Math.floor(q.t0 * SPS / q.per), n = Math.floor(q.t1 * SPS / q.per) - b0 + 1; return { b0, n, per: q.per, y: new Float64Array(0), g: new Uint8Array(0), from: q.t0 }; };
const view = (d, t0, w, step = 400) => ({ id: 1, t0, t1: t0 + w, n: N, rate: d.rate, avg: d.avg, raw: d.raw, step });
const deep = view(drawn(0.0025, N, SPS, 1), 50, 0.0025, 40);

for (const how of ['late', 'failed']) test(`a read that came ${how} is asked again until it is answered`, () => {
  const s = new ZoomStore(); let t = 0;
  for (let k = 0; k < 20; k++) { const q = s.want(deep, t, 100); assert.ok(q, `ask ${k}`); assert.equal(s.want(deep, t, 100), null, 'not twice at once'); s.answer(q, 1, how, null, t); assert.equal(s.pick(deep).enough, false); t += 600; }
  const q = s.want(deep, t, 100); s.answer(q, 1, 'read', bins(q), t);
  assert.equal(s.pick(deep).layer.bins.per, 1); assert.ok(s.pick(deep).enough);
});
test('the late answer of an older view never stops the newer one', () => {
  const s = new ZoomStore(), a = s.want(deep, 0, 100), other = { ...deep, t0: 50.0004, t1: 50.0015 }, b = s.want(other, 0, 100);
  s.answer(a, 1, 'late', null, 0); assert.ok(s.busy()); assert.equal(s.want(other, 0, 100), null);
  s.answer(b, 1, 'read', bins(b), 0); assert.ok(s.pick(other).enough); assert.equal(s.busy(), false);
});
test('until the samples are there the finest points stay, never coarser ones', () => {
  const s = new ZoomStore(), wide = { ...deep, t0: 49.9, t1: 50.1 }, q = { key: 'x', t0: 49.8, t1: 50.2, per: 14, rate: 20_000, avg: 2, raw: true };
  s.answer(q, 1, 'read', bins(q), 0);
  const p = s.pick(deep); assert.equal(p.enough, false); assert.equal(p.layer.bins.per, 14);
  const r = s.want(deep, 0, 100); s.answer(r, 1, 'read', bins(r), 0);
  assert.equal(s.pick(deep).layer.bins.per, 1); assert.equal(s.pick(wide).layer.bins.per, 14, 'zoomed out again: still there');
});
test('every rate, zoomed down to 1 ms at any age: no point drawn is wider than the picked rate or a third of a column', () => {
  for (const rate of RATES) for (const step of [40, 400, 4000]) {
    const s = new ZoomStore();
    for (let w = 1.8; w >= 0.001; w *= 0.8) {
      const d = drawn(w, N, rate, 1), v = view(d, 50 - w / 2, w, step), col = w * SPS / N; let p = s.pick(v);
      if (!p.enough) { const q = s.want(v, 0, 100); s.answer(q, 1, 'read', bins(q), 0); p = s.pick(v); }
      assert.ok(p.enough, `${rate} SPS, ${w} s`);
      const drawnStep = Math.max(p.layer ? p.layer.bins.per : step, 1);
      assert.ok(drawnStep <= Math.max(SPS / rate, 1) || drawnStep <= Math.max(1, col / 1.5), `${rate} SPS, ${w} s: ${drawnStep} samples a point`);
      assert.ok(SPS / d.rate <= SPS / rate || SPS / d.rate <= col, 'never a lower rate');
    }
  }
});
test('what was read ahead serves every zoom there without another read', () => {
  const s = new ZoomStore(), q = s.around(1, 50, 100); assert.ok(q && q.per === 1); assert.equal(s.around(1, 50, 100), null); s.answer(q, 1, 'read', bins(q), 0);
  for (let w = 0.4; w > 0.001; w /= 1.5) assert.ok(s.pick(view(drawn(w, N, SPS, 1), 50 - w / 2, w, 40)).enough);
  assert.equal(s.around(1, 50.1, 100), null);
});
test('samples read ahead never stand in for a picked rate, not for a moment', () => {
  const s = new ZoomStore(), q = s.around(1, 50, 100); s.answer(q, 1, 'read', bins(q), 0);
  for (const rate of RATES.slice(1)) assert.equal(s.pick(view(drawn(0.02, N, rate, 1), 50, 0.02, 400_000)).layer, null, `${rate}`);
});
test('gone samples are asked for once', () => {
  const s = new ZoomStore(), q = s.want(deep, 0, 100); s.answer(q, 1, 'gone', null, 0); assert.equal(s.want(deep, 1e6, 100), null); assert.ok(s.isGone(deep));
});
test('a view that begins before the first sample is read once, not without end', () => {
  const s = new ZoomStore(), v = { id: 1, t0: -500, t1: 22, n: 800, rate: 10_000, avg: 1, raw: false, step: Infinity }, q = s.want(v, 0, 22);
  assert.ok(q); s.answer(q, 1, 'read', bins(q), 0);
  assert.ok(s.pick(v).enough, 'its samples are there'); assert.equal(s.want(v, 1000, 22), null, 'the whole history was read again and again');
});
