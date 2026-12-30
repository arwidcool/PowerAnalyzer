import { test } from 'node:test';
import assert from 'node:assert/strict';
import { autoLevel, topOf, ownPulse, joinFor, findPulses, groupPulses, groupNames, rename } from '../src/state/pulses.ts';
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

const sig = (n, f) => { const r = { n, t: new Float64Array(n), amax: new Float64Array(n), a: new Float64Array(n), cnt: new Float64Array(n).fill(40), gap: new Float64Array(n) }; for (let i = 0; i < n; i++) { r.t[i] = i * 1e-4; r.a[i] = f(i); r.amax[i] = f(i) + (i * 7919 % 97) * 3e-9; } return r; };
const auto = r => { const level = autoLevel(r, 0, r.n), join = joinFor(r, 0, r.n, level, 1e-4), f = findPulses(r, 0, r.n, { level, rowDur: 1e-4, sps: SPS, join }); return { level, join, f, g: groupPulses(f, 1e-4) }; };
test('automatic level: pulses close together that never fall to 100 uA (owner 12-27, a sleeping device)', () => {
  const r = sig(20000, i => (i % 7 < 2 ? 0.065 : 0.004)), x = auto(r);
  assert.ok(x.level > 0.005 && x.level < 0.06, String(x.level)); assert.ok(x.join < 0.0005);
  assert.ok(x.f.pulses.length > 2800); assert.equal(x.g.groups.length, 1); assert.ok(Math.abs(x.g.groups[0].every - 7e-4) < 1e-6);
  assert.equal(findPulses(r, 0, r.n, { level: 100e-6, rowDur: 1e-4, sps: SPS }).pulses.length, 1); // what the fixed level gave
});
test('automatic level: a sleeping device with small and tall pulses gives both', () => {
  const x = auto(sig(100000, i => (i % 10000 < 20 ? 0.118 : i % 2500 < 30 ? 0.0022 : 4.2e-6)));
  assert.ok(x.level > 5e-6 && x.level < 0.002); assert.equal(x.g.groups.length, 2); assert.equal(x.join, 0.001);
});
test('automatic level: noise and a steady current are no pulses, a good level stays', () => {
  assert.equal(autoLevel(sig(50000, i => 4e-6 + (i * 7919 % 101) * 1e-8), 0, 50000), null);
  assert.equal(autoLevel(sig(50000, i => 0.01 + (i * 7919 % 101) * 4e-6), 0, 50000), null);
  assert.equal(autoLevel(sig(20000, i => (i % 7 < 2 ? 0.065 : 0.004)), 0, 20000, 0.03), 0.03);
});

