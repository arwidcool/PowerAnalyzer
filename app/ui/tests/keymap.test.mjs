import { test } from 'node:test';
import assert from 'node:assert/strict';
import { norm, refused, clashes, assign, keyFor, readOverrides, matches } from '../src/shell/keymap.ts';

const base = [{ id: 'rec', label: 'Record', defaultHotkey: 'F5' }, { id: 'mon', label: 'Monitor', defaultHotkey: 'Ctrl+M' }, { id: 'redo', label: 'Redo', defaultHotkey: 'Ctrl+Y / Ctrl+Shift+Z' }, { id: 'keep', label: 'Keep', defaultHotkey: '' }];
const live = o => base.map(c => ({ ...c, hotkey: keyFor(c, o) }));

test('one spelling per key', () => {
  assert.equal(norm('shift+Ctrl+k'.replace('shift', 'Shift')), 'Ctrl+Shift+K');
  assert.equal(norm('Ctrl++'), 'Ctrl++'); assert.equal(norm('Space'), 'Space');
});
test('keys that cannot be used', () => {
  for (const k of ['Ctrl+W', 'Ctrl+T', 'Ctrl+N', 'Ctrl+Shift+N', 'Ctrl+Tab']) { assert.equal(refused(k, false), 'The browser keeps this key.', k); assert.equal(refused(k, true), null, k); }
  for (const k of ['Alt+F4', 'Alt+Tab', 'Ctrl+Shift+Esc']) for (const d of [true, false]) assert.equal(refused(k, d), 'Windows keeps this key.');
  assert.equal(refused('F1', false), 'The guide uses this key.');
  assert.ok(refused('Esc', true) && refused('Enter', true) && refused('Ctrl+C', true) && refused('Dead', true));
  for (const k of ['F5', 'F9', 'Space', 'Del', 'Ctrl+K', 'Ctrl+Alt+L', '?']) assert.equal(refused(k, false), null, k);
});
test('a clash names the other command, also on a second key', () => {
  assert.deepEqual(clashes(live({}), 'keep', 'Ctrl+M').map(c => c.id), ['mon']);
  assert.deepEqual(clashes(live({}), 'keep', 'Ctrl+Shift+Z').map(c => c.id), ['redo']);
  assert.deepEqual(clashes(live({}), 'mon', 'Ctrl+M'), []); assert.deepEqual(clashes(live({}), 'keep', ''), []);
});
test('taking a key moves it: no key is ever on two commands', () => {
  let o = assign(live({}), {}, 'keep', 'Ctrl+M');
  assert.deepEqual(o, { mon: '', keep: 'Ctrl+M' });
  o = assign(live(o), o, 'mon', 'Ctrl+Shift+Z');
  assert.deepEqual(o, { mon: 'Ctrl+Shift+Z', keep: 'Ctrl+M', redo: 'Ctrl+Y' });
  const all = live(o).flatMap(c => c.hotkey.split(' / ')).filter(Boolean);
  assert.equal(new Set(all).size, all.length);
  // back to its two default keys: monitor gives one up
  o = assign(live(o), o, 'redo', 'Ctrl+Y / Ctrl+Shift+Z');
  assert.deepEqual(o, { mon: '', keep: 'Ctrl+M' });
});
test('the default key again is no change, clear is one', () => {
  let o = assign(live({}), {}, 'rec', 'F9'); assert.deepEqual(o, { rec: 'F9' });
  o = assign(live(o), o, 'rec', 'F5'); assert.deepEqual(o, {});
  assert.deepEqual(assign(live({}), {}, 'rec', ''), { rec: '' });
});
test('stored keys: damaged or refused ones are left out', () => {
  assert.deepEqual(readOverrides('{"a":"F9","b":5,"c":"Ctrl+W","d":""}', false), { a: 'F9', d: '' });
  assert.deepEqual(readOverrides('{"c":"Ctrl+W"}', true), { c: 'Ctrl+W' });
  for (const x of ['{', 'null', '[1]', null]) assert.deepEqual(readOverrides(x, true), {});
});
test('search by words and key', () => { assert.ok(matches('mon ctrl', 'Monitor', 'Ctrl+M')); assert.ok(!matches('mon f5', 'Monitor', 'Ctrl+M')); });
