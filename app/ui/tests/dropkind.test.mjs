import { test } from 'node:test';
import assert from 'node:assert/strict';
import { kindOfName, isSequenceCsv, sortFiles, refusal, countText } from '../src/state/dropkind.ts';

test('kind by name', () => {
  assert.deepEqual(['a.pacap', 'A.PACAP', 'x-p01.pacap', 'p.paproj', 'c.CSV', 'n.txt', 'pacap', 'a.pacap.zip', '.csv'].map(kindOfName),
    ['recording', 'recording', 'recording', 'project', 'csv', null, null, null, 'csv']);
});
test('the two CSV files', () => {
  assert.ok(isSequenceCsv('Shape,Voltage V,Current limit A\nHold,3.3'));
  assert.ok(isSequenceCsv('\uFEFFshape;Voltage'));
  assert.ok(!isSequenceCsv('charge,volts\n0,2.0\n100,3.0') && !isSequenceCsv('0,2\n100,3') && !isSequenceCsv(''));
});
test('several files sorted, order kept', () => {
  const s = sortFiles(['b.pacap', 'x.png', 'p.paproj', 'a.pacap', 'c.csv'].map(name => ({ name })));
  assert.deepEqual(Object.values(s).map(l => l.map(f => f.name)), [['p.paproj'], ['b.pacap', 'a.pacap'], ['c.csv'], ['x.png']]);
});
test('texts fit a toast', () => {
  assert.equal(refusal(['notes.txt']), 'notes.txt not opened. Drop .pacap, .paproj or .csv files.');
  assert.ok(refusal(['x'.repeat(300)]).length <= 100);
  assert.equal(refusal(['a', 'b']).slice(0, 7), '2 files'); assert.equal(countText(1), '1 file'); assert.equal(countText(0), '');
});
