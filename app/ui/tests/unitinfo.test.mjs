import test from 'node:test';
import assert from 'node:assert/strict';
import * as U from '../src/state/unitinfo.ts';

test('input: source and voltage, no reading is no number', () => {
  assert.equal(U.supplyText('DC,20.940'), 'DC input, 20.94 V');
  assert.equal(U.supplyText('USB,9.91E+37'), 'USB-C');
  assert.deepEqual(U.supplyNow('USB,20.024'), { src: 'USB-C', volts: 20.024, bad: '' });
  assert.match(U.supplyNow('USB,4.850').bad, /20 V 3 A/);
  assert.match(U.supplyNow('DC,16.990').bad, /24 V/);
  assert.match(U.supplyNow('DC,26.100').bad, /too high/);
  assert.equal(U.supplyNow('DC,24.000').bad, '');
  assert.match(U.supplyNow('DC,9.91E+37').bad, /not measured/);
  assert.equal(U.supplyNow(''), null);
  for (const s of [undefined, '', '9.91E+37']) assert.equal(U.supplyText(s), '-');
});
test('fault history: names with commas, before the restart, none', () => {
  assert.deepEqual(U.parseFaultLog('35,"Current limit trip",12,3312,33,"Over, voltage",9.91E+37,0'), [
    { code: 35, name: 'Current limit trip', ago: 12, value: 3312 }, { code: 33, name: 'Over, voltage', ago: null, value: 0 }]);
  assert.deepEqual(U.parseFaultLog('0,"No fault",0,0'), []);
  assert.deepEqual(U.parseFaultLog(null), []);
});
test('limits', () => {
  assert.deepEqual(U.parseLimits('3,0.012500'), { n: 3, s: 0.0125 });
  assert.equal(U.parseLimits(null), null); assert.equal(U.parseLimits('x'), null);
});
test('losses: counted from the first answer, and over a restart of the unit', () => {
  assert.equal(U.parseLoss(null), null); assert.equal(U.parseLoss('1,2'), null); assert.equal(U.parseLoss('1,2,x,0,0'), null);
  let r = U.lossStep(null, U.parseLoss('100,90,10,0,0'));
  assert.deepEqual(U.lossList(r), []);
  r = U.lossStep(r, [103, 91, 12, 0, 0]);
  assert.deepEqual(U.lossList(r), [{ why: 'No answer from the PC', n: 4096 }, { why: 'PC not reading', n: 2048 }]);
  r = U.lossStep(r, [1, 0, 0, 1, 0]);
  r = U.lossStep(r, [2, 0, 0, 1, 1]);
  assert.equal(U.lossText(U.lossList(r)), 'No answer from the PC: 4,096, PC not reading: 2,048, Unit loop late: 2,048, Unit buffer full: 2,048');
});
test('files: page after page, empty card', async () => {
  const all = Array.from({ length: 45 }, (_, i) => `"F${i}.PAV",${i},2026-12-01`), asked = [];
  const ask = async q => { asked.push(q); const a = all.slice(Number(q.split(' ')[1] ?? 0)).slice(0, 20); return a.join(',') || '"",0,0'; };
  const f = await U.allFiles(ask);
  assert.equal(f.length, 45); assert.deepEqual(f[44], { name: 'F44.PAV', bytes: 44, date: '2026-12-01' });
  assert.deepEqual(asked, ['MMEM:CAT?', 'MMEM:CAT? 20', 'MMEM:CAT? 40']);
  assert.deepEqual(await U.allFiles(async () => '"",0,0'), []);
});
test('files the unit runs from, by the firmware list', () => {
  for (const n of ['INDEX.HTM', 'APP.JS', 'ENGINE.WSM', 'BAR400.WF2', 'FAVICON.ICO', 'PA.VER', 'NOTE.TXT', 'FONTS.BIN', 'PANEL.BIN']) assert.ok(U.unitFile(n), n);
  for (const n of ['CLIP01.PAV', 'LOG.CSV', 'DATA.BIN']) assert.ok(!U.unitFile(n), n);
});
