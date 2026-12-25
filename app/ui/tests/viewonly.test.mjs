import test from 'node:test';
import assert from 'node:assert/strict';
import { viewRefusal, readRefusal, setViewOnly } from '../src/state/viewonly.ts';
import { guardLink } from '../src/link/guard.ts';

test('view only passes questions, refuses the rest, and nothing reaches the unit', async () => {
  const sent = [];
  const l = guardLink({ kind: 'demo', where: 'x', scpi: async s => { sent.push(s); return '1'; }, onStream: () => () => {}, close() {} });
  setViewOnly(true);
  for (const s of ['OUTP ON', 'VOLT 3', '*RST', 'VOLT?;OUTP ON', 'volt?;:outp 1', '*TRG', 'NOPE']) await assert.rejects(l.scpi(s), /View only/, s);
  assert.deepEqual(sent, []);
  await l.scpi('SYST:CAP?;*OPC?;*CLS'); await l.scpi('VOLT?');
  setViewOnly(false);
  await l.scpi('OUTP OFF');
  assert.equal(sent.length, 3);
  assert.equal(viewRefusal('VOLT?'), null);
});

test('a reading agent only asks harmless questions', () => {
  for (const s of ['VOLT?', '*IDN?', 'VOLT?;CURR?', 'sour:seq:add? 1']) assert.equal(readRefusal(s), null, s);
  for (const s of ['', 'OUTP ON', '*CLS', 'VOLT?;OUTP ON', 'SYST:ERR?', '*STB?', 'SOUR:BATT?', 'NOPE?', ':batt?']) assert.ok(readRefusal(s), s);
});
