// Zoomed in, a recording of any length shows every raw sample, at its own time, read from any place in the file.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { rawSpan, rawBins } from '../src/state/rawspan.ts';
import { lay } from '../src/state/lay.ts';
import { runJob } from '../src/engine/lab/core.ts';
import { AGG } from '../src/engine/lab/protocol.ts';
import { compile } from '../src/state/formula.ts';
import { ROW } from '../src/engine/row.ts';

const pkg = fileURLToPath(new URL('../src/engine/wasm/pkg/', import.meta.url)), skip = !existsSync(pkg + 'pa_wasm.js') && 'wasm pkg not built', SPS = 400_000;
const VOLT = [1, 5, 9, 13, 17, 21, 27, 33, 39, 45];
/** The unit's frames: 1 us a slot, a new current in every point, a lost stretch before frame `hole`, one slot not measured in 10 ms. */
function frame(seq, hole) {
  const n = 2048, b = new Uint8Array(64 + 3 * n), v = new DataView(b.buffer);
  v.setUint32(0, 0x31534150, true); v.setUint16(4, 1, true); v.setUint16(6, 64, true); v.setUint32(8, b.length, true); v.setUint32(12, seq, true); v.setUint32(16, 1, true);
  v.setUint32(20, seq * n, true); v.setUint16(24, n, true); v.setUint32(28, seq === hole ? 50_000 : 0, true); v.setUint32(40, 1_000_000, true); v.setUint32(52, 64, true); v.setUint32(56, 64 + 2 * n, true);
  for (let k = 0; k < n; k++) { const i = seq * n + k, volt = VOLT.includes(i % 50), p = Math.floor(i / 2.5); v.setUint16(64 + 2 * k, volt ? 20_000 : 21_000 + (p * 7919) % 30_000, true); b[64 + 2 * n + k] = (volt ? 3 : 0) | (!volt && i % 10_000 === 4002 ? 0x20 : 0); }
  return b;
}
const HEAD = new TextEncoder().encode('PACAP1\n{"app":"PowerAnalyzer"}\n');

test('which samples a view needs', () => {
  assert.equal(rawSpan(0, 240, 1200, 60), null); assert.equal(rawSpan(0, 1, 1200, 1), null);
  assert.deepEqual(rawSpan(2, 2.001, 1200, 60), { b0: 800_000, n: 401, per: 1 });
  const s = rawSpan(10, 10.1, 1200, 60); assert.equal(s.per, 11); assert.ok(s.b0 * 11 <= 4_000_000 && (s.b0 + s.n) * 11 > 4_040_000);
});
test('every sample of the view, the same from a place in the middle as from the front', { skip }, async () => {
  const m = await import(new URL('../src/engine/wasm/pkg/pa_wasm.js', import.meta.url).href); m.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') });
  const F = 900, HOLE = 500, body = Array.from({ length: F }, (_, i) => frame(i, HOLE)), blob = new Blob([HEAD, ...body]);
  // What each sample is, from the engine reading all of it one by one; and the places, as a recording keeps them.
  const p = new m.Processor(SPS, 0, 10, 0), buf = new Float64Array(ROW * 4096), want = new Map(), places = [], pl = new Float64Array(3); let bytes = 0;
  const take = () => { let k; while ((k = p.takeLive(buf)) > 0) for (let j = 0; j < k; j++) if (buf[j * ROW + 12] > 0) want.set(buf[j * ROW], [buf[j * ROW + 1], buf[j * ROW + 4]]); };
  body.forEach((f, i) => { const cut = i % 3 ? f.length : 777; for (const c of [f.subarray(0, cut), f.subarray(cut)]) { p.feed(c); bytes += c.length; if (i % 40 === 7) { p.place(pl); places.push({ byte: bytes - pl[2], run: pl[0], agg: pl[1] }); } } take(); }); p.finish(); take();
  const progs = ['I', 'V', 'P'].map(x => compile(x).prog), end = [...want.keys()].at(-1);
  let key = 0, seen = 0;
  for (const at of [100_000, 401_337, 409_600 + 5_000, 700_001, end - 300]) {
    const s = rawSpan(at / SPS, (at + 400) / SPS, 1200, 60), lo = s.b0, hi = s.b0 + s.n, near = places.filter(q => q.agg <= AGG * (lo - 20_000)).at(-1);
    const read = async n => (await runJob(m, { what: 'math', progs, cols: s.n, lo, hi, ahead: 0, dt: 1 / SPS, src: { kind: 'file', blob, key: `k${++key}`, shift: 0, near: n } }, async () => {})).math;
    const a = await read(undefined), b = await read(near); assert.ok(near, 'a place before it');
    for (let i = 0; i < s.n; i++) {
      const w = want.get(lo + i);
      for (const x of [a, b]) if (w) { assert.ok(Math.abs(x[0].mn[i] - w[0]) <= 1e-12 && x[0].mn[i] === x[0].mx[i], `${lo + i}: ${x[0].mn[i]} ${w[0]}`); assert.ok(Math.abs(x[1].mn[i] - w[1]) < 1e-9); seen++; } else assert.ok(Number.isNaN(x[0].mn[i]), `${lo + i}`);
    }
    // Into the plot's columns: each sample stands in its own.
    const n = 1200, col = 400 / n, d = () => ({ mn: new Float64Array(n).fill(NaN), mx: new Float64Array(n).fill(NaN) }), w = { amps: d(), volts: d(), watts: d(), gaps: new Uint8Array(n) };
    lay(rawBins(b, s, { t: [0], n: 0, rate: 1, gaps: [], gapN: [], range: [], find: () => 0 }), at, col, n, w);
    assert.equal(w.amps.mn.filter(x => x === x).length, Array.from({ length: 400 }, (_, i) => want.has(at + i)).filter(Boolean).length);
  }
  assert.ok(seen > 2500, `${seen}`);
});
test('laid in, the range strip is that of the samples, not of the long rows', () => {
  const n = 10, nan = () => new Float64Array(n).fill(NaN), w = { amps: { mn: nan(), mx: nan() }, volts: { mn: nan(), mx: nan() }, watts: { mn: nan(), mx: nan() }, gaps: new Uint8Array(n), range: new Int8Array(n).fill(1) };
  const r = Int8Array.of(0, 0, 0, 0, 0, 0, 2, 2, -1, 2, 2, 2, 2), y = new Float64Array(r.length * 6).fill(1);
  lay({ b0: 97, n: r.length, per: 1, y, g: new Uint8Array(r.length), from: 0, r }, 100, 1, n, w);
  assert.deepEqual([...w.range], [0, 0, 0, 2, 2, -1, 2, 2, 2, 2]);
  assert.deepEqual(w.before, [0, 1 / 400000]);
  lay({ b0: 97, n: r.length, per: 1, y, g: new Uint8Array(r.length), from: 0 }, 100, 1, n, w); // a source without a range leaves it
  assert.equal(w.range[3], 2);
});
