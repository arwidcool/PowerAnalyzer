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
test('relay names only where there is room', () => {
  assert.deepEqual(relayRoom([], 50), []);
  assert.deepEqual(relayRoom([10, 100, 300], 50), [2, 2, 2]);
  assert.deepEqual(relayRoom([10, 30, 50, 200], 50), [2, 2, 2, 2]);                 // three close together stand under each other
  assert.deepEqual(relayRoom([10, 40, 70, 100, 300], 50), [1, 1, 1, 1, 2]);         // a crowd: lines only
  assert.deepEqual(relayRoom([10, 14, 18, 22, 26, 200], 50), [0, 0, 0, 0, 0, 2]);   // zoomed far out: ticks
});
