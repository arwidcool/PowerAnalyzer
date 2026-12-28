// The one device-limit check (link/guard.ts) in every SCPI spelling, the battery maths and the curve import,
// and the commands of a sequence run.
import test from 'node:test';
import assert from 'node:assert/strict';
import { guardLink } from '../src/link/guard.ts';
import { addProfile, editProfile, removeProfile, activeId, LimitError } from '../src/state/limits.ts';
import { parseLine, parseNum } from '../src/state/scpi.ts';
import { TYPES } from '../src/state/batttypes.ts';
import { POINTS, ocvAt, packCurve, packTooHigh, drain, isEmpty, runtimeH, parseCurveCsv } from '../src/state/battmath.ts';
import { runCommands } from '../src/state/seqmath.ts';

/** A unit that records what reaches it and answers the queries the check asks. */
function fake(held = { 'VOLT?': '3.3', 'CURR:LIM?': '0.1', 'SOUR:BATT:CURV?': '3,3.5,4.2' }) {
  const got = [];
  return { got, held, kind: 'demo', where: 'x', onStream: () => () => {}, close() {}, async scpi(l) { got.push(l); return held[l] ?? ''; } };
}
const device = () => { addProfile('dut'); editProfile({ maxV: 3.6, maxA: 0.2 }); return () => removeProfile(activeId.value); };

test('over the limit is refused in every spelling and never reaches the unit', async () => {
  const off = device();
  const bad = ['VOLT 5', 'volt 5', 'VOLTage 5', 'SOUR:VOLT 5', 'SOURce:VOLTage 5', ':SOURce:VOLTage:LEVel:IMMediate:AMPLitude 5',
    'sour:volt:lev 5', 'VOLT 5000mV', 'VOLT 5V', 'VOLT MAX', 'VOLT 1;VOLT 5', 'VOLT 1;:SOUR:VOLT 5', 'OUTP OFF;VOLT 5', 'VOLT  5.0',
    'CURR 500mA', 'CURR 0.5', 'CURR:LIM 0.5', 'CURRent:LIMit 0.5', 'SOUR:CURR:LIM:AMPL 0.5', 'CURR:LIM MAX', 'CURR MAXimum',
    'SOUR:SEQ:ADD STEP,5,0.1,0,1,0', 'SOUR:SEQ:ADD RAMP,3,0.5,1,1,0', 'SOUR:BATT:CURV 3,4,5', 'APPL 5,1', '*RCL 1', 'CAL:POIN VSET,2', 'CAL:POIN iset,1'];
  for (const line of bad) {
    const u = fake(), g = guardLink(u);
    await assert.rejects(() => g.scpi(line), e => e instanceof LimitError, line);
    assert.ok(!u.got.includes(line), line);
  }
  off();
});
test('under the limit and queries pass', async () => {
  const off = device();
  for (const line of ['VOLT 3.3', 'VOLT 3600mV', 'VOLT?', 'VOLT? MAX', 'CURR:LIM 200mA', 'VOLT MIN', 'VOLT:PROT 5', 'OUTP OFF', '*IDN?']) {
    const u = fake(); await guardLink(u).scpi(line); assert.ok(u.got.includes(line), line);
  }
  off();
});
test('switching on checks what the unit already holds', async () => {
  const off = device();
  for (const line of ['OUTP ON', 'OUTP:STAT 1', 'OUTPut ON', 'SOUR:BATT:STAT ON']) {
    const u = fake({ 'VOLT?': '5', 'CURR:LIM?': '0.1', 'SOUR:BATT:CURV?': '3,4.2' });
    await assert.rejects(() => guardLink(u).scpi(line), LimitError, line);
    assert.ok(!u.got.includes(line), line);
  }
  await assert.rejects(() => guardLink(fake()).scpi('SOUR:SEQ:STAT ON'), /Send the sequence steps again/);
  const u = fake(), g = guardLink(u);
  for (const c of runCommands([{ shape: 'Step', v: 3, i: 0.1, ramp: 0, hold: 1, rec: false, stopA: null }], 1)) await g.scpi(c);
  assert.equal(u.got.at(-1), 'OUTP ON');
  off();
});
test('parser: long, short, several commands, suffixes', () => {
  assert.equal(parseLine('SOURce:VOLTage:LEVel 2')[0].key, parseLine('volt 2')[0].key);
  assert.equal(parseLine('VOLT 1;CURR:LIM 0.1').length, 2);
  assert.equal(parseNum('500mA', 0, 3), 0.5);
  assert.equal(parseNum('MAX', 0, 15), 15);
  assert.equal(parseNum('abc', 0, 15), null);
});

