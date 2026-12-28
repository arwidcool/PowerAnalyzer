// The side panes as tabs: every section has its tab, the sets, recordings, the kept choice.
import test from 'node:test';
import assert from 'node:assert/strict';
import { SIDE_TABS, SHARE, isLow, readSide, secTabs, shownIn, sideSets, slotOf, tabSec } from '../src/state/sidetabs.ts';
import { BUILTIN, SECTION_IDS, defaultArr, move } from '../src/state/arrange.ts';

test('mockup 10: the tabs of the start layout', () => {
  const a = defaultArr('C'), r = a.right.filter(x => x !== 'readings');
  assert.deepEqual(sideSets(a.left, false, false), [['Output', 'Ranges', 'Limits', 'Unit'], ['Statistics', 'Trigger', 'Port', 'Events', 'Pins']]);
  assert.deepEqual(sideSets(r, false, true), [['Pulses', 'Battery', 'Active/Sleep', 'Totals'], ['Selections', 'Recordings']]);
  assert.deepEqual(sideSets(r, true, true), [['Record', 'Pulses', 'Battery', 'Active/Sleep'], ['Selections', 'Recordings']]);
});
test('no section without a tab, no tab without a section', () => {
  for (const id of SECTION_IDS) assert.ok(secTabs(id)?.length, id);
  for (const t of SIDE_TABS) if (t !== 'Record') assert.ok(secTabs(tabSec(t)).includes(t), t);
});
test('a section moved to the other pane takes its tabs along, a hidden one has none', () => {
  let a = move(defaultArr('C'), 'stats', 'right', null);
  assert.ok(sideSets(a.right, false, true)[1].includes('Trigger')); assert.ok(!sideSets(a.left, false, false).flat().includes('Statistics'));
  a = move(a, 'totals', 'off', null); assert.ok(!sideSets(a.right, false, true).flat().includes('Totals'));
});
test('one set alone, an empty pane, every built-in layout', () => {
  assert.equal(sideSets(['relays'], false, false).length, 1); assert.deepEqual(sideSets([], false, false), []);
  for (const s of Object.values(BUILTIN)) for (const right of [false, true]) for (const set of sideSets(right ? s.arr.right : s.arr.left, false, right)) { assert.ok(set.length); assert.equal(new Set(set).size, set.length); }
});
test('the tab in front, a recording keeps its own', () => {
  const s = ['Record', 'Pulses']; assert.equal(shownIn(s, 'Pulses'), 'Pulses'); assert.equal(shownIn(s, 'gone'), 'Record'); assert.equal(shownIn(s, undefined), 'Record');
  assert.notEqual(slotOf(true, false, true), slotOf(true, false, false)); assert.equal(slotOf(false, true, true), slotOf(false, true, false));
  assert.equal(isLow(['Selections']), true); assert.equal(isLow(['Record', 'Pulses']), false);
});
test('broken saved data gives the start values', () => {
  for (const t of [null, '', '{', '5', '[]', '{"act":{"l1":"Nope","zz":"Output"},"share":{"l":9,"r":"x"}}']) assert.deepEqual(readSide(t), { act: {}, share: SHARE });
  assert.deepEqual(readSide('{"act":{"l1":"Limits","r1c":"Pulses"},"share":{"l":0.3}}'), { act: { l1: 'Limits', r1c: 'Pulses' }, share: { l: 0.3, r: SHARE.r } });
});
