import { test } from 'node:test';
import assert from 'node:assert/strict';
import { amount, callText, rawLine, byName, change, startMode, addCall, Refused } from '../src/state/agentcalls.ts';
import { guardLink } from '../src/link/guard.ts';
import { addProfile, editProfile } from '../src/state/limits.ts';
const g = { control: true, viewOnly: false, link: true, top: 15, unit: 'V' };
const no = (f, short) => assert.throws(f, e => e instanceof Refused && e.short === short, short);

test('off by default, control is never kept', () => {
  assert.equal(startMode(null), 'off'); assert.equal(startMode('0'), 'off'); assert.equal(startMode('1'), 'read'); assert.equal(startMode('control'), 'off');
});
test('a voltage from an agent has the bounds of a typed one', () => {
  for (const v of [0, 5, 15]) assert.equal(amount(v, g), v);
  no(() => amount(5, { ...g, control: false }), 'read only'); no(() => amount(5, { ...g, viewOnly: true }), 'view only'); no(() => amount(5, { ...g, link: false }), 'no unit');
  for (const v of [15.0001, -0.1, 1e9]) no(() => amount(v, g), 'not 0 to 15 V');
  for (const v of ['5', NaN, Infinity, null, undefined, [5]]) no(() => amount(v, g), 'not a number');
});
test('raw lines in control: no value above 15 V or 3 A, none unread', () => {
  rawLine('VOLT 5', 15, 3); rawLine('VOLT?', 15, 3); rawLine('CURR:LIM 3', 15, 3);
  no(() => rawLine('VOLT 15.1', 15, 3), 'not 0 to 15 V'); no(() => rawLine('*CLS;:CURR:LIM 3.2', 15, 3), 'not 0 to 3 A'); no(() => rawLine('VOLT x', 15, 3), 'unreadable value'); no(() => rawLine('VOLT MAX', 15, 3), 'not 0 to 15 V');
});
test('the device limit holds behind it: the line never reaches the unit', async () => {
  const sent = [], l = guardLink({ kind: 'demo', where: 'x', id: 1, scpi: async x => { sent.push(x); return ''; }, onStream: () => () => 0, close() {} });
  addProfile('dut'); editProfile({ maxV: 3.6, maxA: 0.5 });
  await l.scpi(`VOLT ${amount(3.3, g)}`);
  await assert.rejects(l.scpi(`VOLT ${amount(5, g)}`), e => e.name === 'LimitError'); await assert.rejects(l.scpi('CURR:LIM 1'), e => e.name === 'LimitError');
  assert.deepEqual(sent, ['VOLT 3.3']);
});
test('the list of calls', () => {
  assert.equal(callText('measure', { quantity: 'current', seconds: 2 }), 'measure: mean current, 2 s'); assert.equal(callText('measure', {}), 'measure: 2 s');
  assert.equal(callText('record', { seconds: 10 }), 'record: 10 s'); assert.equal(callText('compare', { a: 'fw-1.4.2', b: 'fw-1.4.1' }), 'compare: fw-1.4.2 with fw-1.4.1');
  assert.equal(callText('set_voltage', { volts: 5 }), 'set voltage 5 V'); assert.equal(callText('set_limit', { amps: 0.5 }), 'set limit 0.5 A');
  assert.ok(callText('compare', { a: 'x'.repeat(5000), b: 'a\nb' }).length < 120); assert.ok(!callText('x\n'.repeat(99), {}).includes('\n'));
  let l = []; for (let i = 0; i < 80; i++) l = addCall(l, { t: '', text: String(i), bad: false }); assert.equal(l.length, 50); assert.equal(l[0].text, '79');
});
test('compare: names and change', () => {
  const L = [{ name: 'a', id: 1 }, { name: 'b', id: 2 }, { name: 'c', id: 3 }, { name: 'c', id: 4 }];
  assert.equal(byName(L, 'b').id, 2); no(() => byName(L, 'c'), 'two with this name'); no(() => byName(L, 'z'), 'not open'); no(() => byName([], 'z'), 'not open'); no(() => byName(L, undefined), 'not open');
  assert.equal(change(12, 10), 20); assert.equal(change(5, 10), -50); assert.equal(change(1, 0), null); assert.equal(change(null, 1), null);
});
