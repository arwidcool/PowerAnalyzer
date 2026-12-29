// "Load only": off it changes nothing. On it moves the current alone, never a time, a voltage or a mark, and the measured one is still there.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { csvSettings } from '../src/state/csvhead.ts';
import { alone, setAloneHere } from '../src/engine/alone.ts';
import { ROW } from '../src/engine/row.ts';

const pkg = fileURLToPath(new URL('../src/engine/wasm/pkg/', import.meta.url)), skip = !existsSync(pkg + 'pa_wasm.js') && 'wasm pkg not built';
const TURNS = 18, N = 2048, SPS = 400_000;
/** Frames as a unit with its correction sends them: LOW, 3.3 V, 1 us a slot. `ua(t)`: the current at t us. */
function stream(frames, ua) {
  const out = [];
  for (let s = 0; s < frames; s++) {
    const b = new Uint8Array(64 + 3 * N), v = new DataView(b.buffer), turn = s & 1 ? -1 : (s >> 1) & 7;
    v.setUint32(0, 0x31534150, true); v.setUint16(4, 1, true); v.setUint16(6, 64, true); v.setUint32(8, b.length, true); v.setUint32(12, s, true); v.setUint32(20, s * N, true);
    v.setUint16(24, N, true); v.setUint16(26, 0x58, true); v.setUint32(40, 1_000_000, true); v.setUint32(52, 64, true); v.setUint32(56, 64 + 2 * N, true);
    const g = turn === 7 ? 43934 : 0; b[49] = g & 255; b[50] = g >> 8 & 255; b[51] = g >> 16 & 255;
    for (let k = 0; k < N; k++) {
      const volt = k % 10 === 3 || k % 10 === 7, t = s * N + k;
      v.setUint16(64 + 2 * k, volt ? 13320 : Math.round(1313 + ua(t) * 104.86 + ((t * 7919) % 13) - 6), true); b[64 + 2 * N + k] = volt ? 3 : 0;
    }
    out.push(b);
  }
  return out;
}
const bump = t => { const x = (t - 60_000) / 1000; return x > 0 && x < 3 ? 100 * Math.sin(Math.PI * x / 3) ** 2 : 0; };
async function read(set) {
  const m = await import(new URL('../src/engine/wasm/pkg/pa_wasm.js', import.meta.url).href); m.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') });
  const p = new m.Processor(SPS, 0, 10, 0), buf = new Float64Array(ROW * 4096), rows = []; set(p);
  for (const b of stream(TURNS * 4, bump)) p.feed(b);
  p.finish(); for (let k; (k = p.takeLive(buf)) > 0;) rows.push(buf.slice(0, k * ROW));
  return rows.flatMap(r => [...r]);
}
const col = (r, c) => r.filter((_, i) => i % ROW === c), sum = x => x.reduce((a, b) => a + b, 0);

test('off, every number is the same', { skip }, async () => {
  setAloneHere(null);
  const a = await read(() => {});
  assert.deepEqual(await read(p => alone(p)), a);
  assert.deepEqual(await read(p => p.setAlone(false, 0)), a);
});
test('on, only the current moves and its charge stays', { skip }, async () => {
  const a = await read(() => {});
  setAloneHere(0); const b = await read(p => alone(p)); setAloneHere(null);
  assert.equal(a.length, b.length);
  for (const c of [0, 4, 7, 8, 12, 13, 14, 15]) assert.deepEqual(col(b, c), col(a, c), `column ${c}`);
  const x = col(a, 1), y = col(b, 1), most = Math.max(...y.map((v, i) => Math.abs(v - x[i])));
  assert.ok(most > 20e-6, `${most}`);
  assert.ok(Math.abs(sum(y) - sum(x)) / SPS < 2e-9, `${(sum(y) - sum(x)) / SPS}`);
});
test('without the correction it is as measured, on or off', { skip }, async () => {
  const a = await read(p => p.setPlain(true)), b = await read(p => { p.setPlain(true); p.setAlone(true, 1e-4); });
  assert.deepEqual(b, a);
});
test('a CSV says it', () => {
  assert.match(csvSettings(null, 400000, 0, 1, false, 0), /Correction: On, load only\n/);
  assert.match(csvSettings(null, 400000, 0, 1, false, 100), /Correction: On, load only, 100 uF on the output\n/);
  assert.match(csvSettings(null, 400000, 0, 1, true, 100), /Correction: Off, current as measured\n/);
});
