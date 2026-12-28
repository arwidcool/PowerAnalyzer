import assert from 'node:assert/strict'; import test from 'node:test';
import { addRelays, cutRelays, readRelays, relayRoom, relayText } from '../src/state/relays.ts';
test('relay marks: time, name, cut and file', () => {
  const l = []; addRelays(l, [400000, 1, 1, 800000, 0, 1, 801200, 2, 2], 5);
  assert.deepEqual(l, [[6, 1, 1], [7, 0, 1], [7.003, 2, 2]]);
  assert.deepEqual(l.map(relayText), ['Relay on', 'Relay off', 'Discharge on']);
  assert.equal(relayText([0, 2, 3]), 'Relay off, Discharge on');
  assert.deepEqual(cutRelays(l, 6.5, 7), [[0.5, 0, 1]]);
  assert.deepEqual(readRelays([[1, 1, 1], [2, 1], null]), [[1, 1, 1]]); assert.deepEqual(readRelays(undefined), []);
});
const at = (x, w = 50) => relayRoom(x, x.map(() => w)).room;
test('relay names only where there is room', () => {
  assert.deepEqual(at([]), []);
  assert.deepEqual(at([10, 100, 300]), [2, 2, 2]);
  assert.deepEqual(at([10, 30, 50, 200]), [2, 2, 2, 2]);                 // three close together stand under each other
  assert.deepEqual(at([10, 40, 70, 100, 300]), [1, 1, 1, 1, 2]);         // a crowd: lines only
  assert.deepEqual(at([10, 14, 18, 22, 26, 200]), [0, 0, 0, 0, 0, 2]);   // zoomed far out: ticks
});
test('relay marks stand still while the plot scrolls', () => {
  const x = [0, 20, 40, 400, 410, 900], w = [50, 90, 50, 60, 60, 50], a = relayRoom(x, w);
  assert.deepEqual(a, { room: [2, 2, 2, 2, 2, 2], row: [0, 1, 2, 0, 1, 0] });
  assert.deepEqual(relayRoom(x.map(v => v - 333.3), w), a);
  assert.deepEqual(relayRoom([0, 20, 80], [100, 30, 30]).row, [0, 1, 2]);   // the long name of the first reaches over the third
});
