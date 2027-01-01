// Device under test (state/limits.ts): a set voltage or current limit above the active profile is refused.
import test from 'node:test';
import assert from 'node:assert/strict';
import { overLimit, limitText, limitMessage, limitCmd, refuseText, addProfile, editProfile, removeProfile, activeId, profiles, maxOf } from '../src/state/limits.ts';
import { guardLink } from '../src/link/guard.ts';

test('over the limit only when above it', () => {
  assert.equal(overLimit(5, 3.6), true);
  assert.equal(overLimit(3.6, 3.6), false);
  assert.equal(overLimit(3.5999, 3.6), false);
  assert.equal(overLimit(100, null), false);
});
test('texts: volts with 3 decimals, current in mA with 1', () => {
  assert.equal(limitText('V', 3.6), '3.600 V');
  assert.equal(limitText('I', 0.2), '200.0 mA');
  assert.equal(limitMessage('V', 5, 3.6), "5.000 V is above this device's 3.600 V limit.");
  assert.equal(limitMessage('I', 0.5, 0.2), "500.0 mA is above this device's 200.0 mA limit.");
});
test('only VOLT and CURR:LIM set commands are checked', () => {
  assert.deepEqual(limitCmd('VOLT 5'), { k: 'V', v: 5 });
  assert.deepEqual(limitCmd('CURR:LIM 0.5'), { k: 'I', v: 0.5 });
  assert.equal(limitCmd('VOLT?'), null);
  assert.equal(limitCmd('VOLT:PROT 4'), null);
  assert.equal(limitCmd('OUTP ON'), null);
  assert.equal(limitCmd('VOLT abc'), null);
});
test('no profile: nothing is refused', () => {
  assert.equal(refuseText('VOLT 15'), null);
});
test('active profile refuses above its max and takes the rest', () => {
  addProfile('nRF52 board');
  editProfile({ maxV: 3.6, maxA: 0.2 });
  assert.equal(maxOf('V'), 3.6);
  assert.deepEqual(refuseText('VOLT 5'), { k: 'V', text: "5.000 V is above this device's 3.600 V limit." });
  assert.equal(refuseText('VOLT 3.3'), null);
  assert.equal(refuseText('VOLT 3.6'), null);
  assert.equal(refuseText('CURR:LIM 0.5')?.k, 'I');
  assert.equal(refuseText('CURR:LIM 0.1'), null);
  editProfile({ maxV: null });
  assert.equal(refuseText('VOLT 15'), null);
});
test('profiles: a second one, switching and deleting', () => {
  const a = activeId.value;
  const b = addProfile('ESP32 dev');
  editProfile({ maxV: 3.6 });
  assert.equal(activeId.value, b.id);
  assert.equal(profiles.value.length, 2);
  activeId.value = a;
  assert.equal(maxOf('V'), null);
  removeProfile(b.id);
  assert.equal(profiles.value.length, 1);
  removeProfile(a);
  assert.equal(activeId.value, null);
  assert.equal(refuseText('VOLT 15'), null);
});

test('a pulse that switches the output on is checked like the output itself', async () => {
  const sent = [], held = { 'VOLT?': '12.000000', 'CURR:LIM?': '0.5' };
  const link = guardLink({ kind: 'demo', id: 0, where: 'x', scpi: async l => { sent.push(l); return held[l] ?? ''; }, onStream: () => () => {}, close() {} });
  addProfile('3.6 V part'); editProfile({ maxV: 3.6 });
  await assert.rejects(link.scpi('OUTP ON'), /above this device's 3.600 V limit/);
  await assert.rejects(link.scpi('TRIG:ACT ON'), /above this device's 3.600 V limit/);
  await assert.rejects(link.scpi('TRIG:ACT SEQ'), /sequence steps/);
  await link.scpi('TRIG:ACT NONE'); await link.scpi('TRIG:ACT OFF');
  held['VOLT?'] = '3.3';
  await link.scpi('TRIG:ACT ON');
  assert.deepEqual(sent.filter(l => l.startsWith('TRIG')), ['TRIG:ACT NONE', 'TRIG:ACT OFF', 'TRIG:ACT ON']);
});

test('Calibrate current goes up to 15 V: not with a device limit', () => {
  addProfile('3.6 V part'); editProfile({ maxV: 3.6 });
  for (const l of ['SENS:CURR:CAL', 'CURR:CAL', 'SENSe:CURRent:DC:CALibration:IMMediate']) assert.match(refuseText(l)?.text ?? 'taken', /not allowed with a device limit/, l);
  for (const l of ['CURR:CAL:STAT?', 'CURR:CAL:ABOR', 'CAL:SAVE', 'CAL:ABOR']) assert.equal(refuseText(l), null, l);
  editProfile({ maxV: null });
  assert.equal(refuseText('CURR:CAL'), null);
});

test('steps of a line that was refused half way are not known', async () => {
  let bad = false;
  const link = guardLink({ kind: 'demo', id: 0, where: 'x', scpi: async () => { if (bad) throw new Error('Data out of range.'); return ''; }, onStream: () => () => {}, close() {} });
  addProfile('15 V part'); editProfile({ maxV: 15 });
  await link.scpi('SOUR:SEQ:CLE;:SOUR:SEQ:ADD STEP,3,0.1,0,1,0');
  bad = true;
  await assert.rejects(link.scpi('SOUR:SEQ:CLE;:SOUR:SEQ:ADD STEP,12,0.1,0,1,0;:SOUR:SEQ:ADD STEP,3,0.1,99999,1,0')); // the unit took the 12 V step
  bad = false; editProfile({ maxV: 5 });
  await assert.rejects(link.scpi('SOUR:SEQ:STAT ON'), /sequence steps/);
});
