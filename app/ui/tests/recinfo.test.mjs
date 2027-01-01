// Recording info: the length in words.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';

test('the length never says 60 s', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const { longSpan } = await import('../src/shell/RecInfo.tsx?real');
  assert.equal(longSpan(119.7), '2 min 0 s');
  assert.equal(longSpan(3599.8), '1 h 0 min 0 s');
  assert.equal(longSpan(3725), '1 h 2 min 5 s');
  assert.equal(longSpan(12.345), '12.35 s');
});
