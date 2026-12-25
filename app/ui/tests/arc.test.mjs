// Crop, downsample and the undo stack (state/cropmath.ts, state/history.ts): exact values, no made-up data.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { cropBytes, downRows, sliceRows, emptyRows } from '../src/state/cropmath.ts';
import { push, undo, redo, goTo, entries, done, batch, clearHistory, canUndo, canRedo, undoLabel } from '../src/state/history.ts';

const pkg = fileURLToPath(new URL('../src/engine/wasm/pkg/', import.meta.url));
const have = existsSync(pkg + 'pa_wasm.js');
let seed = 7; const rnd = () => { seed = (seed * 16807) % 2147483647; return seed / 2147483647; };

function frame(seq, first, codes, flags, lost = 0, flagsHdr = 0) {
  const n = codes.length, fo = 64 + 2 * n, total = fo + n;
  const b = new Uint8Array(total), v = new DataView(b.buffer);
  v.setUint32(0, 0x31534150, true); v.setUint16(4, 1, true); v.setUint16(6, 64, true); v.setUint32(8, total, true);
  v.setUint32(12, seq, true); v.setUint32(20, first, true); v.setUint16(24, n, true); v.setUint16(26, flagsHdr, true); v.setUint32(28, lost, true);
  v.setUint32(40, 800000, true); v.setUint32(52, 64, true); v.setUint32(56, fo, true);
  codes.forEach((c, k) => v.setUint16(64 + 2 * k, c, true)); b.set(flags, fo);
  return b;
}
/** A stream of `nf` frames of `per` samples (V, I pairs): ranges change, some samples dropped, one frame has lost samples. */
function stream(nf, per, currentFirst = false) {
  const parts = []; let first = 0;
  for (let f = 0; f < nf; f++) {
    const codes = [], flags = [];
    for (let k = 0; k < per; k++) {
      if ((k % 2 === 0) !== currentFirst) { codes.push(30000 + Math.floor(rnd() * 200)); flags.push(3); }
      else { codes.push(20000 + Math.floor(rnd() * 20000)); flags.push((f + (k >> 4)) % 5 === 0 ? 1 : 0 | (rnd() < 0.01 ? 0x10 : 0)); }
    }
    // The unit's DAC writes: every 76 samples 3 dropped in a row, also across two frames.
    if (f % 3 === 1 || f % 3 === 2) for (let k = 0; k < per; k++) if ((first + k) % 76 < 3) flags[k] = flags[k] & 7 | 0x10;
    parts.push(frame(f, first, codes, flags, f === 3 ? 6 : 0)); first += per;
  }
  const out = new Uint8Array(parts.reduce((s, p) => s + p.length, 0)); let o = 0; for (const p of parts) { out.set(p, o); o += p.length; }
  return out;
}
async function engine() {
  const m = await import(new URL('../src/engine/wasm/pkg/pa_wasm.js', import.meta.url).href);
  m.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') });
  return m;
}
function rowsOf(m, bytes) {
  const p = new m.Processor(400000, 0, 10, 0); p.feed(bytes);
  const buf = new Float64Array(18 * 4096), all = []; let k;
  while ((k = p.takeLive(buf)) > 0) for (let j = 0; j < k; j++) all.push(Array.from(buf.subarray(j * 18, j * 18 + 18)));
  return all;
}

test('crop keeps exactly the raw samples of the span', { skip: !have && 'wasm pkg not built' }, async () => {
  const m = await engine();
  const src = stream(12, 1000);
  const whole = rowsOf(m, src);
  for (const [T0, T1] of [[1234, 3999], [0, 500], [2500, 2500 + 1], [4001, 5600], [5000, 99999]]) {
    const { bytes, info } = cropBytes(src, T0, T1);
    const got = rowsOf(m, bytes);
    assert.ok(got.length > 0);
    // the kept points are the source's points first..last, same values, same gaps, same range
    const ref = whole.filter(r => r[0] >= info.first && r[0] <= info.last);
    assert.equal(got.length, ref.length, `${T0}-${T1} count`);
    got.forEach((r, i) => {
      for (const c of [1, 2, 3, 4, 5, 6, 7, 8, 9, 12]) assert.ok(Object.is(r[c], ref[i][c]), `${T0}-${T1} row ${i} col ${c}: ${r[c]} vs ${ref[i][c]}`);
      assert.equal(r[0], i);
    });
    // at most one pair off at each end of the asked span
    assert.ok(info.first >= T0 && info.first <= T0 + 2, 'start');
    assert.ok(info.last <= Math.min(T1, whole[whole.length - 1][0]) && info.last >= Math.min(T1, whole[whole.length - 1][0]) - 1, 'end');
  }
});