/** Rows with the voltage and range, as the page has them. `u`, `g`: V and range of row i. Noise as measured, +-3 times. */
const unit = (n, f, u, g, seed = 1) => {
  let s = seed; const rnd = () => (s = (s * 16807) % 2147483647) / 2147483647, S = [1.3e-6, 56e-6, 3.5e-3];
  const r = { ...sig(n, () => 0), v: new Float64Array(n), range: new Int8Array(n) };
  for (let i = 0; i < n; i++) { const q = S[g(i)]; r.v[i] = u(i); r.range[i] = g(i); const [m, noisy] = f(i); r.a[i] = m + (noisy ? q * (rnd() - .5) * .5 : 0); r.amax[i] = r.a[i] + (noisy ? q * (2 + 2 * rnd()) : 0); }
  return r;
};
const found = r => { const top = topOf(r, 0, r.n, 1e-4), level = autoLevel(r, 0, r.n, undefined, top); return level === null ? [] : findPulses(r, 0, r.n, { level, rowDur: 1e-4, sps: SPS, top, own: ownPulse(r, 0, r.n, 1e-4), join: joinFor(r, 0, r.n, level, 1e-4, undefined, top) }).pulses; };
test('nothing connected: output off, on, at rest, off again (owner 12-27 22:03)', () => {
  // rows of 0.1 ms: off to 3 s, up in 50 ms, rest, from 6 s down in 0.1 s in HIGH, off
  const u = i => (i < 30000 ? 0 : i < 30500 ? (i - 30000) * 0.0209 : i < 60000 ? 10.45 : i < 61000 ? 10.45 - (i - 60000) * 0.01045 : 0);
  const g = i => (i >= 60000 && i < 61000 ? 2 : i >= 61000 && i < 61400 ? 1 : 0);
  const at = i => (i === 30001 ? [956e-6, true] : i === 61000 ? [2e-3, true] : [0, i >= 30000 && i < 61400]);
  assert.deepEqual(found(unit(70000, at, u, g)).map(p => p.t0), []);
});
test('a small pulse of a device in LOW, and one spike of a sample, still count', () => {
  const r = unit(50000, i => [i % 5000 < 50 ? 12e-6 : 1e-6, true], () => 3.3, () => 0);
  assert.equal(found(r).length, 10);
  const q = unit(50000, () => [4e-6, true], () => 3.3, () => 0); for (let i = 2500; i < 50000; i += 5000) q.amax[i] = 200e-6;
  assert.equal(found(q).length, 10);
  // The peak stays the highest sample, also in HIGH where the noise is large.
  const h = unit(20000, i => [i % 5000 < 50 ? 0.108 : 4e-6, true], () => 3.3, i => (i % 5000 < 50 ? 2 : 0));
  assert.ok(found(h).length && found(h).every(p => p.peak === Math.max(...h.amax.slice(p.i0, p.i1 + 1))));
});
test('noise that wanders is no pulse, whatever the level (owner 12-27 22:23)', () => {
  let x = 7; const rnd = () => (x = (x * 16807) % 2147483647) / 2147483647 - 0.5, n = 300000; let w = 0;
  const r = { ...unit(n, () => [0, false], i => (i < 50000 ? 0 : 10.45), () => 0), a: new Float64Array(n), amax: new Float64Array(n) };
  for (let i = 0; i < n; i++) { w = 0.9 * w + rnd() * 1.8; r.a[i] = i < 50000 ? 0 : w * 1e-6; r.amax[i] = r.a[i] + (i < 50000 ? 0 : 1e-6); }
  const top = topOf(r, 0, n, 1e-4); let rms = 0; for (let i = 50000; i < n; i++) rms += r.a[i] ** 2 / 250000;
  assert.ok(Math.sqrt(rms) > 1.1e-6); for (let i = 0; i < n; i++) assert.equal(top(i), 0);
  assert.deepEqual(found(r), []);
});
test('a pulse that ends in HIGH under its noise stays one', () => {
  const r = unit(20000, i => [i % 5000 < 30 ? 0.118 : i % 5000 < 100 ? 0.012 : 4e-6, true], () => 3.3, i => (i % 5000 < 100 ? 2 : 0));
  const p = found(r); assert.equal(p.length, 4); assert.ok(p.every(x => x.i1 - x.i0 > 90));
});
test('a device that charges up with the output counts', () => {
  const r = unit(20000, i => [i >= 5000 && i < 5500 ? 0.02 : 1e-6, true], i => (i < 5000 ? 0 : i < 5500 ? (i - 5000) * 0.0066 : 3.3), i => (i >= 5000 && i < 5500 ? 1 : 0));
  assert.equal(found(r).length, 1);
});
test('each range has its own noise: what is noise in one is a pulse in a finer one', () => {
  const small = [15e-6, 250e-6, 25e-3], rest = [1e-6, 100e-6, 20e-3];
  for (const g of [0, 1, 2]) {
    const go = x => found(unit(30000, i => [i % 5000 < 60 ? rest[g] + x : rest[g], true], () => 3.3, () => g)).length;
    assert.equal(go(small[g]), 6, `range ${g}`); if (g) assert.equal(go(small[g - 1]), 0, `range ${g}, noise`);
  }
});

test('a part under zero: shares stay 0 to 100 % of all charge moved, charges keep their sign', () => {
  const p = (t0, q) => ({ t0, t1: t0 + 0.001, i0: 0, i1: 0, len: 0.001, q, peak: 0.1, lost: 0, cut: false, group: -1 });
  const g = groupPulses({ pulses: [p(0, 2e-5), p(0.01, 2e-5)], q: 3.9e-5, t: 0.02, lost: 0, restQ: -1e-6, restT: 0.018 }, 1e-4);
  assert.equal(g.rest.q, -1e-6);
  assert.ok(Math.abs(g.groups[0].share - 40 / 41) < 1e-9, `${g.groups[0].share}`);
  assert.ok(Math.abs(g.rest.share - 1 / 41) < 1e-9, `${g.rest.share}`);
  assert.ok(Math.abs(g.groups[0].share + g.rest.share + g.cut.share - 1) < 1e-9);
});
