// Plot pyramid (BS-PARITY gap 8): every column's min/max read through the pyramid is the raw min/max, exactly.
import test from 'node:test';
import assert from 'node:assert/strict';
import { ROW_BYTES } from '../src/state/cropmath.ts';
import { Pyramid, colsScan, checkViews } from '../src/state/pyramid.ts';

const SPS = 400000;
let seed = 12345;
const rnd = () => { seed = (seed * 16807) % 2147483647; return seed / 2147483647; };

/** Raw samples made into rows the way the engine does: per row min, max and valid-count weighted mean of its samples.
 *  Some rows hold a gap (with or without valid samples), some have no valid sample. Returns the rows and, per row,
 *  its raw samples. */
function makeRows(nRows, per) {
  const f32 = x => Math.fround(x);
  const r = { n: 0, t: new Float64Array(nRows), a: new Float64Array(nRows), amin: new Float32Array(nRows), amax: new Float32Array(nRows),
    v: new Float64Array(nRows), vmin: new Float32Array(nRows), vmax: new Float32Array(nRows), p: new Float64Array(nRows), pmin: new Float64Array(nRows),
    pmax: new Float64Array(nRows), cnt: new Float64Array(nRows), gapN: new Float64Array(nRows), lostN: new Uint32Array(nRows), skipN: new Uint32Array(nRows), unmeasN: new Uint32Array(nRows), fillA: new Float64Array(nRows), fillP: new Float64Array(nRows), gaps: new Uint8Array(nRows), range: new Int8Array(nRows) };
  const raw = [];
  for (let i = 0; i < nRows; i++) {
    r.t[i] = i * per / SPS + (rnd() < 0.001 ? 0 : 0); // time order kept
    const gap = rnd() < 0.003, none = rnd() < 0.002;
    const k = none ? 0 : 1 + Math.floor(rnd() * per);
    const s = [];
    for (let j = 0; j < k; j++) { const a = (rnd() < 0.01 ? 0.1 : 1e-5) * (rnd() - 0.2), v = 3.3 + 1e-3 * (rnd() - 0.5); s.push([f32(a), f32(v), a * v]); }
    raw.push({ s, gap });
    r.cnt[i] = k; r.gaps[i] = gap ? 1 : 0; r.gapN[i] = gap ? per - k + 1 : 0; r.range[i] = Math.floor(rnd() * 3);
    r.lostN[i] = r.gapN[i]; if (rnd() < 0.1) (rnd() < 0.5 ? r.skipN : r.unmeasN)[i] = 1 + Math.floor(rnd() * 5); // pauses
    r.fillA[i] = rnd(); r.fillP[i] = rnd();
    if (k) {
      r.amin[i] = Math.min(...s.map(x => x[0])); r.amax[i] = Math.max(...s.map(x => x[0]));
      r.vmin[i] = Math.min(...s.map(x => x[1])); r.vmax[i] = Math.max(...s.map(x => x[1]));
      r.pmin[i] = Math.min(...s.map(x => x[2])); r.pmax[i] = Math.max(...s.map(x => x[2]));
      r.a[i] = s.reduce((q, x) => q + x[0], 0) / k; r.v[i] = s.reduce((q, x) => q + x[1], 0) / k; r.p[i] = s.reduce((q, x) => q + x[2], 0) / k;
    } else { r.amin[i] = r.amax[i] = r.vmin[i] = r.vmax[i] = r.pmin[i] = r.pmax[i] = r.a[i] = r.v[i] = r.p[i] = NaN; }
  }
  r.n = nRows;
  return { r, raw };
}

test('column min/max equals the raw sample min/max for random views', () => {
  const { r, raw } = makeRows(200_000, 6);
  const py = new Pyramid(SPS);
  for (let k = 0; k < 300; k++) {
    const T = r.t[r.n - 1], span = T * Math.pow(10, -5 * rnd()), t0 = (T - span) * rnd(), t1 = t0 + span, n = 1 + Math.floor(rnd() * 1800);
    const w = py.cols(r, t0, t1, n);
    // reference from the raw samples: each sample in the column of its row, gap rows not drawn
    const mn = new Float64Array(n).fill(NaN), mx = new Float64Array(n).fill(NaN);
    for (let i = 0; i < r.n; i++) {
      if (r.t[i] < t0 || r.t[i] > t1 || raw[i].gap) continue;
      const c = Math.min(n - 1, Math.floor((r.t[i] - t0) / (t1 - t0) * n));
      for (const [a] of raw[i].s) { if (!(mn[c] <= a)) mn[c] = a; if (!(mx[c] >= a)) mx[c] = a; }
    }
    for (let c = 0; c < n; c++) {
      assert.ok(Object.is(w.amps.mn[c], mn[c]) && Object.is(w.amps.mx[c], mx[c]), `view ${k} column ${c}: ${w.amps.mn[c]}..${w.amps.mx[c]} raw ${mn[c]}..${mx[c]}`);
    }
  }
});

