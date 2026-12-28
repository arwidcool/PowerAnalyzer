import { test } from 'node:test';
import assert from 'node:assert/strict';
import { dockDefault, flyDefault } from '../src/state/dockheight.ts';

test('1366 x 768: a slid out panel shows its content, a docked one leaves the graph 300 px', () => {
  assert.equal(flyDefault(768, 176, 236, 56), 280);
  assert.equal(dockDefault(768, 176, 236, 26), 266);
});
test('larger windows keep the height they had', () => {
  for (const h of [801, 850, 900, 1080, 1440]) {
    const was = Math.max(150, Math.min(236, 236 - (900 - h) / 2));
    assert.equal(dockDefault(h, 176, 236, 26), was); assert.equal(flyDefault(h, 176, 236, 56), was);
  }
});
test('a very low window: never less than before, never over the bar', () => {
  assert.equal(dockDefault(600, 176, 236, 26), 150);
  assert.equal(flyDefault(520, 176, 236, 56), 228);
});
