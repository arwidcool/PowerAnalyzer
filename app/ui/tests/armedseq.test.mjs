// A sequence that waits for the output starts with it: switching on is checked against its steps.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { guardLink } from '../src/link/guard.ts';
import { addProfile, editProfile, removeProfile, activeId } from '../src/state/limits.ts';
import { unitWith, TWELVE } from './armedunit.mjs';

test('output on, while a sequence waits for it, is checked against its steps', async () => {
  addProfile('12 V part'); editProfile({ maxV: 15 });
  const u = unitWith(TWELVE), g = guardLink(u);
  for (const c of ['SOUR:SEQ:CLE', 'SOUR:SEQ:ADD STEP,3,0.1,0,1,0', 'SOUR:SEQ:ADD STEP,12,0.1,0,1,0', 'SOUR:SEQ:STAT ON']) await g.scpi(c);
  u.held['SOUR:SEQ?'] = '2,1,1,0';
  editProfile({ maxV: 5 });
  await assert.rejects(g.scpi('OUTP ON'), /12.000 V is above this device's 5.000 V limit/);
  const late = guardLink(u); // another start of the page: the steps come from the unit
  await assert.rejects(late.scpi('OUTP ON'), /12.000 V is above this device's 5.000 V limit/);
  assert.ok(!u.sent.includes('OUTP ON'));
  editProfile({ maxV: 12.5 }); await late.scpi('OUTP ON'); assert.ok(u.sent.includes('OUTP ON'));
  removeProfile(activeId.value);
});
