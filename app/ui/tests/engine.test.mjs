// The built WASM engine (ui/src/engine/wasm/pkg) fed real-scale PAS1 frames from the demo encoder.
// Skips when the pkg is not built (node scripts/ui.mjs builds it first).
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { ROW } from '../src/engine/row.ts';

const pkg = fileURLToPath(new URL('../src/engine/wasm/pkg/', import.meta.url));
const have = existsSync(pkg + 'pa_wasm.js');

// Minimal PAS1 frame: 64 B header, n codes (u16), n flags (u8). Layout: crates/pa-proto Header::parse.
function frame(seq, first, codes, flags) {
  const n = codes.length, codesOff = 64, flagsOff = 64 + 2 * n, total = flagsOff + n;
  const b = new Uint8Array(total), v = new DataView(b.buffer);
  v.setUint32(0, 0x31534150, true); v.setUint16(4, 1, true); v.setUint16(6, 64, true); v.setUint32(8, total, true);
  v.setUint32(12, seq, true); v.setUint32(20, first, true); v.setUint16(24, n, true); v.setUint32(40, 800000, true);
  v.setUint32(52, codesOff, true); v.setUint32(56, flagsOff, true);
  codes.forEach((c, k) => v.setUint16(codesOff + 2 * k, c, true));
  b.set(flags, flagsOff);
  return b;
}

test('engine decodes frames and counts every point', { skip: !have && 'wasm pkg not built' }, async () => {
  const m = await import(new URL('../src/engine/wasm/pkg/pa_wasm.js', import.meta.url).href);
  m.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') });
  const p = new m.Processor(400000, 0, 400000, 0);
  const codes = [], flags = [];
  for (let k = 0; k < 1000; k++) { codes.push(k % 2 ? 20000 : 21000); flags.push(k % 2 ? 3 : 0); } // V, LOW pairs
  p.feed(frame(0, 0, codes, flags));
  p.feed(frame(1, 1000, codes, flags));
  const c = new Float64Array(10); p.counters(c);
  assert.equal(c[0], 2);   // frames
  // order: frames, idle, good, bad, lost, resync, seqGap, valid, drop, blank
  assert.equal(c[4], 0);    // lost
  assert.equal(c[6], 0);    // sequence gaps
  assert.equal(c[7], 2000); // valid
  const rows = new Float64Array(18 * 4096); const n = p.takeLive(rows);
  assert.equal(n, 1000);   // one point per current sample
  assert.equal(rows[7], 0);       // first point: no voltage yet. Nothing was lost,
  assert.equal(rows[12], 0);      // and it has no value, never a guessed one
  assert.equal(rows[18 + 7], 0);   // every later point pairs
  assert.equal(p.totals(new Float64Array(8)), undefined);
});

test('window mean power = sum(row P * N) / sum(N) = totals mean power, not mean V x mean I', { skip: !have && 'wasm pkg not built' }, async () => {
  const m = await import(new URL('../src/engine/wasm/pkg/pa_wasm.js', import.meta.url).href);
  m.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') });
  const p = new m.Processor(100000, 1, 400000, 0); // live rows of 4 points, mean
  const codes = [], flags = [];
  for (let k = 0; k < 996; k++) { const j = k >> 1; codes.push(k % 2 ? 15000 + (j * 7919) % 20000 : 20000 + (j * 104729) % 30000); flags.push(k % 2 ? 3 : 0); }
  for (let k = 10; k < 100; k++) flags[k] = k % 2 ? 0x13 : 0x10; // dropped samples: a long run is a gap, unequal rows. A pause of 4 slots before it: 500 points
  p.feed(frame(0, 0, codes, flags));
  const rows = new Float64Array(18 * 4096); const n = p.takeLive(rows);
  let sp = 0, sn = 0, sa = 0, sv = 0, gaps = 0;
  for (let r = 0; r < n; r++) { const o = r * 18; sp += rows[o + 9] * rows[o + 12]; sa += rows[o + 1] * rows[o + 12]; sv += rows[o + 4] * rows[o + 12]; sn += rows[o + 12]; gaps += Math.floor(rows[o + 7]); }  // the part after the point says why, never how many
  const t = new Float64Array(16); p.totals(t);
  assert.equal(t[9], sn);                                  // valid samples
  assert.ok(Math.abs(sp / sn - t[8]) <= 1e-12 * Math.abs(t[8]));
  assert.ok(Math.abs(sa / sn - t[0]) <= 1e-12 * Math.abs(t[0]));
  assert.ok(Math.abs(sv / sn - t[4]) <= 1e-12 * Math.abs(t[4]));
  assert.ok(Math.abs(t[8] - t[0] * t[4]) > 1e-6 * Math.abs(t[8]));  // product of means is a different, wrong number
  assert.ok(gaps >= 1 && t[7] === gaps);
});

test('every raw sample is in exactly one row, also the last short block', { skip: !have && 'wasm pkg not built' }, async () => {
  const m = await import(new URL('../src/engine/wasm/pkg/pa_wasm.js', import.meta.url).href);
  m.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') });
  for (const [rate, frames, bad] of [[400000, 3, 0], [100000, 3, 0], [57142, 7, 0], [1000, 5, 0], [10, 3, 0], [57142, 7, 200]]) {
    const p = new m.Processor(rate, 1, rate, 1); p.setRecord(true);
    for (let s = 0; s < frames; s++) {
      const n = s === frames - 1 ? 998 : 1000, codes = [], flags = [];
      for (let k = 0; k < n; k++) { codes.push(k % 2 ? 15000 + (k * 7919) % 20000 : 20000); flags.push((k % 2 ? 3 : 0) | (s === frames - 1 && k >= n - bad ? 0x10 : 0)); }
      p.feed(frame(s, s * 1000, codes, flags));
    }
    p.finish(); p.finish();   // a second end adds nothing
    const t = new Float64Array(16); p.totals(t);
    for (const take of ['takeLive', 'takeRecord']) {
      const rows = new Float64Array(ROW * 4096); const k = p[take](rows);
      let n = 0, sa = 0, sp = 0, gaps = 0, fa = 0, fp = 0, last = -1;
      for (let r = 0; r < k; r++) { const o = r * ROW; assert.ok(rows[o] > last); last = rows[o]; n += rows[o + 12]; sa += rows[o + 1] * rows[o + 12]; sp += rows[o + 9] * rows[o + 12]; gaps += Math.trunc(Math.abs(rows[o + 7])); fa += rows[o + 16]; fp += rows[o + 17]; }
      const why = `${take} ${rate}: ${n} of ${t[9]}`;
      assert.equal(n, t[9], why); assert.equal(gaps, t[7], why);
      assert.ok(Math.abs((sa + fa) / 4e5 - t[5]) <= 1e-12 * Math.abs(t[5]), why); assert.ok(Math.abs((sp + fp) / 4e5 - t[6]) <= 1e-12 * Math.abs(t[6]), why);
      assert.equal(p[take](rows), 0);
    }
  }
});
