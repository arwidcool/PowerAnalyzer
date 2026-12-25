// Device under test (state/limits.ts): a set voltage or current limit above the active profile is refused.
import test from 'node:test';
import assert from 'node:assert/strict';
import { overLimit, limitText, limitMessage, limitCmd, refuseText, addProfile, editProfile, removeProfile, activeId, profiles, maxOf } from '../src/state/limits.ts';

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
