// The lab runs (engine/lab/core.ts with the built engine) over real PAS1 bytes: known sines, a square wave, gaps, a
// file, and the demo signal, against values from closed formulas, never from this code.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { runJob } from '../src/engine/lab/core.ts';
import { encodeFrame } from '../src/link/pas1.ts';
import { demoLink } from '../src/link/demo.ts';
import { compile } from '../src/state/formula.ts';
import { peaks, segments, hz } from '../src/state/specmath.ts';
import { cell } from '../src/state/meastext.ts';

const pkg = fileURLToPath(new URL('../src/engine/wasm/pkg/', import.meta.url)), skip = !existsSync(pkg + 'pa_wasm.js') && 'wasm pkg not built';
let mod;
async function engine() {
  if (!mod) { mod = await import(new URL('../src/engine/wasm/pkg/pa_wasm.js', import.meta.url).href); mod.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') }); }
  return mod;
}
const SPS = 400_000, dt = 1 / SPS, LSB_I = 2.5 / 65536 / 40, LSB_V = 2.5 / 65536 / 0.153976;
const codeI = a => Math.round((0.05008 + a * 40) / 2.5 * 65536), codeV = v => Math.round(v * 0.153976 / 2.5 * 65536);
/** Frames of 1000 points in the MID range. `lose`: frame numbers left out; the next one reports them. `miss`: one current sample in as many not measured. */
function stream(n, amps, volts = () => 3.3, lose = [], miss = 0) {
  const out = []; let gap = 0;
  for (let f = 0; f * 1000 < n; f++) {
    const c = new Uint16Array(2000), fl = new Uint8Array(2000);
    for (let k = 0; k < 1000; k++) { const s = f * 1000 + k; c[2 * k] = codeV(volts(s)); fl[2 * k] = 3; c[2 * k + 1] = codeI(amps(s)); fl[2 * k + 1] = miss && s % miss === miss >> 1 ? 0x21 : 1; }
    if (lose.includes(f)) { gap += 2000; continue; }
    out.push(encodeFrame({ seq: f, lostGap: gap }, c, fl)); gap = 0;
  }
  return out;
}
const rest = async () => {};
const live = parts => ({ kind: 'stream', parts, at: 0, hold: false });
const go = async (what, lo, hi, src, ahead = 0) => runJob(await engine(), { ...what, lo, hi, ahead, dt, src }, rest);
const near = (a, b, rel, note = '') => assert.ok(Math.abs(a - b) <= rel * Math.abs(b), `${note} ${a} is not ${b}`);
const spec = (hzTo, lens, channel = 0) => ({ what: 'spectrum', channel, lens, hz: hzTo });

test('sine on a line and between two lines: amplitude and frequency', { skip }, async () => {
  const n = 200_000, A = 5e-3;
  for (const f of [1000, 1002.5, 1003.7, 1001.2]) {
    const o = await go(spec(200_000, [40_000]), 0, n, live(stream(n, s => 0.01 + A * Math.sin(2 * Math.PI * f * s * dt))));
    assert.equal(o.spectrum.df, 10); assert.equal(o.spectrum.segments, 9); near(o.spectrum.seconds, 0.5, 1e-12);
    const [p] = peaks(o.spectrum.rms, 10, 1);
    near(p.a, A / Math.SQRT2, 1e-3, `amplitude at ${f}`); assert.ok(Math.abs(p.f - f) < 0.02, `${p.f} is not ${f}`);
    if (f === 1000) near(o.spectrum.rms[100], A / Math.SQRT2, 1e-3);
  }
});
test('every window: a known sine on, beside and between lines, with its frequency', { skip }, async () => {
  const n = 200_000, A = 5e-3;
  for (const win of [0, 1, 2, 3]) for (const f of [1000, 1002.5, 1004.9, 12_343.21]) {
    const o = await go({ ...spec(200_000, [40_000]), win }, 0, n, live(stream(n, s => 0.01 + A * Math.sin(2 * Math.PI * f * s * dt)))), p = o.spectrum.peaks[0];
    near(p.a, A / Math.SQRT2, 2e-3, `${win}: amplitude at ${f}`); assert.ok(Math.abs(p.f - f) < (win === 1 ? 0.1 : 0.03), `${win}: ${p.f} is not ${f}`);
    if (win === 1) near(o.spectrum.rms[Math.round(f / 10)], A / Math.SQRT2, 2e-3, 'flat top reads the amplitude without a sum');
  }
});
test('density of white noise is the same whatever the window and the line distance', { skip }, async () => {
  let s = 1; const rnd = () => { s = s * 16807 % 2147483647; return s / 2147483647 - 0.5; };
  const n = 400_000, x = Float64Array.from({ length: n }, () => 0.01 + 5e-3 * rnd()), parts = stream(n, k => x[k]), want = 5e-3 / Math.sqrt(12) / Math.sqrt(200_000);
  for (const win of [0, 1, 2, 3]) for (const len of [4000, 20_000]) {
    const o = (await go({ ...spec(200_000, [len]), win }, 0, n, live(parts))).spectrum, r = o.rms.subarray(10, o.rms.length - 10);
    near(Math.sqrt(r.reduce((a, b) => a + b * b, 0) / r.length / (o.noise * o.df)), want, 0.01, `${win} ${len}`);
  }
});
test('highest and lowest block of a burst', { skip }, async () => {
  const n = 200_000, amp = s => (s < 100_000 ? 1e-3 : 4e-3), parts = stream(n, s => 0.01 + amp(s) * Math.sin(2 * Math.PI * 1000 * s * dt));
  const at = async hold => (await go({ ...spec(200_000, [20_000]), hold }, 0, n, live(parts))).spectrum.rms[50];
  near(await at(1), 4e-3 / Math.SQRT2, 2e-3); near(await at(2), 1e-3 / Math.SQRT2, 2e-3);
});
test('Parseval: the lines hold the signal variance', { skip }, async () => {
  let s = 1; const rnd = () => { s = s * 16807 % 2147483647; return s / 2147483647 - 0.5; };
  const n = 400_000, x = Float64Array.from({ length: n }, () => 0.01 + 5e-3 * rnd());
  const o = await go(spec(200_000, [20_000]), 0, n, live(stream(n, k => x[k])));
  const q = x.map(a => codeI(a) / 65536 * 2.5 / 40), m = q.reduce((a, b) => a + b) / n, v = q.reduce((a, b) => a + (b - m) ** 2, 0) / n;
  near(o.spectrum.rms.reduce((a, b) => a + b * b, 0) / 1.5, v, 0.01);
});
test('no segment runs over lost samples, a shorter one is used', { skip }, async () => {
  const n = 100_000, parts = stream(n, s => 0.01 + 5e-3 * Math.sin(2 * Math.PI * 1000 * s * dt), undefined, [50]);
  const o = await go(spec(1000, [100_000, 40_000]), 0, n, live(parts));
  assert.equal(o.spectrum.df, 10); assert.equal(o.spectrum.segments, 2); assert.equal(o.cover.lost, 1000); near(o.spectrum.rms[100], 5e-3 / Math.SQRT2, 1e-3);
  const none = await go(spec(1000, [100_000]), 0, n, live(parts));
  assert.equal(none.spectrum.segments, 0);
});
test('square wave: mean, RMS, frequency, duty, rise', { skip }, async () => {
  // 1 mA to 21 mA, 250 Hz, 25 % high: mean 6 mA, RMS sqrt(.25 * 441 + .75 * 1) mA
  const n = 200_000, sq = s => (s % 1600 >= 1200 ? 21e-3 : 1e-3);
  const o = await go({ what: 'measure', levels: [2e-3, NaN, NaN] }, 0, n, live(stream(n, sq))), m = o.measure;
  near(m[1], 6e-3, 1e-4); near(m[2], Math.sqrt(0.25 * 441 + 0.75) * 1e-3, 1e-4); near(m[4] - m[3], 20e-3, 1e-4);
  near(m[9], 250, 1e-9); assert.equal(m[10], 0.25); near(m[36 + 1], 3.3 * 6e-3, 2e-4);
  assert.equal(cell('duty', 0, m, null, false, 4, dt).s, '25 %'); assert.equal(cell('freq', 0, m, null, false, 4, dt).s, '250.0 Hz');
  assert.equal(cell('rise', 0, m, null, false, 4, dt).s, 'Set A and B'); assert.equal(cell('rise', 0, m, null, true, 4, dt).s, '249 edges');
  assert.equal(cell('rise', 1, m.subarray(18), null, true, 4, dt).s, 'No clear edge');
  // one edge: sharper than the samples
  const one = (await go({ what: 'measure', levels: [2e-3, NaN, NaN] }, 1000, 1500, live(stream(n, sq)))).measure;
  assert.equal(cell('rise', 0, one, null, true, 4, dt).s, 'Under 5 µs'); assert.equal(cell('fall', 0, one, null, true, 4, dt).s, 'No falling edge');
});
test('voltage step with one time constant: rise ln 9, settling ln 90', { skip }, async () => {
  const tau = 1e-3, v = s => (s < 4000 ? 1 : 3 - 2 * Math.exp(-(s - 4000) * dt / tau));
  const m = (await go({ what: 'measure', levels: [1e-3, NaN, NaN] }, 0, 40_000, live(stream(40_000, () => 1e-3, v)))).measure.subarray(18);
  near(m[12], tau * Math.log(9), 0.01); near(m[16], tau * Math.log(90), 0.02);
});
test('formulas: known answers, preroll, gaps', { skip }, async () => {
  const n = 100_000, parts = stream(n, s => 0.01 + 5e-3 * Math.sin(2 * Math.PI * 1000 * s * dt));
  const f = ['V / I', 'integral(I)', 'rms(I, 10 ms)', 'lowpass(I, 1 kHz)', 'P - V * I', 'min(I, 5 ms)', 'max(I, 5 ms)', 'log10(-I / 1 A)'].map(compile);
  const o = await go({ what: 'math', cols: 100, progs: f.map(x => x.prog) }, 40_000, 80_000, live(parts), Math.ceil(Math.max(...f.map(x => x.before)) * SPS)), m = o.math;
  near(m[0].min, 3.3 / 15e-3, 2e-3); near(m[0].max, 3.3 / 5e-3, 2e-3); near(m[1].last, 0.01 * 0.1, 1e-3); near(m[2].last, Math.hypot(0.01, 5e-3 / Math.SQRT2), 1e-3);
  // the filter passes the mean and 1 / sqrt 2 of the sine at its own frequency
  near(m[3].max - m[3].min, 2 * 5e-3 / Math.SQRT2, 0.01); assert.equal(m[4].max, 0); near(m[5].last, 5e-3, 1e-3); near(m[6].last, 15e-3, 1e-3);
  assert.ok(!isNaN(m[2].mn[0]), 'a window has its samples from before the span'); assert.equal(m[2].n, 40_000);
  assert.equal(m[7].n, 0); assert.equal(m[7].bad, 40_000);
  const lost = (await go({ what: 'math', cols: 100, progs: [f[1].prog, f[2].prog] }, 0, n, live(stream(n, () => 0.01, undefined, [50])))), l = lost.math;
  near(l[0].last, 0.01 * (n - 1000) * dt, 1e-3); assert.equal(lost.cover.lost, 1000); assert.equal(l[1].n, 50_000 - 3999 + 49_000 - 3999); assert.ok(isNaN(l[1].mn[50]) && isNaN(l[1].mn[53]));
});
test('a recording: any part again, from its middle, shifted times', { skip }, async () => {
  const n = 3_000_000, ramp = s => 1e-3 + s * 1e-8, blob = new Blob(['PACAP1\n{"app":"PowerAnalyzer"}\n', ...stream(n, ramp)]);
  const file = shift => ({ kind: 'file', key: 'k', blob, shift }), mean = compile('mean(I, 10 us)').prog;
  for (const [lo, hi, sh] of [[2_900_000, 2_950_000, 0], [100, 50_000, 0], [2_500_000, 2_600_000, 0], [2_600_000, 2_700_000, 100_000]]) {
    const o = await go({ what: 'math', cols: 10, progs: [mean, compile('integral(I)').prog] }, lo, hi, file(sh), 10);
    assert.equal(o.cover.valid, hi - lo); assert.equal(o.cover.lost, 0); assert.equal(o.cover.first, lo);
    near(o.math[1].last / ((hi - lo) * dt), ramp((lo + hi) / 2 - sh), 2e-4);
  }
});
test('rows stand for samples', { skip }, async () => {
  const n = 1000, t = Float64Array.from({ length: n }, (_, k) => (k + 500) * dt), i = t.map((_, k) => (k < 500 ? 1 : 2)), v = t.map(() => 3), p = i.map(x => 3 * x);
  const src = { kind: 'rows', parts: [{ t, i, v, p, gap: new Uint8Array(n), range: new Int8Array(n).fill(2), ic: i.slice(), pc: p.slice() }] };
  src.parts[0].gap[10] = 1;
  const o = await go({ what: 'measure', levels: [1.5, NaN, NaN] }, 500, 1500, src);
  assert.equal(o.cover.valid, 999); assert.equal(o.cover.lost, 1); near(o.measure[1], 1499 / 999, 1e-12);
});
test('the demo signal, 4 s of it, against its own definition', { skip }, async () => {
  // The demo makes samples by the clock: turn the clock by hand.
  const now = performance.now, si = globalThis.setInterval, parts = []; let clock = 0, tick = null;
  performance.now = () => clock; globalThis.setInterval = f => { tick = f; return 0; };
  try { const l = demoLink(''); l.onStream(b => parts.push(b)); for (clock = 0; clock <= 4100; clock += 50) tick(); l.close(); } finally { performance.now = now; globalThis.setInterval = si; }
  const N = 4 * SPS;
  // pulses of one second: start, length, height (mean of the random part)
  const P = [[0.62, 0.0003, 0.107], [0.6203, 0.0029, 0.042], [0.6232, 0.006, 0.0185], [0.6292, 0.0008, 0.0055], ...[0, 1, 2, 3].flatMap(q => [[q / 4 + 0.02, 0.0045, 2.1e-3], [q / 4 + 0.0245, 0.0017, 0.35e-3]])];
  const charge = P.reduce((a, [, d, h]) => a + d * h, 0) + 4.2e-6 * (1 - P.reduce((a, x) => a + x[1], 0));
  const m = (await go({ what: 'measure', levels: [1e-3, NaN, NaN] }, 0, N, live(parts))).measure;
  near(charge, 313.5e-6, 1e-3); near(m[1], charge, 5e-3, 'mean');
  near(m[2], Math.sqrt(P.reduce((a, [, d, h]) => a + d * h * h, 0) + (22e-3 ** 2 / 12) * 0.0003), 0.005, 'RMS'); near(m[2], 3.272e-3, 0.005);
  near(m[10], 0.0045 * 4 + 0.01, 5e-3, 'duty above 1 mA'); near(m[9], 1, 1e-3, 'frequency');
  const o = await go({ what: 'math', cols: 100, progs: [compile('integral(I)').prog, compile('rms(I, 1 s)').prog] }, 0, N, live(parts));
  near(o.math[0].last, 4 * charge, 5e-3); near(o.math[1].last, 3.272e-3, 0.005);
  const s = (await go(spec(50, segments(50, N)), 0, N, live(parts))).spectrum;
  assert.equal(s.df, 0.25); assert.equal(s.segments, 1);
  // line of a pulse train with period 1 s: |sum of h * integral of e^(-i 2 pi f t)| * sqrt 2
  const line = f => { let re = 0, im = 0; const w = 2 * Math.PI * f; for (const [t, d, h] of P) { re += h * (Math.sin(w * (t + d)) - Math.sin(w * t)) / w; im += h * (Math.cos(w * (t + d)) - Math.cos(w * t)) / w; } return Math.hypot(re, im) * Math.SQRT2; };
  for (const f of [1, 4, 8, 12, 20, 37]) near(s.rms[f * 4], line(f), 0.01, `${f} Hz`);
  near(s.rms[4], 379e-6, 0.01); assert.ok(s.rms[6] < 1e-6, 'nothing between the lines');
  assert.deepEqual(peaks(s.rms, 0.25, 50).map(p => Math.round(p.f)), Array.from({ length: 49 }, (_, k) => k + 1));
  console.log(`# demo: mean ${m[1]} rms ${m[2]} 1 Hz ${s.rms[4]}`);
});
test('two tones too close to part are given as the line, not as one tone', { skip }, async () => {
  const n = 200_000, w = f => s => Math.sin(2 * Math.PI * f * s * dt), a = w(1000), b = w(1010), o = await go(spec(200_000, [40_000]), 0, n, live(stream(n, s => 0.01 + 3e-3 * (a(s) - b(s)))));
  const [p] = peaks(o.spectrum.rms, 10, 1); assert.ok(Number.isInteger(p.f / 10), `${p.f}`); assert.equal(p.a, o.spectrum.rms[p.k]);
});
test('single samples the unit did not measure do not end a spectrum segment', { skip }, async () => {
  const n = 200_000, o = (await go(spec(200_000, [40_000]), 0, n, live(stream(n, s => 0.01 + 5e-3 * Math.sin(2 * Math.PI * 1000 * s * dt), undefined, [], 4000)))).spectrum;
  assert.equal(o.segments, 9); assert.equal(o.filled, 0); near(o.rms[100], 5e-3 / Math.SQRT2, 1e-3);
});
test('spectrum text', () => {
  assert.equal(hz(12, 0.25), '12.0 Hz'); assert.equal(hz(0.99999, 0.25), '1.00 Hz'); assert.equal(hz(50_000, 20), '50.00 kHz'); assert.deepEqual(segments(50, 900_000), [800_000, 400_000, 200_000, 100_000, 40_000]); assert.deepEqual(segments(50, 100), []);
  assert.deepEqual(segments(200_000, 300_000, 10), [40_000, 20_000, 10_000, 4000, 2000, 1000]); assert.equal(segments(200_000, 1e6, 0, true)[0], 400_000); assert.equal(segments(200_000, 1e6)[0], 20_000);
});
// A view too long for raw samples is read from means. A filter or window finer than these has no value there, the others go on.
test('means: a filter or a window they cannot carry leaves the other formulas alone', { skip }, async () => {
  const D = 0.01, n = 1000, f = () => new Float64Array(n), t = f().map((_, k) => k * D), i = f().map((_, k) => 1e-3 + 5e-4 * Math.sin(2 * Math.PI * 2 * k * D));
  const row = () => ({ t: t.slice(), i: i.slice(), v: f().fill(3.3), p: i.map(x => x * 3.3), gap: new Uint8Array(n), range: new Int8Array(n), ic: i.slice(), pc: i.map(x => x * 3.3) });
  const on = async list => (await runJob(await engine(), { what: 'math', progs: list.map(s => compile(s).prog), cols: 10, lo: 0, hi: n, ahead: 0, dt: D, src: { kind: 'rows', parts: [row()] } }, rest)).math;
  const o = await on(['V / I', 'lowpass(I, 100 Hz)', 'mean(I, 1 ms)', 'lowpass(I, 99 Hz)', 'lowpass(I, 1 Hz)', 'mean(I, 0.5 s)']);
  near(o[0].max, 3.3 / 5e-4, 1e-2, 'V / I');
  assert.equal(o[1], null); assert.equal(o[2], null); assert.equal(o[3], null, '99 Hz on 100 means a second is not a filter of 1 Hz');
  assert.ok(o[4].n > 0); near(o[5].mean, 1e-3, 1e-2, 'mean');
});
