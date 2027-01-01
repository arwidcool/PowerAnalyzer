// A long recording at a picked rate, zoomed in: the part shown is read to its right edge, with the bytes a second the unit sends. By the app's own code.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { REC_BPS } from '../src/state/diskroom.ts';

const N = 2048, sleep = ms => new Promise(r => setTimeout(r, ms));
/** A frame of today's packing: 1 000 000 samples a second, 10 mA in MID at 3.3 V. */
function frame(s) {
  const b = new Uint8Array(64 + 3 * N), v = new DataView(b.buffer);
  v.setUint32(0, 0x31534150, true); v.setUint16(4, 1, true); v.setUint16(6, 64, true); v.setUint32(8, b.length, true); v.setUint32(12, s, true); v.setUint32(20, s * N, true);
  v.setUint16(24, N, true); v.setUint32(40, 1_000_000, true); v.setUint32(52, 64, true); v.setUint32(56, 64 + 2 * N, true);
  for (let k = 0; k < N; k++) { const volt = k % 10 === 3 || k % 10 === 7; v.setUint16(64 + 2 * k, volt ? 13320 : 11800, true); b[64 + 2 * N + k] = volt ? 3 : 1; }
  return b;
}
test('zoomed in at 100,000 a second: no part of the view stays empty', { skip: !built && 'wasm pkg not built', timeout: 120_000 }, async () => {
  await state();
  const { newCapture, addTab, tabs, MAGIC } = await import('../src/state/capture.ts');
  const { layPicked } = await import('../src/state/recview.ts');
  const { liveRate, liveAvg } = await import('../src/state/stream.ts');
  const all = Array.from({ length: 2700 }, (_, s) => frame(s)), head = MAGIC + JSON.stringify({ app: 'PowerAnalyzer', version: 't', unit: 'u', started: '2026-12-01T00:00:00.000Z', setV: 3.3, limitA: 1 }) + '\n';
  const cap = await newCapture('long', 12e9); // rows as long as those of an hour
  cap.push(new TextEncoder().encode(head)); for (const f of all) cap.push(f); cap.end(); cap.source = new Blob([head, ...all]);
  const id = addTab(cap), tab = tabs.value.find(t => t.id === id), n = 1500;
  liveRate.value = 100_000; liveAvg.value = 1;
  const draw = () => { const w = cap.cols(1, 4, n); layPicked(tab, 1, 4, n, w); return w.amps.mx; };
  let y = draw(); for (let i = 0; i < 200 && !(y[10] === y[10]); i++) { await sleep(50); y = draw(); }
  assert.ok(Math.abs(y[10] - 0.010) < 0.002, `${y[10]}`);
  assert.equal([...y].filter(x => x !== x).length, 0, 'empty columns');
});
test('the time a disk holds goes by the bytes a second the unit sends', () => {
  const sent = (64 + 3 * N) / (N / 1e6);
  assert.ok(REC_BPS >= sent && REC_BPS < 1.02 * sent, `${REC_BPS}, sent ${sent}`);
});
