// The demo unit takes and refuses what the next firmware does (src/net/Scpi.cpp), and every command the app sends passes.
import test from 'node:test';
import assert from 'node:assert/strict';
import { demoLink, CAPS } from '../src/link/demo.ts';
import { guardLink } from '../src/link/guard.ts';
import { parseLine } from '../src/state/scpi.ts';
import { stayEnd } from '../src/state/seqrec.ts';
import { runCommands } from '../src/state/seqmath.ts';
import { checkSequence } from '../src/state/seqcheck.ts';
import { drivenElsewhere, drivenRefusal, readRefusal, DRIVEN } from '../src/state/viewonly.ts';

const unit = async (q, run) => { const l = demoLink(q); const s = x => l.scpi(x), no = (x, code) => assert.rejects(s(x), e => e.code === code, x); try { await run(s, no, l); } finally { l.close(); } };

test('the firmware: its words, its commands, none of the others', () => unit('', async (s, no) => {
  assert.equal(await s('SYST:CAP?'), CAPS);
  for (const x of ['MMEM:CARD?', 'MMEM:LOG?', 'MMEM:EJEC', 'DIG:PULS 1,5', 'DIG:MODE?', 'DIG:I2C:SCAN?']) await no(x, -113);
  assert.equal(await s('DIG:DIR?;DIG:OUTP?'), '0;0'); await s('DIG:DIR 0'); await no('DIG:DIR 1', -221); await no('DIG:OUTP 1,1', -221);
  assert.equal(await s('SYSTem:POWer:SOURce?'), 'USB,20.940');
  assert.match(await s('syst:faul:log?'), /^35,"Current limit trip",\d+,3312,33,"Over-voltage",9\.91E\+37,3642$/);
  assert.equal(await s('SYST:COMM:DRIV?'), '1');
  assert.equal(await s('SENSe:CURRent:DC:ZERO:AUTO?'), '1'); await s('CURR:ZERO:AUTO OFF'); assert.equal(await s('CURR:ZERO:AUTO?'), '0');
  assert.match(await s('OUTP:MODE:EVEN?'), /^\d+,\d+\.\d{6}$/);
  assert.equal(await s('SYST:STR?'), '0,0,0,0,0');
}));
test('the refusals of the firmware', () => unit('', async (s, no) => {
  await no('OUTP:DISC ON', -221); await no('VOLT:MAX 2', -221); await no('CURR:MAX 0.1', -221);          // output on, 3.3 V, 0.5 A
  await s('CURR:RANG 3'); await s('OUTP OFF'); await no('OUTP:REL CLOS', -221); await s('OUTP:REL OPEN'); await no('OUTP ON', -221); await s('OUTP:REL AUTO');
  await s('CURR 0'); await no('OUTP ON', -221); await s('CURR 0.5');
  await s('CURR:RANG:AUTO ON'); await s('CURR:RANG:AUTO OFF'); assert.equal(await s('CURR:RANG?'), '0.000600'); // the range of the moment, not the one before
  await s(`SOUR:BATT:CURV ${Array.from({ length: 21 }, (_, i) => 3 + i * 0.06).join(',')}`); await no('SOUR:BATT:STAT ON', -221); // 4.2 V over the 3.6 V trip
  await s('SOUR:SEQ:ADD STEP,3,0.5,0,5,0'); await s('SOUR:SEQ:STAT ON');
  for (const x of ['CURR:LIM 0.5', 'VOLT 1', 'SOUR:SEQ:CLE']) await no(x, -221);
  for (const x of stayEnd([{ i: 0.4 }])) await s(x);   // the order the app ends a run with
  assert.equal(await s('CURR:LIM?'), '0.400000');
}));
test('error codes of the parser', () => unit('', async (s, no) => {
  await no('SYST:REB 1', -108); await no('SYST:FACT now', -108); await no('SYST:POW:SOUR? 1', -108); await no('CURR:ZERO:AUTO', -109);
  await no('CURR:RANG:LOW 500e-6', -222); await no('CURR:RANG:LOW -1', -222); await no('CURR:RANG:LOW 300uV', -131); await no('CURR:RANG:LOW x', -104);
  await no('CURR:RANG:MODE FAST', -224); await no('SOUR:BATT:STAT 1', -224); await no('POW:LIM 6', -222); await no('CURR:PROT:DEL 2', -222); await no('VOLT:PROT 0', -222);
  await no('SOUR:SEQ:ADD STEP,1,0,0,1,0', -222); await no('SOUR:SEQ:ADD STEP,1,1,0,1', -109); await no('SYST:COMM:LAN:MASK "255.255.255.0"', -221);
  await no('MMEM:DEL', -109); await no('MMEM:DEL "a b"', -257); await no('MMEM:DEL "NONE.PAV"', -256); await no('MMEM:DEL "PA.VER"', -221);
}));
test('auto-range settings: long and short words, units, ends, read back', () => unit('', async (s, no) => {
  await no('CURR:RANG:MODE HARD', -224); await s('CURR:RANG:MODE SOFT'); assert.equal(await s('CURR:RANG:MODE?'), 'SOFT');
  assert.equal(await s('CURR:RANG:LOW? MIN;:CURR:RANG:LOW? MAX;:CURR:RANG:MID? MIN;:CURR:RANG:MID? MAX'), '0.000200;0.000450;0.020000;0.050000');
  await s('CURR:RANG:LOW 300uA'); assert.equal(await s('CURR:RANG:LOW?'), '0.000300');
  await s('CURR:RANG:MID 0.035'); assert.equal(await s('CURR:RANG:MID?'), '0.035000');
  await s('CURR:RANG:LOW MAX'); assert.equal(await s('CURR:RANG:LOW?'), '0.000450');
  await s('OUTP:REL CLOSED'); assert.equal(await s('OUTP:REL?'), 'CLOS');
}));
test('factory reset keeps the output off, a file goes', () => unit('', async (s, no) => {
  await s('CURR:RANG:LOW 300uA'); await s('SYST:FACT');
  assert.equal(await s('OUTP?'), '0'); assert.equal(await s('CURR:RANG:LOW?'), '0.000400'); await no('OUTP ON', -221);
  await s('MMEM:DEL "CLIP01.PAV"'); assert.ok(!(await s('MMEM:CAT?')).includes('CLIP01.PAV'));
}));
test('a probe of an unknown command leaves no error behind', async () => {
  await unit('?fw=old', async s => { assert.equal(await s('SYST:CAP?;*OPC?;SYST:ERR?'), '1;-113,"Undefined header"'); assert.equal(await s('SYST:ERR?'), '0,"No error"'); });
  await unit('', async s => assert.equal(await s('SYST:STR?;*OPC?;SYST:ERR?'), '0,0,0,0,0;1;0,"No error"'));
});
test('the sequences the check lets through are taken', () => unit('', async s => {
  const st = x => ({ shape: 'Step', v: 3.3, i: 0.5, ramp: 0, hold: 0.1, rec: false, stopA: null, ...x });
  const steps = [st({}), st({ shape: 'Ramp', ramp: 0.2 }), st({ shape: 'Sine', ramp: 0.001, hold: 0.5 }), st({ stopA: 0.4 })], lim = { v: 15, i: 3, trip: 16 };
  assert.deepEqual(checkSequence(steps, lim), []);
  await s('VOLT:MAX 15.2');
  for (const c of runCommands(steps, 3)) await s(c);
  assert.deepEqual(checkSequence([st({ i: 0 }), st({ hold: 40000 })], lim), ['Step 1: current limit is 0.', 'Step 2: longer than 10 h.']);
}));
test('a second page may only ask, output off is not stopped by the app', async () => {
  await unit('?driver=2', async (s, no, l) => {
    assert.equal(await s('SYST:COMM:DRIV?'), '2'); await no('VOLT 1', -203); await no('VOLT 1;VOLT?', -203);
    const g = guardLink(l); drivenElsewhere.value = true;
    try {
      await assert.rejects(g.scpi('VOLT 1'), { message: DRIVEN }); assert.equal(await g.scpi('OUTP?'), '1');
    } finally { drivenElsewhere.value = false; }
  });
  await unit('?driver=raw', async (s, _no, l) => { assert.equal(l.takes, true); assert.equal(guardLink(l).takes, true); await s('VOLT 1'); assert.equal(await s('VOLT?'), '1.000000'); });
  for (const x of ['OUTP OFF', 'OUTP 0', 'VOLT?', 'SYST:STR?']) assert.equal(drivenRefusal(x), null, x);
  for (const x of ['OUTP ON', 'SYST:REB', 'OUTP OFF;VOLT 3', 'SOUR:BATT:STAT ON']) assert.equal(drivenRefusal(x), DRIVEN, x);
  assert.ok(readRefusal('OUTP:MODE:EVEN?')); assert.equal(readRefusal('SYST:FAUL:LOG?'), null);
});
test('the unit says that a setting changed: it passes the limit check', () => {
  let cb = null, n = 0; const l = guardLink({ kind: 'device', id: 1, where: '', scpi: async () => '', onStream: () => () => {}, onChange: f => { cb = f; }, close() {} });
  l.onChange(() => n++); cb(); assert.equal(n, 1);
  assert.doesNotThrow(() => guardLink({ kind: 'demo', id: 1, where: '', scpi: async () => '', onStream: () => () => {}, close() {} }).onChange(() => {}));
});
test('headers of the firmware are known, long and short', () => {
  for (const [x, k] of [['SYSTem:REBoot', 'SYST:REB'], ['SYSTem:FACTory', 'SYST:FACT'], ['SYSTem:RECord', 'SYST:REC'], ['SOURce:VOLTage:MAXimum', 'VOLT:MAX'], ['CURRent:MAXimum', 'CURR:MAX'],
    ['MMEMory:CATalog', 'MMEM:CAT'], ['MMEMory:DELete', 'MMEM:DEL'], ['OUTPut:MODE:EVENt', 'OUTP:MODE:EVEN'], ['SENSe:CURRent:DC:ZERO:IMMediate', 'CURR:ZERO'], ['SYSTem:STReam', 'SYST:STR']]) {
    assert.equal(parseLine(x)[0].key, k, x); assert.equal(parseLine(k)[0].key, k, k);
  }
});
test('?gaps: frames that did not go out are counted and the clock goes on', async () => {
  const l = demoLink('?gaps'), got = []; l.onStream(b => got.push(new DataView(b.buffer).getUint32(28, true)));
  try { await new Promise(r => setTimeout(r, 1300)); assert.equal(got.reduce((a, b) => a + b, 0), 12000); assert.equal((await l.scpi('SYST:STR?')).split(',')[0], '6'); } finally { l.close(); }
});
