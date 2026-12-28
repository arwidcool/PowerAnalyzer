import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { BUILTIN, SECTION_IDS, TAB_IDS, activeOf, cleanName, columnOf, defaultArr, emptyKept, hide, homeOf, mergeKept, move, normalize, readActive, readKept, remove, rename, split, step } from '../src/state/arrange.ts';

const sound = a => {
  const secs = [...a.left, ...a.right, ...a.off, ...a.groups.flat().filter(t => t.startsWith('sec:')).map(t => t.slice(4))];
  assert.deepEqual([...secs].sort(), [...SECTION_IDS].sort(), 'every section once');
  const tabs = [...a.groups.flat().filter(t => !t.startsWith('sec:')), ...a.hidden];
  assert.deepEqual([...tabs].sort(), [...TAB_IDS].sort(), 'every tab once');
  assert.ok(a.groups.length >= 1 && a.groups.length <= 2);
};

test('the default order of sections and tabs, the tabs in their order', () => {
  const c = defaultArr('C');
  assert.deepEqual(c.left, ['relays', 'range', 'prot', 'instrument', 'device', 'stats', 'port']);
  assert.deepEqual(c.right, ['pulses', 'battlife', 'totals', 'readings', 'selections']);
  assert.deepEqual(c.groups, [[...TAB_IDS]]);
  assert.equal(homeOf('prot', 'B'), 'left'); assert.equal(homeOf('prot', 'C'), 'left'); assert.equal(homeOf('selections', 'C'), 'right');
  for (const r of 'ABC') sound(defaultArr(r));
});
test('the tab list matches the app', () => {
  const view = readFileSync(new URL('../src/state/view.ts', import.meta.url), 'utf8');
  const list = view.match(/DOCK_TABS: DockTab\[\] = \[([^\]]*)\]/)[1].match(/\w+/g);
  assert.deepEqual(list, [...TAB_IDS]);
});
test('every built-in layout is sound', () => { for (const s of Object.values(BUILTIN)) { sound(s.arr); assert.deepEqual(normalize(s.arr, 'C'), s.arr); } });
test('a section moves between panes and the bottom, once everywhere', () => {
  let a = move(defaultArr('C'), 'stats', 'right', 'totals');
  assert.deepEqual(a.right, ['pulses', 'battlife', 'stats', 'totals', 'readings', 'selections']);
  assert.equal(columnOf(a, 'stats'), 'right'); sound(a);
  a = move(a, 'totals', 'g0', 'Logic');
  assert.equal(a.groups[0][a.groups[0].indexOf('Logic') - 1], 'sec:totals');
  assert.equal(columnOf(a, 'totals'), 'bottom'); sound(a);
  a = move(a, 'sec:totals', 'left', null);
  assert.equal(a.left.at(-1), 'totals'); assert.ok(!a.groups.flat().includes('sec:totals')); sound(a);
  a = hide(a, 'totals'); assert.deepEqual(a.off, ['totals']); sound(a);
});
test('a layout saved before the Marks tab gets it beside Pulses', () => {
  const old = TAB_IDS.filter(t => t !== 'Marks'), a = defaultArr('C');
  assert.deepEqual(normalize({ ...a, groups: [old] }, 'C').groups, [[...TAB_IDS]]);
  assert.deepEqual(normalize({ ...a, groups: [['Log'], ['Pulses', 'Math']], hidden: old.filter(t => !['Log', 'Pulses', 'Math'].includes(t)) }, 'C').groups, [['Log'], ['Pulses', 'Marks', 'Math']]);
  assert.deepEqual(normalize({ ...a, groups: [['Log']], hidden: old.filter(t => t !== 'Log') }, 'C').groups, [['Log', 'Marks']]);
});
test('a tab cannot go into a side pane, nonsense changes nothing', () => {
  const a = defaultArr('C');
  assert.equal(move(a, 'Log', 'left', null), a);
  assert.equal(move(a, 'Nope', 'g0', null), a);
  assert.equal(move(a, 'Log', 'g0', 'Log'), a);
});
test('tabs: order, hide, bring back', () => {
  let a = move(defaultArr('C'), 'Math', 'g0', 'Pulses');
  assert.equal(a.groups[0][0], 'Math'); sound(a);
  a = hide(a, 'Math'); assert.deepEqual(a.hidden, ['Math']); sound(a);
  a = move(a, 'Math', 'g0', null); assert.equal(a.groups[0].at(-1), 'Math'); assert.deepEqual(a.hidden, []); sound(a);
});
test('one step up and down, past a section that is not there', () => {
  const a = defaultArr('C'), avail = s => s !== 'readings';
  assert.deepEqual(step(a, 'selections', -1, avail).right, ['pulses', 'battlife', 'selections', 'readings', 'totals']);
  assert.equal(step(a, 'pulses', -1, avail), a);
  assert.equal(step(a, 'port', 1), a);
  assert.deepEqual(step(a, 'Marks', -1).groups[0].slice(0, 2), ['Marks', 'Pulses']);
});
test('two panels, never three, never an empty one', () => {
  let a = split(defaultArr('C'), 'Logic');
  assert.equal(a.groups.length, 2); assert.deepEqual(a.groups[1], ['Pulses']); sound(a);
  assert.equal(move(a, 'Log', 'split', null), a);
  a = move(a, 'Pulses', 'g0', null); assert.equal(a.groups.length, 1); sound(a);
  a = split(split(defaultArr('C'), 'Logic'), 'Logic'); assert.equal(a.groups.length, 1); sound(a);
  const one = { ...defaultArr('C'), groups: [['Log']], hidden: TAB_IDS.filter(t => t !== 'Log') };
  assert.equal(move(one, 'Log', 'split', null), one);
  assert.equal(split(one, 'Log'), one);
});
test('the shown tab: the wanted one, else the first', () => {
  const a = split(defaultArr('C'), 'Logic');
  assert.deepEqual(activeOf(a, ['Math', 'Pulses']), ['Math', 'Pulses']);
  assert.deepEqual(activeOf(a, ['gone']), ['Marks', 'Pulses']);
});
test('broken saved data never breaks the page', () => {
  for (const t of [null, undefined, '', '{', '[]', '5', '"x"', 'null', '{"v":2}', '{"v":1,"arr":7,"saved":[1],"mine":"a"}', '{"v":1,"saved":{"x":null,"Bench":{}}}']) {
    const k = readKept(t, 'C');
    assert.equal(k.arr, null); assert.equal(k.name, ''); assert.deepEqual(k.saved, {});
  }
  const a = normalize({ left: ['stats', 'stats', 'bogus'], right: ['stats', 'totals'], groups: [['Log', 'Log', 7, 'sec:totals', 'sec:device', 'zzz'], ['Math'], ['Faults']], hidden: ['Log', 'Console'], share: 99 }, 'C');
  sound(a);
  assert.equal(a.share, 1); assert.equal(a.groups.length, 2);
  assert.ok(a.groups[0].includes('sec:device')); assert.ok(!a.groups[0].includes('sec:totals'));
  assert.equal(normalize({}, 'C'), null);
});
test('what is new since a save comes in at its home', () => {
  const a = normalize({ left: ['instrument'], right: [], groups: [['Log']] }, 'C');
  sound(a); assert.ok(a.left.includes('instrument') && a.left.includes('relays')); assert.deepEqual(a.right, defaultArr('C').right); assert.equal(a.groups[0][0], 'Log');
});
test('own layouts: names, rename, delete', () => {
  assert.equal(cleanName('  My   desk '), 'My desk');
  for (const n of ['', '   ', 'bench', 'Start', 'Default', '__proto__']) assert.equal(cleanName(n), null);
  const s = { ...BUILTIN.Bench };
  let k = { ...emptyKept(), saved: { a: s, b: s }, name: 'a' };
  assert.equal(rename(k, 'a', 'b'), k);
  k = rename(k, 'a', 'c'); assert.deepEqual(Object.keys(k.saved), ['c', 'b']); assert.equal(k.name, 'c');
  k = remove(k, 'c'); assert.deepEqual(Object.keys(k.saved), ['b']); assert.equal(k.name, '');
  assert.equal(remove(k, 'Bench'), k);
});
test('stored and read back the same; a project keeps both sets', () => {
  const k = { ...emptyKept(), arr: defaultArr('C'), name: 'Desk', saved: { Desk: BUILTIN.Bench }, mine: BUILTIN.Start };
  assert.deepEqual(readKept(JSON.stringify(k), 'C'), k);
  const p = { ...emptyKept(), saved: { Other: BUILTIN.Logic } };
  const m = mergeKept(k, p);
  assert.deepEqual(Object.keys(m.saved).sort(), ['Desk', 'Other']); assert.equal(m.arr, null); assert.equal(m.name, ''); assert.equal(m.mine, k.mine);
});
test('the stored tab choice', () => {
  assert.deepEqual(readActive('["Math","sec:totals"]'), ['Math', 'sec:totals']);
  for (const t of [null, '{', '5', '["x",1,"sec:x"]']) assert.deepEqual(readActive(t), []);
});
