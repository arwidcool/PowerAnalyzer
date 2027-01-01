// A recording of means: from raw frames through the engine into the file and back, nothing lost and nothing made up.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { encodeRows, rowsHead, rowsEnd, rowsSeconds, RowReader, ROW_FILE, REC_RATES, rateHint, rateName } from '../src/state/rowfile.ts';
import { ROW } from '../src/engine/row.ts';
import { headerBytes } from '../src/state/headbytes.ts';

const pkg = fileURLToPath(new URL('../src/engine/wasm/pkg/', import.meta.url)), have = existsSync(pkg + 'pa_wasm.js');
const near = (a, b, e = 1e-12) => assert.ok(a === b || Math.abs(a - b) <= e * Math.abs(b), `${a} ${b}`);
function frame(seq, first, n, code) {
  const total = 64 + 3 * n, b = new Uint8Array(total), v = new DataView(b.buffer);
  v.setUint32(0, 0x31534150, true); v.setUint16(4, 1, true); v.setUint16(6, 64, true); v.setUint32(8, total, true);
  v.setUint32(12, seq, true); v.setUint32(20, first >>> 0, true); v.setUint16(24, n, true); v.setUint32(40, 800000, true); v.setUint32(52, 64, true); v.setUint32(56, 64 + 2 * n, true);
  for (let k = 0; k < n; k++) { const [c, f] = code(seq * n + k); v.setUint16(64 + 2 * k, c, true); b[64 + 2 * n + k] = f; }
  return b;
}
/** Voltage and LOW current in turn, spikes, a run of lost samples now and then. */
const code = i => { const j = i >> 1, lost = j % 9001 < 200 ? 0x10 : 0; return i % 2 ? [15000 + (j * 7919) % 20000 + (j % 5003 === 7 ? 9000 : 0), 3 | lost] : [20000 + (j * 104729) % 30000, lost]; };

async function run(rate, frames, first = 0, skip = -1) {
  const m = await import(new URL('../src/engine/wasm/pkg/pa_wasm.js', import.meta.url).href);
  m.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') });
  const p = new m.Processor(rate, 1, 10, 0), buf = new Float64Array(ROW * 4096), rows = [], file = [];
  const take = () => { let k; while ((k = p.takeLive(buf)) > 0) { rows.push(...Array.from({ length: k }, (_, i) => buf.slice(i * ROW, (i + 1) * ROW))); file.push(encodeRows(buf, k)); } };
  for (let s = 0; s < frames; s++) { if (s !== skip) p.feed(frame(s, first + s * 2000, 2000, code)); take(); }
  p.finish(); take();
  const t = new Float64Array(16), c = new Float64Array(10); p.totals(t); p.counters(c);
  return { rows, t, c, bytes: new Uint8Array(Buffer.concat(file)) };
}
function back(bytes, h, join, step = 1000) {
  const rows = [], r = new RowReader(h.every, join, (b, k) => { for (let i = 0; i < k; i++) rows.push(b.slice(i * ROW, (i + 1) * ROW)); });
  for (let o = 0; o < bytes.length; o += step) r.feed(bytes.subarray(o, o + step));
  r.end();
  return { rows, r };
}