test('pyramid gives the same columns and stats as reading every row', () => {
  const { r } = makeRows(300_000, 3);
  const py = new Pyramid(SPS);
  const res = checkViews(r, (a, b, n) => py.cols(r, a, b, n), 500, SPS, 7);
  assert.equal(res.bad, 0, res.first);
});

test('rows added while recording: the pyramid follows', () => {
  const { r } = makeRows(50_000, 2);
  const full = r.n, py = new Pyramid(SPS);
  for (let n = 1; n <= full; n += 1 + Math.floor(rnd() * 3000)) {
    r.n = n;
    const res = checkViews(r, (a, b, k) => py.cols(r, a, b, k), 5, SPS, n);
    assert.equal(res.bad, 0, `at ${n} rows: ${res.first}`);
  }
  r.n = full;
});

test('a pyramid read touches about one block per column', () => {
  const { r } = makeRows(1 << 20, 1);
  const py = new Pyramid(SPS); py.cols(r, r.t[0], r.t[r.n - 1], 10);
  // memory: under a fifth of the rows' bytes, here with a range change in two of three rows
  const rowBytes = r.n * ROW_BYTES;
  assert.ok(py.bytes() < rowBytes / 5, `${py.bytes()} B against ${rowBytes} B of rows`);
  const t = performance.now();
  for (let k = 0; k < 20; k++) py.cols(r, r.t[0], r.t[r.n - 1], 1500);
  const ms = (performance.now() - t) / 20;
  const t2 = performance.now(); colsScan(r, r.t[0], r.t[r.n - 1], 1500, SPS); const scan = performance.now() - t2;
  assert.ok(ms < scan, `pyramid ${ms.toFixed(2)} ms, scan ${scan.toFixed(2)} ms`);
});

test('rows where only the current has no value: the voltage is drawn, the current is not', () => {
  const { r } = makeRows(40_000, 6);
  for (let i = 9000; i < 21_000; i++) {
    r.gaps[i] = 3; r.gapN[i] = r.unmeasN[i] = 6; r.lostN[i] = r.skipN[i] = 0; r.fillA[i] = r.fillP[i] = 0; r.cnt[i] = 0; r.a[i] = r.amin[i] = r.amax[i] = r.p[i] = r.pmin[i] = r.pmax[i] = 0;
    r.v[i] = r.vmin[i] = r.vmax[i] = 7 + (i - 9000) / 12_000;
  }
  const py = new Pyramid(SPS), end = r.t[r.n - 1], c = checkViews(r, (a, b, n) => py.cols(r, a, b, n), 200, SPS);
  assert.equal(c.bad, 0, c.first);
  const w = py.cols(r, r.t[10_000], r.t[20_000], 50);
  assert.ok(w.gaps.every(x => x === 3) && w.amps.mn.every(x => x !== x) && w.volts.mn.every(x => x > 7));
  assert.equal(py.cols(r, 0, end, 10).stats.v[2], r.vmax[20_999]);
});

test('range changes of any span are the ones a scan of its rows finds', () => {
  const { r } = makeRows(5000, 4), p = new Pyramid(SPS), all = r.n;
  for (const n of [0, 1, 700, all]) { r.n = n; p.update(r); }   // as rows land
  for (let k = 0; k < 300; k++) {
    const t0 = r.t[Math.floor(rnd() * all)] - (k % 2) * 1e-6, t1 = t0 + rnd() * rnd() * 0.05;
    let n = 0, prev = -1;
    for (let i = 0; i < all; i++) { if (r.t[i] < t0 || r.t[i] > t1 || r.gaps[i]) continue; if (prev >= 0 && r.range[i] !== prev) n++; prev = r.range[i]; }
    assert.equal(p.rangeChanges(r, t0, t1), n);
  }
});
