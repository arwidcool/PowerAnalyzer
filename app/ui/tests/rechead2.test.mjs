// A recording with more marks and switchings than its header can hold: they are left out, the recording itself is saved.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { disk } from './recdisk.mjs';

test('a header that grew too long does not lose the recording', { skip: !built && 'wasm pkg not built', timeout: 30_000 }, async () => {
  await state();
  const saved = [], make = document.createElement;
  document.createElement = n => (n === 'a' ? { click() { saved.push(this.download); } } : make(n));
  const urls = URL.createObjectURL; URL.createObjectURL = () => 'blob:x';
  const { start, disconnect, nowS } = await import('../src/state/stream.ts');
  const { startRecording, stopRecording, recError } = await import('../src/state/record.ts');
  const { marks } = await import('../src/state/marks.ts');
  const { tabs } = await import('../src/state/capture.ts');
  assert.ok(await start('demo'));
  await new Promise(r => setTimeout(r, 400));
  try {
    for (const ownDisk of [true, false]) { // the page of the unit has no disk of its own: it saves parts
      if (ownDisk) disk(); else Object.defineProperty(globalThis.navigator, 'storage', { configurable: true, value: undefined });
      marks.value = []; recError.value = null; saved.length = 0; const n = tabs.value.length;
      await startRecording(true); await new Promise(r => setTimeout(r, 900));
      const t = nowS() - 0.4; marks.value = Array.from({ length: 200 }, (_, k) => ({ id: k + 1, tab: 0, t: t + k * 1e-3, text: '\u{1D6C0}'.repeat(80) })); // 320 bytes each
      await stopRecording();
      assert.equal(saved.length, 1, `nothing saved: ${recError.value}`);
      assert.equal(tabs.value.length, n + 1); assert.ok(tabs.value[n].cap.source, 'its raw samples are there');
      assert.match(recError.value ?? '', /saved without/);
    }
  } finally { disconnect(); document.createElement = make; URL.createObjectURL = urls; }
});
