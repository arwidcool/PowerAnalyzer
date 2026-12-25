// Charge and energy with samples missing. A slot the unit used for something else (its 24 V supply, a range change)
// counts with the mean of the samples beside the pause, the current went on. A lost sample is left out and said. The
// same in every place that gives a charge.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { encodeFrame } from '../src/link/pas1.ts';
import { Pyramid, covered } from '../src/state/pyramid.ts';
import { countKinds, meanFill, downRows, emptyRows, sliceRows } from '../src/state/cropmath.ts';
import { readSpan } from '../src/engine/live/detail.ts';
import { findPulses, groupPulses } from '../src/state/pulses.ts';
import { runJob } from '../src/engine/lab/core.ts';
import { compile } from '../src/state/formula.ts';
import { rowOf } from '../src/state/selmath.ts';
import { evaluate } from '../src/state/checkmath.ts';
import { lossMarks, noneTip } from '../src/state/missing.ts';
import { withKind, LOST, SKIPPED, NOT_MEASURED } from '../src/state/gapkind.ts';

const pkg = fileURLToPath(new URL('../src/engine/wasm/pkg/', import.meta.url)), skip = !existsSync(pkg + 'pa_wasm.js') && 'wasm pkg not built';
let mod;
async function engine() {
  if (!mod) { mod = await import(new URL('../src/engine/wasm/pkg/pa_wasm.js', import.meta.url).href); mod.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') }); }
  return mod;
}
const SPS = 400_000, ROW = 18, OFF = Math.round(0.05008 / 2.5 * 65536), V = Math.round(3.3 * 0.153976 / 2.5 * 65536), I = Math.round((0.05008 + 0.4) / 2.5 * 65536);
const OTHER = 4, BLANK = 1 | 2 << 4, DROP = 1 | 1 << 4, UNKNOWN = 1 | 3 << 4;
/** `n` points of 10 mA in MID. `at(point)`: the flag of its current slot, else valid. */
function stream(n, at = () => 0, code = () => I) {
  const out = [];
  for (let f = 0; f * 1000 < n; f++) {
    const c = new Uint16Array(2000), fl = new Uint8Array(2000);
    for (let k = 0; k < 1000; k++) { c[2 * k] = V; fl[2 * k] = 3; c[2 * k + 1] = code(f * 1000 + k); fl[2 * k + 1] = at(f * 1000 + k) || 1; }
    out.push(encodeFrame({ seq: f }, c, fl));
  }
  return out;
}
const each4000 = flag => s => (s % 4000 === 2015 ? flag : 0);
/** Rows of 40 points as a recording keeps them, and the totals. */
async function record(parts, rate = 10_000) {
  const m = await engine(), p = new m.Processor(rate, 1, 10, 0), b = new Float64Array(ROW * 4096), r = emptyRows(200_000), tot = new Float64Array(16);
  const take = () => { for (let k; (k = p.takeLive(b)) > 0;) for (let j = 0; j < k; j++) {
    const o = j * ROW, i = r.n++;
    r.t[i] = b[o] / SPS; r.a[i] = b[o + 1]; r.amin[i] = b[o + 2]; r.amax[i] = b[o + 3]; r.v[i] = b[o + 4]; r.vmin[i] = b[o + 5]; r.vmax[i] = b[o + 6]; r.range[i] = b[o + 8];
    r.gaps[i] = b[o + 7] > 0 ? 1 : b[o + 7] < 0 ? 3 : b[o + 12] > 0 ? 0 : 2; r.gapN[i] = Math.abs(b[o + 7]); r.p[i] = b[o + 9]; r.pmin[i] = b[o + 10]; r.pmax[i] = b[o + 11]; r.cnt[i] = b[o + 12];
    r.lostN[i] = b[o + 13]; r.skipN[i] = b[o + 14]; r.unmeasN[i] = b[o + 15]; r.fillA[i] = b[o + 16]; r.fillP[i] = b[o + 17];
  } };
  for (const x of parts) { p.feed(x); take(); }
  p.finish(); take(); p.totals(tot);
  return { r, tot, m };
}
const near = (a, b, note) => assert.ok(Math.abs(a / b - 1) < 1e-9, `${note}: ${a} is not ${b}, ${((a / b - 1) * 1e6).toFixed(1)} ppm off`);
const all = (r, a, b) => new Pyramid(SPS).cols(r, a, b - 1 / SPS / 2, 10).stats;

test('1 slot in 4,000 not measured: the full charge and energy in every place', { skip }, async () => {
  for (const [flag, kind] of [[OTHER, 'unmeasured'], [BLANK, 'unmeasured']]) {
    const parts = stream(2 * SPS, each4000(flag)), { r, tot, m } = await record(parts), A = tot[0], q = A * 1, e = tot[8] * 1;
    near(tot[5], 2 * q, 'totals'); near(tot[6], 2 * e, 'totals energy'); assert.equal(tot[7], 0);
    const s = all(r, 0.5, 1.5), x = rowOf(s);
    near(x.charge, q, 'selection'); near(x.energy, e, 'selection energy'); near(x.dur, 1, 'time covered');
    assert.deepEqual([s.n, s.gaps, s.lost, s.skipped, s[kind]], [399_900, 0, 0, 0, 100]);
    const f = await readSpan({ Processor: m.Processor }, parts, 0.5, 1.5 - 1 / SPS / 2, () => 0, () => true);
    near(rowOf(f).charge, q, 'selection from raw samples'); assert.deepEqual([f.n, f.gaps, f.unmeasured], [399_900, 0, 100]);
    near(rowOf(all(downRows(r, 0, r.n, 100), 0.5, 1.5)).charge, q, 'downsampled');
    near(rowOf(all(sliceRows(r, 5000, 15_000), 0.5, 1.5)).charge, q, 'cropped rows');
    const P = findPulses({ n: r.n, t: r.t, amax: r.amax, a: r.a, cnt: r.cnt, gap: r.gapN, lost: r.lostN, cov: i => covered(r, i), fill: r.fillA }, 5000, 15_000, { level: 5e-3, rowDur: 1e-4, sps: SPS });
    near(P.q, q, 'pulse span'); near(P.pulses[0].q, q, 'pulse'); assert.equal(P.lost, 0);
    const o = await runJob(m, { what: 'math', cols: 10, progs: [compile('integral(I)').prog], lo: SPS / 2, hi: 1.5 * SPS, ahead: 0, dt: 1 / SPS, src: { kind: 'stream', parts, at: 0, hold: false } }, async () => {});
    near(o.math[0].last, q, 'integral(I)'); assert.deepEqual([o.cover.lost, o.cover.none], [0, 0]);
  }
});

// Pulses of 10 mA, 30 a second. A slot missing inside a pulse costs nothing. Of the first ones the unit saw neither side of
// the edge: they count half, so the pulse reads low by half of them. That error is real and stays.
test('pulses with slots missing: what is left', { skip }, async () => {
  const P = 13_333, n = 400_000, at = 100;
  for (const len of [40, 400, 4000]) {
    const code = s => (s % P >= at && s % P < at + len ? I : OFF);
    const all4 = async hole => {
      const parts = stream(n, s => (hole(s % P - at) ? OTHER : 0), code), { r, tot, m } = await record(parts), hi = n;
      const s = all(r, 0, 1), f = await readSpan({ Processor: m.Processor }, parts, 0, (hi - 0.5) / SPS, () => 0, () => true);
      const x = findPulses({ n: r.n, t: r.t, amax: r.amax, a: r.a, cnt: r.cnt, gap: r.gapN, lost: r.lostN, cov: i => covered(r, i), fill: r.fillA }, 0, r.n, { level: 5e-3, rowDur: 1e-4, sps: SPS, join: 0.0005 });
      const src = { kind: 'stream', parts, at: 0, hold: false }, o = await runJob(m, { what: 'math', cols: 10, progs: [compile('integral(I)').prog, compile('integral(P)').prog], lo: 0, hi, ahead: 0, dt: 1 / SPS, src }, async () => {});
      const rows = { t: r.t.slice(0, r.n), i: r.a.slice(0, r.n), v: r.v.slice(0, r.n), p: r.p.slice(0, r.n), gap: r.gaps.slice(0, r.n), range: r.range.slice(0, r.n), ic: r.a.slice(0, r.n).map((a, i) => (a * r.cnt[i] + r.fillA[i]) / covered(r, i)), pc: r.p.slice(0, r.n) };
      const w = await runJob(m, { what: 'math', cols: 10, progs: [compile('integral(I)').prog], lo: 0, hi: hi / 40, ahead: 0, dt: 1e-4, src: { kind: 'rows', parts: [rows] } }, async () => {});
      near(s.q, tot[5], 'selection'); near(f.q, tot[5], 'raw selection'); near(x.q, tot[5], 'pulse span'); near(o.math[0].last, tot[5], 'integral'); near(w.math[0].last, tot[5], 'integral over rows');
      near(s.e, tot[6], 'energy'); near(f.e, tot[6], 'raw energy'); near(o.math[1].last, tot[6], 'integral(P)');
      return { q: tot[5], pulse: x.pulses[1].q, step: tot[2] - tot[1] };
    };
    const full = await all4(() => false);
    for (const [k, hole, half] of [[1, x => x === 0, 0.5], [2, x => x === 0 || x === 1, 1], ['1 inside', x => x === 20, 0], ['2 inside', x => x === 20 || x === 21, 0], ['1 at each edge', x => x === 0 || x === len, 0]]) {
      const got = await all4(hole), left = (got.q - full.q) / (30 * len / SPS * full.step);
      assert.ok(Math.abs(left + half / len) < 1e-9, `${len / 400} ms, ${k}: ${(left * 100).toFixed(4)} %`);
      if (k !== '1 at each edge') assert.ok(Math.abs((got.pulse - full.pulse) / (len / SPS * full.step) + half / len) < 1e-9);
    }
  }
});

test('Math windows go on over a pause every 10 ms', { skip }, async () => {
  const m = await engine(), parts = stream(SPS, each4000(OTHER));
  const run = async flag => (await runJob(m, { what: 'math', cols: 10, progs: ['rms(I, 10ms)', 'mean(I, 100ms)', 'max(I, 50ms)'].map(x => compile(x).prog), lo: SPS / 2, hi: SPS, ahead: 0.2 * SPS, dt: 1 / SPS, src: { kind: 'stream', parts: flag ? stream(SPS, each4000(flag)) : parts, at: 0, hold: false } }, async () => {})).math;
  const A = (await record(parts)).tot[0];
  for (const x of await run()) { near(x.last, A, 'value'); assert.equal(x.n, 199_950); assert.equal(x.bad, 0); assert.ok(x.mn.every(v => v === v), 'every column has a value'); }
  // lost samples still start them again
  assert.ok((await run(UNKNOWN)).every(x => !(x.n > 100)));
});

test('a single one fails no check, a single lost one is still said', { skip }, async () => {
  const check = { id: 1, kind: 'mean', limit: 1 }, judge = s => evaluate(check, { data: true, lost: s.lost, none: s.gaps - s.lost, peak: s.a[2], mean: s.a[0], vmin: s.v[1], charge: 0, sleep: NaN, pulses: [] });
  const quiet = all((await record(stream(SPS, each4000(OTHER)))).r, 0, 1);
  assert.equal(judge(quiet).result, 'pass'); assert.deepEqual(lossMarks(quiet), []); assert.match(noneTip(quiet), /^Not measured 250 µs\./);
  // a sample in a state the app does not know counts as lost
  const { r, tot } = await record(stream(SPS, s => (s === 200_000 ? UNKNOWN : each4000(OTHER)(s)))), lost = all(r, 0, 1);
  assert.deepEqual([lost.lost, lost.unmeasured, lost.gaps, tot[7]], [1, 100, 1, 1]);
  assert.deepEqual([judge(lost).result, judge(lost).why], ['unknown', '1 samples lost.']);
  assert.deepEqual(lossMarks(lost).map(x => [x.cls, x.text]), [['lostmk', '2.50 µs missing']]);
  near(tot[5], tot[0] * (1 - 1 / SPS), 'a lost sample stays left out');
});

test('longer than 100 µs without a value: not filled, not called lost', { skip }, async () => {
  const { r, tot } = await record(stream(SPS, s => (s >= 100_000 && s < 101_000 ? BLANK : 0))), s = all(r, 0, 1);
  assert.deepEqual([s.lost, s.unmeasured, s.gaps], [0, 1000, 1000]);
  near(tot[5], tot[0] * (1 - 1000 / SPS), 'totals'); near(rowOf(s).charge, tot[5], 'selection');
  assert.deepEqual(lossMarks(s), []); assert.match(noneTip(s), /^Not measured 2\.50 ms\./);
});

test('one row with several kinds keeps each count', { skip }, async () => {
  const at = s => (s === 80 ? OTHER : s === 85 || s === 86 ? DROP : s === 90 ? UNKNOWN : 0);
  const { r } = await record(stream(4000, at)), i = 2;
  // the drops come with a pause of the converter before them, 4 or 6 slots of both channels
  assert.equal(r.lostN[i], 1); assert.equal(r.unmeasN[i], 1); assert.ok(r.skipN[i] >= 4, `${r.skipN[i]}`);
  assert.equal(Math.trunc(r.gapN[i]), 1); assert.equal(covered(r, i), 39); assert.equal(r.cnt[i] + r.lostN[i] + r.skipN[i] + r.unmeasN[i], 40);
  assert.deepEqual(lossMarks(all(r, 0, 0.01)).map(x => x.cls), ['lostmk', 'lostmk skip']);
});

test('pulses and the time between each use their own mean', () => {
  // 100 rows of 40: a pulse of 10 rows at 100 mA with a slot not measured in each, 4 µA around it
  const n = 100, t = [], amax = [], a = [], cnt = [], none = [], zero = new Array(n).fill(0);
  for (let i = 0; i < n; i++) { const p = i >= 50 && i < 60; t.push(i * 1e-4); a.push(p ? 0.1 : 4e-6); amax.push(p ? 0.1 : 4e-6); cnt.push(p ? 39 : 40); none.push(p ? 1 : 0); }
  const f = findPulses({ n, t, amax, a, cnt, gap: zero, lost: zero, cov: i => cnt[i] + none[i], fill: none.map(x => x * 0.1) }, 0, n, { level: 1e-3, rowDur: 1e-4, sps: SPS }), g = groupPulses(f, 1e-4);
  near(f.pulses[0].q, 0.1 * 1e-3, 'pulse'); near(g.rest.q / g.rest.t, 4e-6, 'sleep'); near(g.groups[0].share + g.rest.share, 1, 'shares');
});

test('rows of an older project get their counts from the gap count', () => {
  const r = emptyRows(4); r.n = 4; r.cnt.set([40, 30, 30, 0]); r.gaps.set([0, 1, 1, 3]); r.gapN.set([0, withKind(10, LOST), withKind(10, SKIPPED), 40]);
  countKinds(r);
  assert.deepEqual([[...r.lostN], [...r.skipN], [...r.unmeasN]], [[0, 10, 0, 0], [0, 0, 10, 0], [0, 0, 0, 40]]);
  assert.deepEqual([0, 1, 2, 3].map(i => covered(r, i)), [40, 30, 30, 0]); assert.equal(NOT_MEASURED, 4);
  meanFill(r); assert.deepEqual([...r.fillA], [0, 0, 0, 0]);
  // counts but no fill: the row's own mean, a row without a value has that of the rows beside it
  const s = emptyRows(3); s.n = 3; s.cnt.set([39, 0, 40]); s.unmeasN.set([1, 40, 0]); s.a.set([1, 0, 3]); s.p.set([2, 0, 6]);
  meanFill(s); assert.deepEqual([[...s.fillA], [...s.fillP]], [[1, 80, 0], [2, 160, 0]]);
});