test('crop of frames that start with a current sample, as the unit sends them: no sample inside is left out', { skip: !have && 'wasm pkg not built' }, async () => {
  const m = await engine();
  const src = stream(12, 1000, true), whole = rowsOf(m, src);
  assert.deepEqual(cropBytes(src, 0, 1e9).bytes, src, 'whole record');
  for (const [T0, T1] of [[1234, 3999], [0, 500], [2500, 2501], [4001, 5600], [5000, 99999]]) {
    const { bytes, info } = cropBytes(src, T0, T1), got = rowsOf(m, bytes);
    const ref = whole.filter(r => r[0] >= info.first && r[0] <= info.last);
    assert.equal(got.length, ref.length, `${T0}-${T1} count`);
    // the first current sample has no voltage before it
    got.slice(1).forEach((r, i) => {
      for (const c of [1, 2, 3, 4, 5, 6, 7, 8, 9, 12]) assert.ok(Object.is(r[c], ref[i + 1][c]), `${T0}-${T1} row ${i + 1} col ${c}: ${r[c]} vs ${ref[i + 1][c]}`);
      assert.equal(r[0], i + 1);
    });
    // at most a pause of 3 points and 3 dropped samples later
    assert.ok(info.first >= T0 && info.first <= T0 + 5, `start ${T0} ${info.first}`);
    const end = Math.min(T1, whole[whole.length - 1][0]); // a pause at the end has no samples: 3 points
    assert.ok(info.last <= end && info.last >= end - 3, `end ${end} ${info.last}`);
  }
});

test('crop of the whole record gives the same rows and the same lost count', { skip: !have && 'wasm pkg not built' }, async () => {
  const m = await engine();
  const src = stream(6, 1000);
  const { bytes } = cropBytes(src, 0, 1e9);
  const c1 = new Float64Array(10), c2 = new Float64Array(10);
  const a = new m.Processor(400000, 0, 10, 0), b = new m.Processor(400000, 0, 10, 0);
  a.feed(src); b.feed(bytes); a.counters(c1); b.counters(c2);
  assert.equal(c2[4], c1[4]); assert.equal(c2[7], c1[7]); assert.equal(c2[8], c1[8]);
  assert.equal(bytes.length, src.length);
});

function rows(n, per, SPS = 400000) {
  const r = emptyRows(n); r.n = n;
  for (let i = 0; i < n; i++) {
    const gap = rnd() < 0.05, none = gap && rnd() < 0.5;
    r.t[i] = i * per / SPS; r.cnt[i] = none ? 0 : per - (gap ? 1 : 0); r.gapN[i] = gap ? 1 : 0; r.gaps[i] = gap ? 1 : 0; r.range[i] = Math.floor(rnd() * 3);
    const a = (rnd() - 0.3) * 1e-3, v = 3.3 + rnd() * 1e-3, w = a * v;
    r.a[i] = a; r.amin[i] = Math.fround(a - 1e-4); r.amax[i] = Math.fround(a + 2e-4); r.v[i] = v; r.vmin[i] = Math.fround(v - 1e-4); r.vmax[i] = Math.fround(v + 1e-4);
    r.p[i] = w; r.pmin[i] = w - 1e-6; r.pmax[i] = w + 1e-6;
  }
  return r;
}
test('downsample: min, max and weighted mean per step equal a scan of the rows', () => {
  const per = 4, n = 4000, r = rows(n, per), step = 40; // 10 kSPS from blocks of 4
  const d = downRows(r, 0, n, 400000 / step);
  assert.equal(d.n, n * per / step);
  const rr = step / per;
  for (let k = 0; k < d.n; k++) {
    let mn = Infinity, mx = -Infinity, sa = 0, sc = 0, gaps = 0, rg = -1, anyv = false;
    for (let i = k * rr; i < (k + 1) * rr; i++) {
      gaps += r.gapN[i]; rg = Math.max(rg, r.range[i]);
      if (r.cnt[i] > 0) { anyv = true; mn = Math.min(mn, r.amin[i]); mx = Math.max(mx, r.amax[i]); sa += r.a[i] * r.cnt[i]; sc += r.cnt[i]; }
    }
    assert.equal(d.gapN[k], gaps); assert.equal(d.range[k], rg); assert.equal(d.cnt[k], sc);
    if (anyv) { assert.ok(Object.is(d.amin[k], mn)); assert.ok(Object.is(d.amax[k], mx)); assert.ok(Math.abs(d.a[k] - sa / sc) <= 1e-15 * Math.abs(sa / sc) + 1e-18); }
  }
  // charge is kept: sum(mean * count) over the new rows equals the same over the old
  let q0 = 0, q1 = 0; for (let i = 0; i < n; i++) q0 += r.a[i] * r.cnt[i]; for (let k = 0; k < d.n; k++) q1 += d.a[k] * d.cnt[k];
  assert.ok(Math.abs(q0 - q1) <= 1e-12 * Math.abs(q0));
});
test('slice copies the rows asked for', () => {
  const r = rows(100, 4), s = sliceRows(r, 10, 30);
  assert.equal(s.n, 20); assert.equal(s.t[0], r.t[10]); assert.equal(s.amax[19], r.amax[29]); assert.equal(s.range[5], r.range[15]);
});

