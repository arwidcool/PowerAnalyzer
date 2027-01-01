// What is shown while no unit is connected: no value of the unit that was.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { draw, find } from './dom.mjs';

const need = { skip: !built && 'wasm pkg not built' };
test('the input voltage goes with the unit', need, async () => {
  await state();
  const { link } = await import('../src/state/stream.ts'), { supply } = await import('../src/state/unit.ts');
  const { InputVolts } = await import('../src/shell/Readouts.tsx?real');
  supply.value = { src: 'USB-C', volts: 20.94, bad: '' };
  link.value = { id: 1, kind: 'device', where: 'x', onStream: () => () => {}, close() {}, async scpi() { return ''; } };
  assert.match((await draw(InputVolts)).textContent, /20\.94 V/);
  link.value = null;
  assert.equal((await draw(InputVolts)).textContent, '');
});
test('the battery fields have names', need, async () => {
  await state();
  const { BatteryPanel } = await import('../src/shell/Selections.tsx?real');
  const root = await draw(BatteryPanel, { shown: 0, hand: true });
  const names = find(root, e => e.localName === 'input').map(e => e.getAttribute('aria-label'));
  assert.deepEqual(names, ['Mean current', 'Time', 'Mean current', 'Time']);
});
