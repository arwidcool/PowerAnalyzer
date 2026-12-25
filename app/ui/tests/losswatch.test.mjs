import test from 'node:test';
import assert from 'node:assert/strict';
import { LossWatch, HOLD_MS, LossLog, PauseWatch } from '../src/state/losswatch.ts';
test('first at once, then grouped, none left out', () => {
  const w = new LossWatch();
  assert.equal(w.add(0, 0), 0);
  assert.equal(w.add(412, 100), 412);
  assert.equal(w.add(500, 200), 0);
  assert.equal(w.add(900, 5000), 0);
  assert.equal(w.add(900, 100 + HOLD_MS), 488);
  assert.equal(w.add(900, 100 + 3 * HOLD_MS), 0);
});
test('a new link starts at zero', () => { const w = new LossWatch(); w.add(50, 0); assert.equal(w.add(0, 10), 0); assert.equal(w.add(7, 20), 7); });
test('a thread that stood still is told from a silent network', () => {
  const w = new PauseWatch(); w.tick(0); assert.equal(w.data(10), null); w.tick(20); assert.equal(w.data(30), null);
  const a = w.data(830); assert.equal(a.ms, 800); assert.equal(a.own, true); // no turn since 20
  for (let t = 840; t < 1640; t += 20) w.tick(t);
  const b = w.data(1640); assert.equal(b.ms, 810); assert.equal(b.own, false);
  w.tick(1660); assert.equal(w.data(1699), null);
});
test('each loss is a line with the longest pause before it', () => {
  const l = new LossLog(), now = 1e12;
  l.pause({ at: now - 9000, ms: 5000, own: true }); l.pause({ at: now - 200, ms: 812.4, own: true }); l.pause({ at: now - 100, ms: 70, own: false });
  assert.deepEqual(l.loss(20, 2048, now), { t: 20, more: false, text: '2,048 samples lost, browser paused 812 ms' });
  assert.deepEqual(l.loss(20.5, 2048, now + 500), { t: 20, more: true, text: '4,096 samples lost, browser paused 812 ms' });
  assert.deepEqual(l.loss(40, 1, now + 20000), { t: 40, more: false, text: '1 sample lost' });
  l.pause({ at: now + 30000, ms: 150, own: false });
  assert.equal(l.loss(50, 2048, now + 30100).text, '2,048 samples lost, no data for 150 ms');
  assert.equal(l.all.longest.ms, 5000); assert.equal(l.all.losses.reduce((s, x) => s + x.n, 0), 6145);
});
