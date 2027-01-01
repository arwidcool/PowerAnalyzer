// Recording names on screen and which one Overlay and Compare take.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { recName, prevRec } from '../src/state/recname.ts';

test('a number and the start time', () => {
  assert.equal(recName('capture-20261227-065700'), 'Rec 1, 06:57');
  assert.equal(recName('capture-20261227-070102'), 'Rec 2, 07:01');
});
test('the second one of a second', () => assert.match(recName('capture-20261227-091502-2'), /^Rec \d+, 09:15$/));
test('the number stays, also when the other tab is gone', () => {
  assert.equal(recName('capture-20261227-070102'), 'Rec 2, 07:01');
  assert.equal(recName('capture-20261227-080000'), 'Rec 3, 08:00');
  assert.equal(recName('capture-20261227-065700'), 'Rec 1, 06:57');
});
test('a renamed or opened file keeps its own name', () => {
  for (const n of ['boot', 'capture-20261227-065700.pacap', 'trigger 3']) assert.equal(recName(n), n);
});
test('the one before, else the one after, from Live the newest', () => {
  assert.equal(prevRec([3, 5, 9], 9), 5);
  assert.equal(prevRec([3, 5, 9], 3), 5);
  assert.equal(prevRec([3, 5, 9], 0), 9);
  assert.equal(prevRec([3], 3), null);
  assert.equal(prevRec([], 0), null);
});
