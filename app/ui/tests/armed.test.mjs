// A unit that switches on by a pulse, and a device limit that is set lower afterwards: nothing is sent at that moment, so the
// guard of the link sees nothing. The card of the device limits has to come.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { draw, find, fire, settle } from './dom.mjs';
import { built, state } from './app.mjs';
import { unitWith, TWELVE } from './armedunit.mjs';

test('the card comes when a pulse would start steps over the limit', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const { link } = await import('../src/state/stream.ts');
  const { ext, unit, caps } = await import('../src/state/unit.ts');
  const { isOver, useSafeValues } = await import('../src/state/volt.ts');
  const lim = await import('../src/state/limits.ts');
  const { SafeCard } = await import('../src/shell/SafeCard.tsx?real');
  const u = unitWith(TWELVE, { 'SYST:CAP?': '"SEQ,TRIG,TRIGIN"', 'TRIG:PORT?': 'IN', 'TRIG:ACT?': 'SEQ' }); link.value = u; caps.value = new Set(['SEQ', 'TRIG', 'TRIGIN']);
  unit.value = { ...unit.value, setV: 3.3, limitA: 0.1, output: false };
  ext.value = { 'TRIG:PORT': 'IN', 'TRIG:ACT': 'SEQ' };
  lim.addProfile('part'); lim.editProfile({ maxV: 15 }); await settle();
  assert.equal(isOver.value, false);
  lim.editProfile({ maxV: 5 }); await settle();
  assert.equal(isOver.value, true, 'a pulse starts 12 V on a 5 V part');
  const root = await draw(SafeCard); await settle();
  const text = root.textContent;
  assert.ok(text.includes('12.000 V') && /pulse/i.test(text), text);
  assert.ok(!text.includes('Output stays off'), 'a pulse switches it on');
  fire(find(root, n => n.localName === 'button' && n.textContent === 'Trigger off')[0], 'click'); await settle();
  assert.deepEqual(u.sent, ['TRIG:ACT NONE']);
  u.sent.length = 0; await useSafeValues(); assert.deepEqual(u.sent, ['TRIG:ACT NONE'], 'the set voltage stays');
  ext.value = { 'TRIG:PORT': 'IN', 'TRIG:ACT': 'NONE' }; await settle(); assert.equal(isOver.value, false);
  // Output on by a pulse, with the set voltage over the limit: the same card, and it does not say the output stays off.
  unit.value = { ...unit.value, setV: 12 }; ext.value = { 'TRIG:PORT': 'IN', 'TRIG:ACT': 'ON' }; await settle(); await settle();
  assert.ok(/pulse/i.test(root.textContent) && !root.textContent.includes('Output stays off'), root.textContent);
  // The socket is not an input: no pulse comes.
  ext.value = { 'TRIG:PORT': 'OFF', 'TRIG:ACT': 'ON' }; await settle();
  assert.ok(root.textContent.includes('Output stays off'), root.textContent);
});
