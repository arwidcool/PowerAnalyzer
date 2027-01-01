// Record pressed twice before the file is open: one recording, and one file.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { disk, wait } from './recdisk.mjs';

test('two quick starts make one recording', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const files = disk();
  const { link } = await import('../src/state/stream.ts');
  const { startRecording, stopRecording, rec, recError } = await import('../src/state/record.ts');
  link.value = { id: 1, kind: 'device', where: 'x', onStream: () => () => {}, close() {}, async scpi() { return ''; } };
  const a = startRecording(true), b = startRecording(true);
  await a; await b;
  assert.equal(recError.value, null);
  assert.equal(files.length, 1, files.map(f => f.name).join());
  assert.ok(rec.value); await stopRecording(); await wait();
  assert.ok(files.every(f => !f.open), 'a file is left open'); assert.equal(rec.value, null);
  // Stopped while the file is being opened, as when the unit goes: no recording stays behind without an end.
  const c = startRecording(true); await new Promise(r => setTimeout(r, 5)); await stopRecording(); await c; await wait();
  assert.equal(rec.value, null, 'a recording that nobody stops'); assert.ok(files.every(f => !f.open));
});
