import test from 'node:test';
import assert from 'node:assert/strict';
import { parseSettings, importPlan, importNote, setQueries } from '../src/state/settingsfile.ts';
const file = s => JSON.stringify({ app: 'PowerAnalyzer', kind: 'settings', format: 1, model: '', firmware: '', saved: '', settings: s });
test('output off first, lower set point before a lower ceiling, set point last', () => {
  assert.deepEqual(importPlan({ VOLT: '3', 'CURR:LIM': '0.5', 'VOLT:PROT': '3.6', 'VOLT:MAX': '5', 'CURR:MAX': '1', 'SYST:RSEN': '0' }, { VOLT: '12', 'CURR:LIM': '0.1' }),
    ['OUTP OFF', 'VOLT 3', 'VOLT:PROT 3.6', 'VOLT:MAX 5', 'CURR:MAX 1', 'SYST:RSEN 0', 'VOLT 3', 'CURR:LIM 0.5']);
});
test('LOW and MID never cross', () => {
  assert.deepEqual(importPlan({ 'CURR:RANG:LOW': '0.0004', 'CURR:RANG:MID': '0.04' }, { 'CURR:RANG:MID': '0.0003' }), ['OUTP OFF', 'CURR:RANG:MID 0.04', 'CURR:RANG:LOW 0.0004']);
  assert.deepEqual(importPlan({ 'CURR:RANG:LOW': '0.0004', 'CURR:RANG:MID': '0.04' }, { 'CURR:RANG:MID': '0.05' }), ['OUTP OFF', 'CURR:RANG:LOW 0.0004', 'CURR:RANG:MID 0.04']);
});
test('only known settings, no second command, no output on', () => {
  assert.equal(parseSettings(file({ VOLT: '3.3000', 'TRIG:PULS': '0,0.0001', 'OUTP:REL': 'AUTO' })).settings.VOLT, '3.3000');
  for (const s of [{ OUTP: '1' }, { 'CAL:SAVE': '1' }, { VOLT: '3;OUTP ON' }, { VOLT: '3\nOUTP ON' }, { VOLT: 3 }]) assert.throws(() => parseSettings(file(s)), /not known/);
  assert.throws(() => parseSettings('volts'), /Not a settings file/); assert.throws(() => parseSettings('null'), /Not a settings file/);
});
test('what is asked: base always, a group only when the unit has it, never calibration or network', () => {
  assert.deepEqual(setQueries(() => false), ['VOLT', 'CURR:LIM', 'VOLT:PROT', 'SYST:RSEN', 'CURR:RANG:AUTO', 'CURR:RANG']);
  assert.ok(!setQueries(() => true).some(q => /CAL|LAN|TIME$|DATE/.test(q) && q !== 'OUTP:DISC:TIME'));
});
test('a fixed range comes back, Auto stays Auto, the relay goes to Auto with a word', () => {
  const p = s => importPlan(parseSettings(file(s)).settings, { VOLT: '1' });
  assert.deepEqual(p({ 'CURR:RANG:AUTO': '0', 'CURR:RANG': '3.300000' }), ['OUTP OFF', 'CURR:RANG 3.300000']);
  assert.deepEqual(p({ 'CURR:RANG:AUTO': '1', 'CURR:RANG': '0.000600' }), ['OUTP OFF', 'CURR:RANG:AUTO 1']);
  assert.deepEqual(p({ 'CURR:RANG:AUTO': '0' }), ['OUTP OFF', 'CURR:RANG:AUTO 0']); // saved before the range was in it
  assert.deepEqual(p({ 'OUTP:REL': 'CLOS' }), ['OUTP OFF', 'OUTP:REL AUTO']);
  assert.match(importNote({ 'OUTP:REL': 'CLOS' }), /Auto/); assert.equal(importNote({ 'OUTP:REL': 'OPEN' }), null);
});
test('auto-range by hardware in an older file: loads, never sent, not saved any more', () => {
  const f = parseSettings(file({ 'CURR:RANG:MODE': 'HARD', 'CURR:RANG:LOW': '0.0003' }));
  assert.deepEqual(importPlan(f.settings, { 'CURR:RANG:MID': '0.04' }), ['OUTP OFF', 'CURR:RANG:LOW 0.0003']);
  assert.ok(!setQueries(() => true).includes('CURR:RANG:MODE'));
});
test('the discharge relay in an older file: loads, never sent', () => {
  const f = parseSettings(file({ VOLT: '3', 'OUTP:DISC': '1' }));
  assert.deepEqual(importPlan(f.settings, { VOLT: '1' }), ['OUTP OFF', 'VOLT 3']);
});
