// A recording until Stop, longer than its rows have room for: they are joined two and two while it runs. Memory stays, and every figure is
// that of the same samples opened from a file, whose length is known. By the app's own code.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';

const N = 2048;
/** Today's packing, LOW to HIGH in turns, a spike of one sample every 1.3 s, 5 frames lost at 8 s. */
function frame(s) {
  const b = new Uint8Array(64 + 3 * N), v = new DataView(b.buffer), r = (s >> 9) % 3;
  v.setUint32(0, 0x31534150, true); v.setUint16(4, 1, true); v.setUint16(6, 64, true); v.setUint32(8, b.length, true); v.setUint32(12, s, true); v.setUint32(20, s * N, true);
  v.setUint16(24, N, true); v.setUint32(40, 1_000_000, true); v.setUint32(52, 64, true); v.setUint32(56, 64 + 2 * N, true);
  if (s === 3911) v.setUint32(28, 5 * N, true);
  for (let k = 0; k < N; k++) {
    const volt = k % 10 === 3 || k % 10 === 7, c = volt ? 13320 + s % 7 : 11800 + (k * 7919 + s * 31) % 97 + (s % 650 === 300 && k === 1000 ? 20000 : 0);
    v.setUint16(64 + 2 * k, c, true); b[64 + 2 * N + k] = volt ? 3 : r;
  }
  return b;
}
test('longer than the rows have room for: same figures, same lows and peaks, memory stays', { skip: !built && 'wasm pkg not built', timeout: 170_000 }, async () => {
  await state();
  const { newCapture, MAX_ROWS } = await import('../src/state/capture.ts');
  const head = { app: 'PowerAnalyzer', version: 't', unit: 'u', started: '2026-12-01T00:00:00.000Z', setV: 3.3, limitA: 1 };
  const run = await newCapture('run', 1), file = await newCapture('file', 2.43e6 * 19); // 400,000 rows a second, 100,000
  run.open = true; run.start(head); file.start(head);
  let most = 0;
  for (let s = 0; s < 8800; s++) { if (s >= 3906 && s < 3911) continue; const f = frame(s); run.push(f); file.push(f); most = Math.max(most, run.n); }
  run.end(); file.end();
  assert.ok(most <= MAX_ROWS + 20_000 && run.t.length < 2.2e6, `${most} rows, room for ${run.t.length}`);
  assert.equal(run.rate, file.rate); assert.ok(Math.abs(run.n - file.n) <= 2, `${run.n} rows, ${file.n}`);
  const near = (a, b, what) => assert.ok(Math.abs(a - b) <= 1e-9 * Math.max(1e-6, Math.abs(b)), `${what}: ${a}, from the file ${b}`);
  for (const [a, b] of [[0, 18.1], [1, 1.5], [7.9, 8.2], [12.00001, 17.3]]) {
    const x = run.cols(a, b, 700), y = file.cols(a, b, 700);
    for (const k of ['a', 'v', 'p']) for (let i = 0; i < 3; i++) near(x.stats[k][i], y.stats[k][i], `${k}[${i}] of ${a} to ${b}`);
    for (const k of ['dur', 'n', 'gaps', 'lost', 'q', 'e', 'fine']) near(x.stats[k], y.stats[k], `${k} of ${a} to ${b}`);
    assert.deepEqual([...x.amps.mx], [...y.amps.mx]); assert.deepEqual([...x.gaps], [...y.gaps]);
  }
  assert.deepEqual([...run.totals], [...file.totals]);
});
test('Record until stopped, 70 s: its tab has no more rows than it has room for', { skip: !built && 'wasm pkg not built', timeout: 170_000 }, async () => {
  await state();
  const S = await import('../src/state/stream.ts'), R = await import('../src/state/record.ts'), { tabs, MAX_ROWS } = await import('../src/state/capture.ts');
  const make = document.createElement; URL.createObjectURL = () => 'blob:x'; document.createElement = n => Object.assign(make(n), { click() {} });
  Object.defineProperty(globalThis.navigator, 'storage', { configurable: true, value: undefined });
  S.link.value = { id: 1, kind: 'device', where: 'x', onStream: () => () => {}, close() {}, async scpi() { return ''; } };
  R.recMode.value = 'manual'; R.setRecRate(0);
  await R.startRecording(); assert.ok(R.rec.value, R.recError.value);
  const f = frame(0), v = new DataView(f.buffer);
  for (let s = 0; s * N < 70e6; s++) { v.setUint32(12, s, true); v.setUint32(20, s * N, true); R.recordBytes(f); }
  await R.stopRecording();
  const c = tabs.value.at(-1).cap;
  assert.ok(Math.abs(c.t1 - 70) < 0.01 && c.n <= MAX_ROWS && c.n > MAX_ROWS / 4, `${c.n} rows of ${c.t1} s`);
});
