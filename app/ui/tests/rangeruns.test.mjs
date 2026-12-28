import assert from 'node:assert/strict'; import test from 'node:test';
import { rangeRuns } from '../src/state/rangeruns.ts'; import { shownGaps } from '../src/state/gapkind.ts';
const cols = (n, at) => { const r = new Int8Array(n).fill(-1); for (const [c, v] of at) r[c] = v; return r; };
const gap = (n, a, b, k) => { const g = new Uint8Array(n); g.fill(k, a, b); return g; };
test('range strip: zoomed in it is one solid bar, the change at the first sample of the new range', () => {
  const r = cols(100, [5, 15, 25, 35].map(c => [c, 0]).concat([45, 55, 65, 75, 85, 95].map(c => [c, 1])));
  assert.deepEqual(rangeRuns(r, 100), [{ a: 0, b: 45, r: 0 }, { a: 45, b: 100, r: 1 }]);
});
test('range strip: a sample in every column stays as it is', () => {
  assert.deepEqual(rangeRuns(Int8Array.of(0, 0, 1, 2, 2), 5), [{ a: 0, b: 2, r: 0 }, { a: 2, b: 3, r: 1 }, { a: 3, b: 5, r: 2 }]);
});
test('range strip: lost and skipped samples and long pauses stay empty, short pauses and unread current do not', () => {
  const r = cols(20, [[0, 0], [1, 0], [2, 0], [12, 0], [13, 0]]), whole = [{ a: 0, b: 20, r: 0 }], split = [{ a: 0, b: 3, r: 0 }, { a: 12, b: 14, r: 0 }];
  for (const k of [1, 2]) assert.deepEqual(rangeRuns(r, 20, gap(20, 3, 12, k), 50), split.map(q => ({ ...q })));
  assert.deepEqual(rangeRuns(r, 20, gap(20, 3, 12, 4), 5), split);
  assert.deepEqual(rangeRuns(r, 20, gap(20, 3, 12, 4), 9), whole);
  assert.deepEqual(rangeRuns(r, 20, gap(20, 3, 12, 3)), whole);
});
test('range strip: no data, no bar; nothing far past the data', () => {
  assert.deepEqual(rangeRuns(cols(50, []), 50), []);
  assert.deepEqual(rangeRuns(cols(50, [[20, 1], [21, 1], [22, 1]]), 50), [{ a: 20, b: 23, r: 1 }]);
});
test('range strip: long rows, a mark of one column between them does not cut the bar', () => {
  const r = cols(100, [[10, 0], [40, 2], [70, 2]]);
  assert.deepEqual(rangeRuns(r, 100, gap(100, 50, 51, 4), 1, 0, 30), [{ a: 0, b: 40, r: 0 }, { a: 40, b: 100, r: 2 }]);
  assert.deepEqual(rangeRuns(r, 100, gap(100, 50, 51, 1), 1, 0, 30), [{ a: 0, b: 40, r: 0 }, { a: 40, b: 50, r: 2 }, { a: 70, b: 100, r: 2 }]);
});
test('marks off: only not measured goes, lost and skipped stay', () => {
  const g = Uint8Array.of(0, 1, 2, 3, 4, 1);
  assert.deepEqual([...shownGaps(g, false)], [0, 1, 2, 0, 0, 1]); assert.equal(shownGaps(g, true), g); assert.equal(g[3], 3);
});