test('charge, energy, counts, min and max are those of every raw sample, at every rate and however many blocks a row holds', { skip: !have }, async () => {
  for (const rate of REC_RATES.slice(1)) {
    const x = await run(rate, 400, 0, 150), h = { ...rowsHead(rate), counters: Array.from(x.c), rms: [x.t[3], x.t[14], x.t[15]] };
    assert.equal(x.bytes.length, x.rows.length * ROW_FILE);
    assert.ok(x.t[7] > 5000, `lost ${x.t[7]} ${x.c}`);
    for (const join of [1, 3, 7]) {
      const { rows, r } = back(x.bytes, h, join, 777), t = r.totals(h);
      assert.ok(rows.length >= Math.ceil(x.rows.length / join) && rows.length <= Math.ceil(x.rows.length / join) + 1);
      for (const i of [0, 3, 4, 5, 6, 8, 14, 15]) near(t[i], x.t[i], 1e-11);
      for (const i of [7, 9]) assert.equal(t[i], x.t[i]);
      for (const i of [1, 2, 10, 11, 12, 13]) assert.equal(t[i], Math.fround(x.t[i]));
      assert.equal(r.counters(h)[4], x.c[4]);
      let q = 0, n = 0, g = 0, fill = 0,  hi = -Infinity, last = -1;
      for (const w of rows) { q += w[1] * w[12]; n += w[12]; const gw = Math.trunc(Math.abs(w[7])); g += gw; fill += w[16]; if (w[12]) hi = Math.max(hi, w[3]); assert.ok(w[0] > last); last = w[0]; }
      near((q + fill) / 4e5, x.t[5], 1e-11); assert.equal(n, x.t[9]); assert.equal(g, x.t[7]); assert.equal(hi, Math.fround(x.t[2]));
    }
  }
});
test('one block to a row gives the engine rows back', { skip: !have }, async () => {
  const x = await run(1000, 60), { rows } = back(x.bytes, rowsHead(1000), 1);
  assert.equal(rows.length, x.rows.length);
  rows.forEach((w, i) => w.forEach((v, c) => { if (w[12] || [0, 7, 8, 12, 13, 14, 15, 16, 17].includes(c)) near(v, [2, 3, 5, 6, 10, 11].includes(c) ? Math.fround(x.rows[i][c]) : x.rows[i][c], 1e-15); }));
});
test('the unit starts its sample numbers over: time goes on', { skip: !have }, async () => {
  const x = await run(1000, 60, 2 ** 32 - 40000), y = await run(1000, 60);
  assert.equal(x.rows.length, y.rows.length); near(x.t[1], y.t[1]); near(x.t[0], y.t[0]); assert.equal(x.t[9], y.t[9]);
  near(x.t[5], y.t[5], 1e-4); // how long a pause was is taken from the sample's number (pair.rs)
  assert.equal(x.rows.at(-1)[0] - x.rows[0][0], y.rows.at(-1)[0] - y.rows[0][0]);
});
test('a file cut by a crash ends at its last whole block', { skip: !have }, async () => {
  const x = await run(1000, 60), head = headerBytes({ app: 'PowerAnalyzer', rows: rowsHead(1000) }), hl = head.length;
  assert.equal(new TextDecoder().decode(head.subarray(0, 7)), 'PACAV1\n');
  const e = rowsEnd(head, hl, hl + 10 * ROW_FILE + 33);
  assert.deepEqual(e, { end: hl + 10 * ROW_FILE, every: 400 });
  near(rowsSeconds(x.bytes.subarray(0, 88), x.bytes.subarray(9 * 88, 880), 400), 0.01);
  assert.equal(rowsEnd(headerBytes({ app: 'PowerAnalyzer' }), 30, 99), null);
  const { rows, r } = back(x.bytes.subarray(0, 913), rowsHead(1000), 1);
  assert.equal(rows.length, 10); assert.ok(isNaN(r.counters(rowsHead(1000))[4]), 'lost is not known, not 0');
});
test('a row has as many numbers as in the engine', { skip: !have }, async () => {
  const m = await import(new URL('../src/engine/wasm/pkg/pa_wasm.js', import.meta.url).href);
  m.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') });
  const p = new m.Processor(1000, 1, 10, 0);
  for (let s = 0; s < 60; s++) p.feed(frame(s, s * 2000, 2000, code));
  // as many rows as fit: one number short of ten rows gives nine
  assert.equal(p.takeLive(new Float64Array(100 * ROW)), 100);
  assert.equal(p.takeLive(new Float64Array(10 * ROW - 1)), 9);
});
test('lost, skipped, not measured and current-only stay apart, joined or not', () => {
  const K = 1 / 4096, row = (t, n, gaps, rg, lost, skip, un) => [t, 1, 1, 1, 2, 2, 2, gaps, rg, 2, 2, 2, n, lost, skip, un, 0, 0];
  const src = [row(0, 400, 0, 1, 0, 0, 0), row(400, 399, 0, 1, 0, 0, 1), row(800, 300, 100, 1, 100, 0, 0), row(1200, 300, 100 + K, 1, 0, 0, 100), row(1600, 300, 100 + 2 * K, 1, 0, 100, 0),
    row(2000, 300, -100, 1, 0, 0, 100), row(2400, 0, 0, -1, 0, 0, 400), row(2800, 0, 0, -2, 0, 400, 0), row(3200, 0, 400, 0, 400, 0, 0)];
  src[1][16] = 5; src[1][17] = 6; src[6][16] = 7; // what their pauses count
  const bytes = encodeRows(new Float64Array(src.flat()), src.length);
  const { rows, r } = back(bytes, rowsHead(1000), 1), pick = w => [w[7], w[8], w[12], w[13], w[14], w[15]];
  assert.deepEqual(rows.map(pick), src.map(pick));
  const t = r.totals(rowsHead(1000)); near(t[5], (1999 + 12) / 4e5); near(t[6], (2 * 1999 + 6) / 4e5);
  assert.deepEqual(rows.map(w => w[16]), [0, 5, 0, 0, 0, 0, 7, 0, 0]);
  const two = back(bytes, rowsHead(1000), 3).rows;
  assert.deepEqual(two.map(w => [w[7], w[13], w[14], w[15], w[16]]), [[100, 100, 0, 1, 5], [300 + K, 0, 100, 200, 0], [400, 400, 400, 400, 7]]);
});
test('names', () => { assert.deepEqual(REC_RATES.map(rateName), ['400 kSPS', '10 k means', '1 k means', '100 means']); assert.equal(rateHint(1000), 'Mean, min and max, 1000 a second. 7.6 GB a day.'); });
test('a long hole keeps its number of lost samples', () => {
  // 3 s without samples, as after a lost link: all of them stand in the row behind it.
  const row = (t, n, lost) => [t, 1, 1, 1, 2, 2, 2, lost, n ? 1 : 0, 2, 2, 2, n, lost, 0, 0, 0, 0], src = [row(0, 400, 0), row(1_200_400, 300, 1_200_100), row(1_200_800, 400, 0), row(1_201_200, 0, 65_536)];
  const { rows, r } = back(encodeRows(new Float64Array(src.flat()), src.length), rowsHead(1000), 1);
  assert.deepEqual(rows.map(w => [w[7], w[12], w[13]]), [[0, 400, 0], [1_200_100, 300, 1_200_100], [0, 400, 0], [65_536, 0, 65_536]]);
  assert.equal(r.totals(rowsHead(1000))[7], 1_265_636);
});
