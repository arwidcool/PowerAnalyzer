import { test } from 'node:test';
import assert from 'node:assert/strict';
import { findPulses, groupPulses, groupNames, rename } from '../src/state/pulses.ts';
import { whatIfMean } from '../src/state/budget.ts';

const SPS = 400000, DUR = 1e-4, N = 40; // rows of 100 us, 40 raw samples each
/** The demo signal without noise (link/demo.ts), `secs` seconds from t = 0. */
function demo(secs, lose = []) {
  const n = Math.round(secs / DUR);
  const r = { n, t: new Float64Array(n), a: new Float64Array(n), amax: new Float64Array(n), cnt: new Float64Array(n), gap: new Float64Array(n) };
  for (let i = 0; i < n; i++) {
    let sum = 0, max = 0, c = 0, g = 0;
    for (let k = 0; k < N; k++) {
      const s = i * N + k, inS = s % SPS, inQ = s % (SPS / 4);
      if (lose.some(([a, b]) => s >= a * SPS && s < b * SPS)) { g++; continue; }
      let a = 4.2e-6;
      if (inQ >= 8000 && inQ < 9800) a = 2.1e-3;
      if (inQ >= 9800 && inQ < 10480) a = 0.35e-3;
      if (inS >= 248000 && inS < 249280) a = inS < 248120 ? 107e-3 : 42e-3;
      if (inS >= 249280 && inS < 251680) a = 18.5e-3;
      if (inS >= 251680 && inS < 252000) a = 5.5e-3;
      sum += a; c++; if (a > max) max = a;
    }
    r.t[i] = i * DUR; r.a[i] = c ? sum / c : NaN; r.amax[i] = c ? max : NaN; r.cnt[i] = c; r.gap[i] = g;
  }
  return r;
}
const close = (a, b, k = 0.005) => assert.ok(Math.abs(a - b) <= Math.abs(b) * k, `${a} is not ${b}`);
const run = (secs, lose) => { const r = demo(secs, lose); const f = findPulses(r, 0, r.n, { level: 100e-6, rowDur: DUR, sps: SPS }); return { f, g: groupPulses(f, DUR) }; };

test('demo model, 20 s: two pulse types, by hand', () => {
  const { f, g } = run(20);
  assert.equal(g.groups.length, 2);
  const [radio, sensor] = g.groups;
  assert.equal(radio.count, 20); assert.equal(sensor.count, 80);
  close(radio.every, 1); close(sensor.every, 0.25);
  close(radio.len, 0.010); close(sensor.len, 0.0062);
  close(radio.peak, 0.107, 0.001); close(sensor.peak, 2.1e-3);
  // radio: 0.3 ms at 107 mA, 2.9 ms at 42 mA, 6 ms at 18.5 mA, 0.8 ms at 5.5 mA
  close(radio.qEach, 0.3e-3 * 0.107 + 2.9e-3 * 0.042 + 6e-3 * 0.0185 + 0.8e-3 * 0.0055);
  // sensor: 4.5 ms at 2.1 mA, 1.7 ms at 0.35 mA
  close(sensor.qEach, 4.5e-3 * 2.1e-3 + 1.7e-3 * 0.35e-3);
  close(g.rest.q / g.rest.t, 4.2e-6, 0.01);
  close(g.groups.reduce((n, x) => n + x.qTotal, 0) + g.rest.q, f.q, 1e-9);
  assert.equal(g.cut.count, 0);
});

test('a pulse cut by the span edge is its own row, not sleep', () => {
  const r = demo(2);
  const f = findPulses(r, Math.round(0.625 / DUR), r.n, { level: 100e-6, rowDur: DUR, sps: SPS });
  const g = groupPulses(f, DUR);
  assert.equal(g.cut.count, 1);
  assert.equal(g.groups.find(x => x.peak > 0.05).count, 1);
  close(g.rest.q / g.rest.t, 4.2e-6, 0.01);
});

test('lost samples are counted in the pulse and the span', () => {
  const { f, g } = run(3, [[1.621, 1.622]]);
  assert.equal(f.lost, 400);
  assert.equal(g.groups.reduce((n, x) => n + x.lost, 0), 400);
});

test('a pulse next to lost samples is marked', () => {
  const { f, g } = run(3, [[1.620, 1.6225]]);
  assert.equal(f.lost, 1000);
  assert.equal(g.groups.reduce((n, x) => n + x.lost, 0), 1000);
});

test('names follow the shape', () => {
  const { g } = run(4);
  let saved = rename([], g.groups[0], 'Radio');
  assert.deepEqual(groupNames(g.groups, saved), ['Radio', 'Pulse 2']);
  saved = rename(saved, g.groups[1], 'Sensor');
  assert.deepEqual(groupNames([...g.groups].reverse(), saved), ['Sensor', 'Radio']);
  assert.deepEqual(groupNames(g.groups, rename(saved, g.groups[0], '')), ['Pulse 1', 'Sensor']);
});

test('what if: screen 60 by hand', () => {
  const radio = { q: 269.3e-6, len: 0.010 }, sensor = { q: 10.05e-6, len: 0.0062 };
  const measured = whatIfMean([{ ...radio, every: 1 }, { ...sensor, every: 0.25 }], 4.2e-6);
  close(measured, 313.5e-6, 0.002);
  const then = whatIfMean([{ ...radio, every: 2 }, { ...sensor, every: 0.25 }], 4.2e-6);
  close(then, 178.9e-6, 0.002);
  assert.ok(Number.isNaN(whatIfMean([{ ...radio, every: 0 }], 1e-6)));
  assert.ok(Number.isNaN(whatIfMean([{ ...radio, every: 0.001 }], 1e-6)));
});
