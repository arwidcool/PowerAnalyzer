// A recording started in the same second as the one before (a pulse that stops and starts) has a file of its own: the name
// counts whole seconds, and the second file would be written over the first.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { disk } from './recdisk.mjs';

test('no two recordings of one second share a file', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const files = disk();
  const { link } = await import('../src/state/stream.ts');
  const { startRecording, stopRecording } = await import('../src/state/record.ts');
  link.value = { id: 1, kind: 'device', where: 'x', onStream: () => () => {}, close() {}, async scpi() { return ''; } };
  const RealDate = Date, at = RealDate.now(); // the clock stands
  globalThis.Date = class extends RealDate { constructor(...a) { if (a.length) super(...a); else super(at); } static now() { return at; } };
  try { for (let i = 0; i < 3; i++) { await startRecording(true); await stopRecording(); } } finally { globalThis.Date = RealDate; }
  assert.equal(new Set(files.map(f => f.name)).size, 3, files.map(f => f.name).join());
});