test('undo stack: push, undo, redo, a new action drops the redo tail, go to', () => {
  clearHistory();
  let x = 0; const set = (v, l) => { const o = x; x = v; push({ label: l, undo: () => (x = o), redo: () => (x = v) }); };
  set(1, 'one'); set(2, 'two'); set(3, 'three');
  assert.equal(undoLabel.value, 'three'); undo(); assert.equal(x, 2); undo(); assert.equal(x, 1);
  assert.ok(canRedo.value); redo(); assert.equal(x, 2);
  set(9, 'nine'); assert.equal(entries.value.length, 3); assert.ok(!canRedo.value);
  goTo(0); assert.equal(x, 0); assert.ok(!canUndo.value); goTo(3); assert.equal(x, 9); goTo(1); assert.equal(x, 1);
  assert.equal(done.value, 1);
});
test('undo stack: undo and redo do not record themselves, merge folds a burst, batch makes one entry', () => {
  clearHistory();
  let x = 0;
  const mv = v => { const o = x; x = v; push({ label: 'move', merge: 'mv', undo: () => (x = o), redo: () => (x = v) }); };
  mv(1); mv(2); mv(3);
  assert.equal(entries.value.length, 1); undo(); assert.equal(x, 0); redo(); assert.equal(x, 3);
  const n = entries.value.length; undo(); redo(); assert.equal(entries.value.length, n);
  clearHistory(); x = 0;
  batch('both', () => { push({ label: 'a', undo: () => (x -= 1), redo: () => (x += 1) }); x += 1; push({ label: 'b', undo: () => (x -= 10), redo: () => (x += 10) }); x += 10; });
  assert.equal(entries.value.length, 1); assert.equal(entries.value[0].label, 'both');
  undo(); assert.equal(x, 0); redo(); assert.equal(x, 11);
});
test('undo stack: a failing undo leaves the position where it was', () => {
  clearHistory();
  push({ label: 'bad', undo: () => { throw new Error('x'); }, redo: () => {} });
  assert.equal(undo(), false); assert.equal(done.value, 1);
});

import { cloudHint } from '../src/state/cloudhint.ts';
test('cloud hint: OneDrive, Dropbox, Google Drive and a G: drive are flagged, a local folder is not', () => {
  for (const s of ['C:\\Users\\a\\OneDrive\\Measurements', 'Dropbox', 'G:\\Other computers\\x', 'My Drive', 'g:/x', 'iCloud Drive', 'Google Drive']) assert.ok(cloudHint(s), s);
  for (const s of ['D:\\Measurements', 'Documents', 'C:\\data\\paproj', '', null]) assert.ok(!cloudHint(s), String(s));
  assert.ok(cloudHint('D:\\x', 'sleep-OneDrive.paproj'));
});
