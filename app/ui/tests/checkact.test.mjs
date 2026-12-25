import test from 'node:test';
import assert from 'node:assert/strict';
import { decide, failed, fresh, spanFor, NONE, SAVE_MAX } from '../src/state/checkact.ts';
const peak = { id: 1, kind: 'peak', limit: 1 }, mean = { id: 2, kind: 'mean', limit: 1 }, vmin = { id: 3, kind: 'vmin', limit: 3 };
/** A made-up device: spikes at the given times, 2 A; a mean of `m`; the voltage up from `up`. */
const dev = (spikes, { m = 0, up = -1, lost = 0 } = {}) => (t0, t1) => ({ data: true, lost, peak: spikes.some(t => t > t0 && t <= t1) ? 2 : 0.5, mean: m, vmin: t0 < up ? 0 : 3.3, charge: 0, sleep: NaN, pulses: [] });
/** Looks every 0.2 s to `end`; `out(t)`: the output. What was done, with its time. */
function run(end, list, acts, meas, out = () => true, win = 2) {
  let s = fresh(0); const log = [];
  for (let k = 0; k <= end * 5; k++) { const now = k / 5; const r = decide(s, now, win, { ...NONE, ...acts }, out(now), x => failed(list, x, now, win, meas)); s = r.s; for (const a of r.todo) log.push([a, now]); }
  return log;
}
test('all off: nothing is done', () => assert.deepEqual(run(10, [peak], {}, dev([1, 2, 3])), []));
test('one fail acts once, again only after a clean window', () => {
  assert.deepEqual(run(12, [peak], { sound: true }, dev([1.05, 2.5, 4, 9.05])), [['sound', 1.2], ['sound', 9.2]]);
});
test('a spike between two looks is seen with a window shorter than the looks', () => {
  assert.deepEqual(run(3, [peak], { sound: true }, dev([1.01]), undefined, 0.05).map(x => x[0]), ['sound']);
});
test('output off: once for each fail, and again when the output is turned back on into a fault', () => {
  let on = true; const log = []; let s = fresh(0); const meas = dev([1.05, 5.05]);
  for (let k = 0; k <= 50; k++) { const now = k / 5; if (now === 3) on = true; const r = decide(s, now, 2, { ...NONE, off: true }, on, x => failed([peak], x, now, 2, meas)); s = r.s; if (r.todo.includes('off')) { log.push(now); on = false; } if (now === 4) on = true; }
  assert.deepEqual(log, [1.2, 5.2]);
});
test('output off: nothing is judged, the voltage has time to come up', () => {
  assert.deepEqual(run(3, [vmin], { sound: true }, dev([], { up: 99 }), () => false), []);
  assert.deepEqual(run(6, [vmin], { sound: true }, dev([], { up: 3.3 }), t => t >= 3), []);
  assert.deepEqual(run(6, [vmin], { sound: true }, dev([], { up: 4.5 }), t => t >= 3), [['sound', 3.6]]);
});
test('a mean waits for its whole window', () => {
  assert.equal(spanFor('mean', fresh(0), 1.9, 2), null); assert.deepEqual(spanFor('mean', fresh(0), 2, 2), [0, 2]);
  assert.deepEqual(run(3, [mean], { stop: true }, dev([], { m: 5 })), [['stop', 2]]);
});
test('lost samples: a mean does nothing, a peak over its limit still does', () => {
  assert.deepEqual(run(5, [mean], { off: true }, dev([], { m: 5, lost: 3 })), []);
  assert.equal(run(5, [peak], { sound: true }, dev([1.05], { lost: 3 })).length, 1);
});
test('saves: 30 s apart, then it stops', () => {
  const spikes = Array.from({ length: 200 }, (_, i) => i * 5 + 1.05), l = run(900, [peak], { save: true }, dev(spikes), undefined, 1).map(x => x[1]);
  assert.equal(l.length, SAVE_MAX); for (let i = 1; i < l.length; i++) assert.ok(l[i] - l[i - 1] >= 30);
});
test('a new link starts over', () => { const r = decide({ ...fresh(100), failing: true }, 1, 2, NONE, true, () => []); assert.equal(r.s.since, 1); assert.equal(r.s.failing, false); });
