// The note of a recording: a file of means brings its own, and Undo takes a typed one back for the next start too. By the app's own code.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';

const need = { skip: !built && 'wasm pkg not built' };
const head = { app: 'PowerAnalyzer', version: 't', unit: 'u', started: '2026-12-01T00:00:00.000Z', setV: 3.3, limitA: 1 };
test('a file of means opened on another PC has its note, also one saved in parts', need, async () => {
  await state();
  const { openFile, openParts, tabs } = await import('../src/state/capture.ts');
  const { ROWS_MAGIC, rowsHead, ROW_FILE } = await import('../src/state/rowfile.ts');
  const file = (name, more) => new File([ROWS_MAGIC + JSON.stringify({ ...head, rows: rowsHead(1000), note: 'Board 7', ...more }) + '\n', new Uint8Array(ROW_FILE * 10)], name);
  await openFile(file('a.pacap', {}));
  assert.equal(tabs.value.at(-1).cap.note, 'Board 7');
  await openParts([file('b-p01.pacap', { part: 1 }), file('b-p02.pacap', { part: 2 })]);
  assert.equal(tabs.value.at(-1).cap.note, 'Board 7');
});
test('Undo of a note: the one kept for the next start goes back too', need, async () => {
  const { tabs } = await import('../src/state/capture.ts'), { setNote } = await import('../src/state/recedit.ts'), { undo, redo } = await import('../src/state/history.ts');
  const t = tabs.value[0], kept = () => Object.values(JSON.parse(localStorage.getItem('pa.notes') || '{}'));
  setNote(t.id, 'Board 8'); assert.deepEqual(kept(), ['Board 8']);
  undo(); assert.equal(t.cap.note, 'Board 7'); assert.ok(!kept().includes('Board 8'), `kept: ${kept()}`);
  redo(); assert.deepEqual(kept(), ['Board 8']);
});
