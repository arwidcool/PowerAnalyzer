// A still view reads its samples again from the raw bytes (engine/live/detail.ts): from the middle of a stream it must
// give the same points, times and figures as decoding everything from the start.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';

const pkg = fileURLToPath(new URL('../src/engine/wasm/pkg/', import.meta.url)), have = existsSync(pkg + 'pa_wasm.js');
const SPS = 400_000, ROW = 18, N = 4096;
const { readBins, readSpan, WARM } = await import('../src/engine/live/detail.ts');

function frame(seq, first) {
  const total = 64 + 3 * N, b = new Uint8Array(total), v = new DataView(b.buffer);
  v.setUint32(0, 0x31534150, true); v.setUint16(4, 1, true); v.setUint16(6, 64, true); v.setUint32(8, total, true);
  v.setUint32(12, seq, true); v.setUint32(20, first, true); v.setUint16(24, N, true); v.setUint32(40, 800000, true);
  v.setUint32(52, 64, true); v.setUint32(56, 64 + 2 * N, true);
  for (let k = 0; k < N; k++) {
    const s = first + k, volt = s & 1;
    v.setUint16(64 + 2 * k, volt ? 20000 : 21000 + Math.round(3000 * Math.sin(s / 700)) + (s * 7919) % 97, true);
    b[64 + 2 * N + k] = volt ? 3 : 0;
  }
  return b;
}

test('a zoom and a selection hold every sample, at its own time', { skip: !have && 'wasm pkg not built' }, async () => {
  const m = await import(new URL('../src/engine/wasm/pkg/pa_wasm.js', import.meta.url).href);
  m.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') });
  const FR = N / 2 / SPS, frames = Array.from({ length: 200 }, (_, s) => frame(s, s * N)); // about 1 s
  const all = new m.Processor(SPS, 0, SPS, 0), buf = new Float64Array(ROW * 4096), t = [], a = [];
  for (const f of frames) { all.feed(f); for (let k; (k = all.takeLive(buf)) > 0;) for (let j = 0; j < k; j++) { t.push(buf[j * ROW]); a.push(buf[j * ROW + 12] > 0 ? buf[j * ROW + 1] : NaN); } }
  const t0 = 0.61, t1 = 0.612, at = Math.floor((t0 - WARM) / FR), parts = frames.slice(at, Math.ceil(t1 / FR) + 2);
  const seq = s => all.seqTime(s), yes = () => true;

  const b = await readBins(m, parts, { t0, t1, per: 1, rate: SPS, avg: 1 }, t0, seq, yes);
  let same = 0;
  for (let i = 0; i < t.length; i++) {
    const k = Math.round(t[i]) - b.b0; if (t[i] < t0 * SPS || t[i] > t1 * SPS) continue;
    assert.ok(Math.abs(b.y[k * 6] - a[i]) < 1e-12, `sample ${t[i]}: ${b.y[k * 6]} is not ${a[i]}`); same++;
  }
  assert.ok(same >= 800, `${same} points in 2 ms, not one every 2.5 us`);

  const s0 = 0.6102, s1 = 0.6111, f = await readSpan(m, parts, s0, s1, seq, yes);
  const want = a.filter((_, i) => t[i] >= s0 * SPS && t[i] <= s1 * SPS), mean = want.reduce((x, y) => x + y) / want.length;
  assert.equal(f.n, want.length);
  assert.ok(Math.abs(f.a[0] - mean) < 1e-12);
  assert.equal(f.a[1], Math.min(...want)); assert.equal(f.a[2], Math.max(...want));

  assert.equal(await readBins(m, parts, { t0, t1, per: 1, rate: SPS, avg: 1 }, t0, () => NaN, yes), null); // frames too old to place
  assert.equal(await readSpan(m, parts, s0, s1, seq, () => false), null); // stopped
});
