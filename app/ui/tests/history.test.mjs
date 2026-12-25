import { test } from 'node:test';
import assert from 'node:assert/strict';
import { push, quiet, clearHistory, entries, heldBytes, limits } from '../src/state/history.ts';

const noop = () => {};
const held = (key, bytes, open = () => false) => ({ key, bytes: () => bytes, open });

test('closed recordings in the list are bounded by bytes', () => {
  clearHistory(); limits.held = 100;
  for (let i = 0; i < 5; i++) push({ label: `Close ${i}`, undo: noop, redo: noop, holds: [held(`c${i}`, 40)] });
  assert.deepEqual(entries.value.map(e => e.label), ['Close 3', 'Close 4']);
  assert.equal(heldBytes(), 80);
  clearHistory();
});
test('a recording held twice counts once, an open one not at all', () => {
  clearHistory(); limits.held = 100;
  const a = held('a', 90);
  push({ label: 'Open', undo: noop, redo: noop, holds: [a] });
  push({ label: 'Close', undo: noop, redo: noop, holds: [a, held('b', 500, () => true)] });
  assert.equal(entries.value.length, 2);
  assert.equal(heldBytes(), 90);
  clearHistory();
});
test('quiet changes never enter the list', () => {
  clearHistory();
  push({ label: 'Mine', undo: noop, redo: noop });
  quiet(() => push({ label: 'Trigger', undo: noop, redo: noop }));
  assert.deepEqual(entries.value.map(e => e.label), ['Mine']);
  clearHistory(); limits.held = 512e6;
});
