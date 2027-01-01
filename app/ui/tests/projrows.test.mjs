// A downsampled recording and a part of it, saved in a project and opened again: still corrected, and no figure is made up. By the app's own code.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';

const N = 2048;
/** Frames of a unit with its correction (as in alone.test.mjs), 10 mA in MID with a ripple. */
const frames = count => Array.from({ length: count }, (_, s) => {
  const b = new Uint8Array(64 + 3 * N), v = new DataView(b.buffer);
  v.setUint32(0, 0x31534150, true); v.setUint16(4, 1, true); v.setUint16(6, 64, true); v.setUint32(8, b.length, true); v.setUint32(12, s, true); v.setUint32(20, s * N, true);
  v.setUint16(24, N, true); v.setUint16(26, 0x58, true); v.setUint32(40, 1_000_000, true); v.setUint32(52, 64, true); v.setUint32(56, 64 + 2 * N, true);
  const g = !(s & 1) && (s >> 1 & 7) === 7 ? 43934 : 0; b[49] = g & 255; b[50] = g >> 8 & 255; b[51] = g >> 16 & 255;
  for (let k = 0; k < N; k++) { const volt = k % 10 === 3 || k % 10 === 7; v.setUint16(64 + 2 * k, volt ? 13320 : 11000 + k % 900, true); b[64 + 2 * N + k] = volt ? 3 : 1; }
  return b;
});
test('rows in a project: corrected stays corrected, a figure that is not known stays unknown', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const { buildProject, openProjectFile } = await import('../src/state/project.ts');
  const { captureFromBlob, downsampleTab, cropTab } = await import('../src/state/recedit.ts');
  const { addTab, tabs, MAGIC } = await import('../src/state/capture.ts'), { rmsOf } = await import('../src/state/rechead.ts');
  const blob = new Blob([MAGIC + JSON.stringify({ app: 'PowerAnalyzer', version: 't', unit: 'u', started: '2026-12-01T00:00:00.000Z', setV: 3.3, limitA: 1 }) + '\n', ...frames(72)]);
  const id = addTab(await captureFromBlob('a', blob)); assert.equal(tabs.value[0].cap.uncorrected, false);
  await downsampleTab(id, 10_000); const d = tabs.value[1]; assert.equal(d.cap.uncorrected, false);
  await cropTab(d.id, [d.cap.t0 + 0.02, d.cap.t0 + 0.1]); assert.equal(tabs.value.length, 3);
  assert.equal(tabs.value[2].cap.uncorrected, false, 'a part of it');
  const was = tabs.value.map(t => rmsOf(t.cap.totals));
  assert.equal(await openProjectFile(buildProject('p')), true);
  for (const [i, t] of tabs.value.entries()) {
    assert.equal(t.cap.uncorrected, false, `${t.cap.name}, opened again`);
    assert.deepEqual(rmsOf(t.cap.totals), was[i], `RMS of ${t.cap.name}`);
  }
});
