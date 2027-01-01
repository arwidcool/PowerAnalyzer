// A recording brought back by Undo shows the current as "Load only" says now, and the Selections table keeps its columns. By the app's own code.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';

localStorage.setItem('pa.otii', JSON.stringify({ selCols: ['meanI', 'unmeas', 'nothing'] }));
const N = 2048, sleep = ms => new Promise(r => setTimeout(r, ms));
/** Frames of a unit with its correction: LOW, 3.3 V, a pulse of 100 uA that the capacitors feed in part (as in alone.test.mjs). */
function frames(count) {
  const bump = t => { const x = (t - 60_000) / 1000; return x > 0 && x < 3 ? 100 * Math.sin(Math.PI * x / 3) ** 2 : 0; };
  return Array.from({ length: count }, (_, s) => {
    const b = new Uint8Array(64 + 3 * N), v = new DataView(b.buffer);
    v.setUint32(0, 0x31534150, true); v.setUint16(4, 1, true); v.setUint16(6, 64, true); v.setUint32(8, b.length, true); v.setUint32(12, s, true); v.setUint32(20, s * N, true);
    v.setUint16(24, N, true); v.setUint16(26, 0x58, true); v.setUint32(40, 1_000_000, true); v.setUint32(52, 64, true); v.setUint32(56, 64 + 2 * N, true);
    const g = !(s & 1) && (s >> 1 & 7) === 7 ? 43934 : 0; b[49] = g & 255; b[50] = g >> 8 & 255; b[51] = g >> 16 & 255;
    for (let k = 0; k < N; k++) {
      const volt = k % 10 === 3 || k % 10 === 7, t = s * N + k;
      v.setUint16(64 + 2 * k, volt ? 13320 : Math.round(1313 + bump(t) * 104.86 + ((t * 7919) % 13) - 6), true); b[64 + 2 * N + k] = volt ? 3 : 0;
    }
    return b;
  });
}

test('a closed recording that comes back shows the current as Load only says now', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const { captureFromBlob } = await import('../src/state/recedit.ts');
  const { addTab, closeTab, tabs, MAGIC } = await import('../src/state/capture.ts');
  const { setLoad } = await import('../src/state/alone.ts');
  const { undo } = await import('../src/state/history.ts');
  await import('../src/state/historyWatch.ts');
  const blob = new Blob([MAGIC + JSON.stringify({ app: 'PowerAnalyzer', version: 't', unit: 'u', started: '2026-12-01T00:00:00.000Z', setV: 3.3, limitA: 1 }) + '\n', ...frames(72)]);
  const top = c => c.cols(c.t0, c.t1, 1).stats.a[2];
  const id = addTab(await captureFromBlob('a', blob)), measured = top(tabs.value[0].cap);
  closeTab(id);
  setLoad(true, 100);
  const want = top(await captureFromBlob('b', blob));
  assert.ok(Math.abs(want - measured) > 1e-6, `nothing to see: ${measured} and ${want}`);
  undo();
  assert.equal(tabs.value[0]?.id, id);
  for (let i = 0; i < 40 && top(tabs.value[0].cap) !== want; i++) await sleep(50);
  assert.equal(top(tabs.value[0].cap), want, `highest as measured ${measured}`);
  assert.equal(tabs.value[0].id, id);
  setLoad(false);
});

test('the columns picked for the Selections table are kept, Not measured too', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const { selCols } = await import('../src/state/sel.ts');
  assert.deepEqual(selCols.value, ['meanI', 'unmeas']);
});
