// Record pressed twice before the file is open: one recording, and one file.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { disk, wait } from './recdisk.mjs';

test('two quick starts make one recording', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  let slow = 0; const files = disk(() => new Promise(r => setTimeout(r, slow)));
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
  // Stop pressed twice, then Record: the end of the first must not end the second.
  await startRecording(true); slow = 300; // a long recording takes its time
  const s1 = stopRecording(), s2 = stopRecording(); await s2;
  await startRecording(true); const second = rec.value?.name; await s1; await wait();
  assert.equal(rec.value?.name, second, 'a recording that runs and is not shown'); assert.ok(second);
  assert.equal(new Set(files.filter(f => !f.open).map(f => f.name)).size, 3);
  await stopRecording(); await wait();
  assert.equal(rec.value, null); assert.ok(files.every(f => !f.open), 'a file is left open');
});
