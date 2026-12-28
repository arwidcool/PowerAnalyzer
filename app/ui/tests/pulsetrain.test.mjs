import test from 'node:test';
import assert from 'node:assert/strict';
import { packPulses, searchPulses, unpackPulses } from '../src/state/pulses.ts';

// A device awake: 185 mA for 0.1 ms every 0.4 ms, 2 to 5 mA between them, in HIGH (its noise comes and goes over a low level).
const N = 40000, r = { n: N, t: new Float64Array(N), a: new Float64Array(N), amax: new Float64Array(N), cnt: new Float64Array(N).fill(40), gap: new Float64Array(N), v: new Float64Array(N).fill(4), range: new Float64Array(N).fill(2) };
let seed = 7; const rnd = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
for (let i = 0; i < N; i++) { r.t[i] = i * 1e-4; const on = i % 4 === 1; r.a[i] = on ? 0.04 + 1e-3 * rnd() : 5e-3 * (rnd() - 0.4); r.amax[i] = on ? 0.182 + 4e-3 * rnd() : r.a[i] + 6e-3; }
const go = level => searchPulses(r, 0, N, { level, gave: null, rowDur: 1e-4, sps: 4e5 });

test('pulses that follow each other are one type, at any level', () => {
  const auto = go(null);
  assert.equal(auto.grouped.groups.length, 1); assert.ok(auto.found.pulses.length >= N / 4 - 2);
  for (const l of [0.176e-6, 1e-5, 1e-3, 0.02]) {
    const s = go(l); assert.equal(s.grouped.groups.length, 1, `level ${l}`); assert.equal(s.found.pulses.length, auto.found.pulses.length);
    const q = s.found.pulses.reduce((n, p) => n + p.q, 0) + s.found.restQ; assert.ok(Math.abs(q - s.found.q) < 1e-9);
  }
});
test('a small pulse under the best level stays, with a level set by hand', () => {
  const k = { ...r, a: r.a.map((x, i) => (i < 30000 ? x : i % 1000 < 5 ? 0.004 : 0)), amax: r.amax.map((x, i) => (i < 30000 ? x : i % 1000 < 5 ? 0.03 : 0.001)) };
  const s = searchPulses(k, 0, N, { level: 1e-3, gave: null, rowDur: 1e-4, sps: 4e5 });
  assert.equal(s.found.pulses.filter(p => p.t0 >= 3).length, 10);
});
test('pulses come back from the worker as they went', () => { const l = go(null).found.pulses; assert.deepEqual(unpackPulses(packPulses(l)), l); });
test('two different pulses stay two types, each with its count, at any level', () => {
  const kinds = { length: [[5, 0.05, 0.06], [20, 0.05, 0.06]], height: [[5, 0.05, 0.06], [5, 0.15, 0.18]] };
  for (const [name, k] of Object.entries(kinds)) for (const gap of [8, 200]) {
    const w = { ...r, a: new Float64Array(N), amax: new Float64Array(N) }; let n = 0;
    for (let i = 0; i < N; i++) { w.a[i] = 2e-3 * (i % 7) / 7; w.amax[i] = w.a[i] + 6e-3; }
    for (let i = 50; i < N - 60; n++) { const [len, a, top] = k[n % 2]; w.a.fill(a, i, i + len); w.amax.fill(top, i, i + len); i += len + gap; }
    for (const level of [null, 1e-6, 3e-3]) assert.deepEqual(searchPulses(w, 0, N, { level, gave: null, rowDur: 1e-4, sps: 4e5 }).grouped.groups.map(g => g.count).sort(), [n >> 1, n - (n >> 1)].sort(), `${name}, gap ${gap}, level ${level}`);
  }
});
test('pulses that come at uneven times are not joined', () => {
  const S = 800000, x = new Float32Array(S), at = []; // 60 us of 180 mA, 0.30 to 0.42 ms apart, 3 mA of noise
  for (let t = 100; t < S - 100; t += Math.round(120 + 48 * rnd())) { at.push(t); for (let k = 0; k < 24; k++) x[t + k] = 0.18 * Math.sin(Math.PI * k / 24); for (let k = 24; k < 48; k++) x[t + k] = -0.008; }
  const n = S / 40, z = { n, t: [], a: [], amax: [], v: [], cnt: [], gap: [], range: [] };
  for (let i = 0; i < n; i++) { let s = 0, m = -9; for (let k = 0; k < 40; k++) { const y = x[i * 40 + k] + 5e-3 * (rnd() + rnd() - 1); s += y; m = Math.max(m, y); } z.t.push(i * 1e-4); z.a.push(s / 40); z.amax.push(m); z.v.push(4); z.cnt.push(40); z.gap.push(0); z.range.push(2); }
  for (const w of [118, 1000, n]) for (const level of [null, 0.176e-6, 0.02]) for (let s = 0; s + w <= n; s += Math.max(97, w)) {
    const f = searchPulses(z, s, s + w, { level, gave: null, rowDur: 1e-4, sps: 4e5 }), real = at.filter(t => t >= s * 40 + 40 && t + 24 < (s + w - 1) * 40).length;
    assert.ok(f.found.pulses.length >= real && f.found.pulses.length <= real + 2, `${f.found.pulses.length} of ${real}, ${w} rows from ${s}`); assert.equal(f.grouped.groups.length, 1);
  }
});
