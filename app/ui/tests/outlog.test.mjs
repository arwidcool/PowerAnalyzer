// When the output was off, from answers that come now and then: never a time called on that was off.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { OutLog, cutOff, offText, readOff } from '../src/state/outlog.ts';

const near = (a, b) => assert.deepEqual(a?.map(p => p.map(x => +x.toFixed(6))), b);
test('off from the last answer that said on to after the first that says on again', () => {
  const l = new OutLog();
  assert.equal(l.spans(0, 9), undefined, 'not asked yet: not known');
  l.seen(false, 0.5, 1); near(l.spans(0, 9), [[0, 9]]); near(l.spans(-1, 1), [[0, 2]]);
  l.seen(true, 1, 1); l.seen(null, 1.2, 1); l.seen(true, 1.5, 1); l.seen(false, 2, 1); l.seen(false, 2.5, 1); near(l.spans(0, 9), [[0, 1.3], [1.5, 9]]);
  l.seen(true, 3, 1); near(l.spans(0, 9), [[0, 1.3], [1.5, 3.3]]); near(l.spans(2, 3), [[0, 1]]); near(l.spans(4, 5), []);
  l.seen(true, 0.1, 2); near(l.spans(0, 9), []); // another link: its own time
});
test('a cut counts from its start, and too many times never lose any', () => {
  near(cutOff([[1, 2], [4, 6]], 1.5, 5), [[0, 0.5], [2.5, 3.5]]);
  const many = Array.from({ length: 900 }, (_, i) => [i, i + 0.4]), c = cutOff(many, 0, 1000);
  assert.ok(c.length <= 200); for (const [a, b] of many) assert.ok(c.some(p => p[0] <= a && p[1] >= b));
});
test('what a file holds is checked, not there is not known', () => {
  assert.equal(readOff(undefined), null); assert.deepEqual(readOff([[3, 4], [1, 2], [5, 5], ['a', 1], 7]), [[1, 2], [3, 4]]);
  assert.deepEqual([null, [], [[0, 5]], [[1, 2]]].map(l => offText(l, 5)), ['-', 'On', 'Off', 'Off in part']);
});
