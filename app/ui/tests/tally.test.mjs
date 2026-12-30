// Totals and Statistics resets: each by itself and all at once.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { totalsFrom, resetTotal, counted, statsFromStart, resetStat, cardSpan } from '../src/state/tally.ts';

test('a total reset by itself leaves the others', () => {
  let t = totalsFrom(100);
  t = resetTotal(t, 'charge', { q: 5, e: 8 }, 200);
  assert.deepEqual(counted(t, { q: 7, e: 9 }), { coulombs: 2, joules: 9, meanQ: 7 });
  assert.deepEqual([t.at.charge, t.at.energy, t.at.mean, t.at.time], [200, 100, 100, 100]);
  t = resetTotal(t, 'mean', { q: 7, e: 9 }, 300);
  assert.deepEqual(counted(t, { q: 10, e: 12 }), { coulombs: 5, joules: 12, meanQ: 3 });
  t = resetTotal(t, 'energy', { q: 10, e: 12 }, 400);
  assert.deepEqual(counted(t, { q: 10, e: 13 }), { coulombs: 5, joules: 1, meanQ: 3 });
  t = resetTotal(t, 'time', { q: 10, e: 13 }, 500);
  assert.deepEqual(counted(t, { q: 10, e: 13 }), { coulombs: 5, joules: 1, meanQ: 3 });
  assert.deepEqual([t.at.charge, t.at.energy, t.at.mean, t.at.time], [200, 400, 300, 500]);
});
test('all totals at once', () => {
  const t = resetTotal(totalsFrom(1), 'all', { q: 3, e: 4 }, 9);
  assert.deepEqual(counted(t, { q: 3, e: 4 }), { coulombs: 0, joules: 0, meanQ: 0 });
  assert.deepEqual(Object.values(t.at), [9, 9, 9, 9]);
});
test('a statistics card counts from its own reset', () => {
  let f = resetStat(statsFromStart(), 'i', 10, 1000);
  assert.deepEqual(cardSpan(f, 'i', [0, 30]), [10, 30]);
  assert.deepEqual(cardSpan(f, 'p', [0, 30]), [0, 30]);
  assert.deepEqual(cardSpan(f, 'i', [20, 30]), [20, 30]);
  assert.equal(cardSpan(f, 'i', [0, 10]), null);
  f = resetStat(f, 'all', 25, 2000);
  assert.deepEqual(cardSpan(f, 'e', [0, 30]), [25, 30]);
});
