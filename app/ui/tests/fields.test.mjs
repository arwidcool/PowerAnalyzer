// Fields that set something, drawn by their own code: what stands in them afterwards is what was set.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { draw, find, fire, settle, typeIn } from './dom.mjs';

const need = { skip: !built && 'wasm pkg not built' };
const named = (root, n) => find(root, e => e.getAttribute('aria-label') === n)[0];

test('a device limit stays as typed when its field is only passed through', need, async () => {
  await state();
  const L = await import('../src/state/limits.ts');
  const { DutSection } = await import('../src/shell/Limits.tsx?real');
  const root = await draw(DutSection), fld = named(root, 'Max current');
  fld.focus(); await settle(); await typeIn(fld, '1.25'); fld.blur(); await settle();
  assert.equal(L.activeProfile.value.maxA, 0.00125);
  fld.focus(); await settle(); fld.blur(); await settle();
  assert.equal(L.activeProfile.value.maxA, 0.00125, 'the limit went up by itself');
});

test('a saved voltage renamed to the name of another takes its place', need, async () => {
  await state();
  const V = await import('../src/state/volt.ts');
  const { SetWindow } = await import('../src/shell/SetWindow.tsx?real');
  V.savedV.value = [{ name: 'Core', v: 1.8 }, { name: 'Logic', v: 3.3 }];
  V.setWin.value = { k: 'V', x: 10, y: 10, tab: 'fixed' };
  const root = await draw(SetWindow);
  fire(named(root, 'Rename Logic'), 'click'); await settle();
  await typeIn(named(root, 'Name of the value'), 'Core');
  fire(named(root, 'Name of the value'), 'keydown', { key: 'Enter' }); await settle();
  assert.deepEqual(V.savedV.value, [{ name: 'Core', v: 3.3 }], 'two of one name: removing one removes both');
});
