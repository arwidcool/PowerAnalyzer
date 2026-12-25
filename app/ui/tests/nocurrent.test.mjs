// The engine's rows while only the current has no value: negative gap count, real voltage, no current weight.
import test from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
const pkg = new URL('../src/engine/wasm/pkg/', import.meta.url), have = existsSync(new URL('pa_wasm_bg.wasm', pkg));
test('no current value: the row says so and keeps its voltage', { skip: !have && 'wasm pkg not built' }, async () => {
  const m = await import(new URL('pa_wasm.js', pkg).href); m.initSync({ module: readFileSync(new URL('pa_wasm_bg.wasm', pkg)) });
  const N = 400, b = new Uint8Array(64 + N * 3), d = new DataView(b.buffer);
  d.setUint32(0, 0x31534150, true); d.setUint16(4, 1, true); d.setUint16(6, 64, true); d.setUint32(8, b.length, true);
  d.setUint16(24, N, true); d.setUint16(26, 0x40, true); d.setUint32(40, 800000, true); d.setUint32(52, 64, true); d.setUint32(56, 64 + 2 * N, true); d.setInt32(60, -(2 ** 31), true);
  for (let k = 0; k < N; k++) { d.setUint16(64 + 2 * k, 20000, true); b[64 + 2 * N + k] = k % 2 ? 0 : 3; }
  const p = new m.Processor(10000, 1, 400000, 0); p.feed(b); p.finish();
  const rows = new Float64Array(18 * 64), n = p.takeLive(rows);
  assert.equal(n, 5);
  assert.equal(rows[7], -40); assert.equal(rows[12], 0); assert.ok(rows[4] > 1 && rows[5] > 1);
});
