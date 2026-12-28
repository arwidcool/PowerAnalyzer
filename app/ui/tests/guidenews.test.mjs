import { test } from 'node:test';
import assert from 'node:assert/strict';
import { NEWS, toShow, upTo, readMem } from '../src/state/whatsnew.ts';
const L = ['0.3.0', '0.2.10', '0.2.9', '0.2.0'].map(version => ({ version, items: [] })), v = l => l.map(x => x.version);

test('after an update: every version since the last one, newest first', () => {
  assert.deepEqual(v(toShow('0.2.10', '0.2.0', false, L)), ['0.2.10', '0.2.9']);
  assert.deepEqual(v(toShow('0.3.0', '0.2.9', false, L)), ['0.3.0', '0.2.10']);
});
test('nothing: same version, older app, first start, no entry', () => {
  assert.deepEqual(toShow('0.2.10', '0.2.10', false, L), []); assert.deepEqual(toShow('0.2.0', '0.3.0', false, L), []);
  assert.deepEqual(toShow('0.3.0', null, true, L), []); assert.deepEqual(toShow('0.2.11', '0.2.10', false, L), []);
});
test('used before, but no version noted: this version only', () => assert.deepEqual(v(toShow('0.2.9', null, false, L)), ['0.2.9']));
test('an entry of a later version never shows', () => { assert.deepEqual(v(upTo('0.2.9', L)), ['0.2.9', '0.2.0']); assert.deepEqual(upTo('0.2.0-rc1', L), []); });
test('the choice as read back', () => {
  assert.deepEqual(readMem(null), { seen: null, show: true }); assert.deepEqual(readMem('{"seen":"0.1.0","show":false}'), { seen: '0.1.0', show: false });
  assert.deepEqual(readMem('{x'), { seen: null, show: true }); assert.deepEqual(readMem('null'), { seen: null, show: true });
});
test('every line of the list is short', () => { for (const n of NEWS) for (const i of n.items) assert.ok(i.title.length < 40 && i.line.length < 80); });
test('0.1.30 lists every new control with where it is, and shows from that version on', () => {
  const n = NEWS.find(x => x.version === '0.1.30');
  assert.ok(n.items.length >= 18);
  for (const i of n.items) assert.ok(i.tag === 'New' || i.tag === 'Moved', i.title);
  assert.ok(!upTo('0.1.29').some(x => x.version === '0.1.30'));
  assert.equal(toShow('0.1.30', '0.1.29', false)[0].version, '0.1.30');
});
