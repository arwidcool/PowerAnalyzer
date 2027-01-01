// The named layouts: deleting the one shown brings the user's own back, which was put by. By the app's own code.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';

test('deleting a named layout brings the own one back', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const { arr, kept, setArr } = await import('../src/state/arrangeStore.ts');
  const { move } = await import('../src/state/arrange.ts');
  const { saveAs, pickLayout, dropLayout } = await import('../src/shell/Arrange.tsx?real');
  setArr(move(arr.value, 'totals', 'left', null));
  const mine = structuredClone(arr.value);
  assert.equal(saveAs('Night'), true);
  setArr(move(arr.value, 'totals', 'off', null));
  assert.deepEqual(arr.value.off, ['totals']);
  dropLayout('Night');
  assert.equal(kept.value.name, '');
  assert.deepEqual(arr.value, mine, 'Default shows the deleted layout');
  pickLayout('Bench'); pickLayout('');
  assert.deepEqual(arr.value, mine, 'the own layout is lost');
});
