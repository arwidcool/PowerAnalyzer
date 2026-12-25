import { test } from 'node:test';
import assert from 'node:assert/strict';
import { cleanText, keep, readKept, nextName, markCells, tagRows, MAX_MARKS } from '../src/state/markmath.ts';
import { headerBytes, HEAD_ROOM } from '../src/state/headbytes.ts';

const all = [{ id: 1, tab: 2, t: 5.5, text: 'b' }, { id: 2, tab: 2, t: 5.25, text: 'a' }, { id: 3, tab: 0, t: 5.3, text: 'x' }, { id: 4, tab: 2, t: 9, text: 'late' }];
test('a file keeps the marks of its tab, from its first sample, in order', () => {
  assert.deepEqual(keep(all, 2, 5, 8), [{ t: 0.25, text: 'a' }, { t: 0.5, text: 'b' }]);
  assert.deepEqual(keep(all, 2, 5.3), [{ t: 0.2, text: 'b' }, { t: 3.7, text: 'late' }]);
});
test('what a file holds is checked', () => {
  assert.deepEqual(readKept([{ t: 2, text: ' two\n words ' }, { t: 1, text: 'one' }, { t: NaN, text: 'x' }, { t: '1', text: 'x' }, null, { t: 1 }]), [{ t: 1, text: 'one' }, { t: 2, text: 'two words' }]);
  assert.deepEqual(readKept('x'), []); assert.deepEqual(readKept(undefined), []);
  assert.equal(readKept(Array.from({ length: 999 }, (_, t) => ({ t, text: 'm' }))).length, MAX_MARKS);
  assert.equal(cleanText('\u{1D11E}'.repeat(100)), '\u{1D11E}'.repeat(80), 'never half a character');
});
test('as many marks as allowed fit the header, with the widest text', () => {
  const marks = Array.from({ length: MAX_MARKS }, (_, i) => ({ t: 12345.678901234 + i, text: '\u20ac'.repeat(80) }));
  assert.equal(headerBytes({ unit: 'PowerAnalyzer', started: 'x'.repeat(30), marks }, HEAD_ROOM).length, HEAD_ROOM);
});
test('names count on per tab', () => {
  assert.equal(nextName(all, 2), 'Mark 1');
  assert.equal(nextName([{ id: 1, tab: 0, t: 0, text: 'Mark 7' }, { id: 2, tab: 1, t: 0, text: 'Mark 9' }], 0), 'Mark 8');
});
test('CSV cells: every mark once, quoted', () => {
  const c = markCells([{ t: 0.35, text: 'say "hi", you' }, { t: 0.1, text: 'one' }, { t: 0.31, text: 'two' }]);
  assert.deepEqual([0.1, 0.2, 0.3, 0.4, 0.5].map(t => c.upTo(t)), ['', '"one"', '', '"two, say ""hi"", you"', '']);
  assert.equal(c.due(9), false);
});
test('tags that would cover each other go to other rows', () => {
  assert.deepEqual(tagRows([0, 10, 20, 100], [50, 50, 50, 50], 3), [0, 1, 2, 0]);
  assert.deepEqual(tagRows([0, 60], [50, 50], 3), [0, 0]);
});
