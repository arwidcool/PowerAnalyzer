// The list of units in Connect: a broken entry is left out, the others stay.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import './dom.mjs';
import { built, state } from './app.mjs';

test('a broken entry does not hide the units', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const { lastUnit } = await import('../src/shell/Dialogs.tsx?real');
  localStorage.setItem('pa.units', JSON.stringify([{}, null, 'x', { addr: '10.77.0.1', name: 'Bench', fw: '1' }]));
  assert.equal(lastUnit(), '10.77.0.1');
});