test('curves: 21 rising points, pack is cells times cell', () => {
  assert.equal(TYPES.length, 9);
  for (const t of TYPES) {
    assert.equal(t.curve.length, POINTS, t.id);
    for (let i = 1; i < POINTS; i++) assert.ok(t.curve[i] >= t.curve[i - 1], `${t.id} at ${i}`);
  }
  const c = TYPES[0].curve;
  assert.equal(ocvAt(c, 0), c[0]);
  assert.equal(ocvAt(c, 100), c[20]);
  assert.ok(Math.abs(ocvAt(c, 52.5) - (c[10] + c[11]) / 2) < 1e-9);
  assert.ok(Math.abs(packCurve(c, 3)[20] - 3 * c[20]) < 1e-9);
  assert.equal(packTooHigh(c, 3), false);
  assert.equal(packTooHigh(c, 4), true);
});
test('drain, empty and runtime', () => {
  // 1 mAh at 0.36 mA and 100x: 36 mA effective, 100 s for the whole charge.
  const d = drain(100, 0, 0.00036, 10, 0.001, 100);
  assert.ok(Math.abs(d.soc - 90) < 1e-9);
  assert.ok(Math.abs(d.usedAh - 0.0001) < 1e-12);
  assert.equal(drain(0.5, 0, 1, 10, 0.001, 100).soc, 0);
  assert.equal(isEmpty(0, 3.5, 3), true);
  assert.equal(isEmpty(50, 2.9, 3), true);
  assert.equal(isEmpty(50, 3.5, 3), false);
  assert.ok(Math.abs(runtimeH(50, 2.5, 0.125, 1) - 10) < 1e-9);
  assert.equal(runtimeH(50, 2.5, 0, 1), null);
});
test('curve import', () => {
  const ok = parseCurveCsv('charge,volts\n100,4.2\n0,3.0\n50,3.7\n');
  assert.equal(ok.curve.length, 21);
  assert.equal(ok.curve[0], 3);
  assert.equal(ok.curve[20], 4.2);
  assert.ok(Math.abs(ok.curve[5] - 3.35) < 1e-9);
  assert.equal(parseCurveCsv('0;3\n100;4').curve[10], 3.5);
  assert.equal(parseCurveCsv('').error, 'No curve points found.');
  assert.equal(parseCurveCsv('0,3\nx,y').error, 'Line 2 is not "charge, volts".');
  assert.equal(parseCurveCsv('0,3\n100,2').error, 'Volts must rise with charge.');
  assert.equal(parseCurveCsv('10,3\n100,4').error, 'The curve must cover 0 to 100 %.');
  assert.equal(parseCurveCsv('0,3\n101,4').error, 'Charge must be 0 to 100 %.');
  assert.equal(parseCurveCsv('0,3\n0,3.1\n100,4').error, 'Charge 0 % is there twice.');
});

test('sequence commands', () => {
  const c = runCommands([{ shape: 'Sine', v: 5, i: 0.5, ramp: 0.1, hold: 2, rec: false, stopA: null }, { shape: 'Step', v: 3, i: 0.1, ramp: 9, hold: 1, rec: false, stopA: 0.2 }], 3);
  assert.deepEqual(c, ['SOUR:SEQ:CLE', 'SOUR:SEQ:ADD SIN,5,0.5,0.1,2,0', 'SOUR:SEQ:ADD STEP,3,0.1,0,1,0.2', 'SOUR:SEQ:REP 3', 'SOUR:SEQ:STAT ON', 'OUTP ON']);
});
