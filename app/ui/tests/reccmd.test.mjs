// The record mode picked in the Capture menu is kept for the next start, as the one picked on the Record button. By the app's own code.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';

test('the record mode of the menu is kept', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const { registerCoreCommands } = await import('../src/shell/coreCommands.ts');
  const { runCommand } = await import('../src/shell/commands.ts');
  const { recMode } = await import('../src/state/record.ts');
  registerCoreCommands();
  for (const [id, mode] of [['cap.manual', 'manual'], ['cap.timed', 'timed']]) {
    assert.equal(runCommand(id), true);
    assert.equal(recMode.value, mode);
    assert.equal(localStorage.getItem('pa.recMode'), mode);
  }
});
