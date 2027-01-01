// Record pressed twice before the file is open: one recording, and one file.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';

test('two quick starts make one recording', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const files = [];
  // The browser's own disk space, as slow as a real one. No writer in place: the plain one of record.ts.
  const wait = () => new Promise(r => setTimeout(r, 30));
  const dir = { async getDirectoryHandle() { return dir; }, async getFileHandle(name) { await wait(); files.push({ name, open: true, size: 0 }); const f = files.at(-1);
    return { async createWritable() { await wait(); return { async write(b) { f.size += b.length; }, async close() { f.open = false; } }; }, async getFile() { return new Blob(['x']); } }; }, async *values() {}, async *entries() {}, async removeEntry() {} };
  Object.defineProperty(globalThis.navigator, 'storage', { configurable: true, value: { getDirectory: async () => dir, estimate: async () => ({}), persist: async () => true } });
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
