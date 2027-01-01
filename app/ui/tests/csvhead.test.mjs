import test from 'node:test';
import assert from 'node:assert/strict';
import { blockText, csvSettings } from '../src/state/csvhead.ts';
import { readVolts } from '../src/state/seqfit.ts';
import { isSequenceCsv, isTimeCsv } from '../src/state/dropkind.ts';
import { parseCurveCsv } from '../src/state/battmath.ts';

const h = { app: 'PowerAnalyzer', version: '0.1.0', unit: 'PowerAnalyzer 7', started: '2026-12-23T08:00:01.000Z', firstAt: '2026-12-23T08:00:00.500Z', setV: 3.3, limitA: 0.5, firmware: '26.313', calDate: '2026-12-17', zeroPoints: 251, rangeAuto: true, lowA: 0.0004, midA: 0.04 };
test('every setting on its own line, plain letters', () => {
  assert.equal(csvSettings(h, 400000, 0.001), `# PowerAnalyzer: 0.1.0
# Unit: PowerAnalyzer 7
# Firmware: 26.313
# Started: 2026-12-23T08:00:00.500Z
# Set voltage: 3.3 V
# Output: -
# Current limit: 0.5 A
# Range: Auto, LOW up to 400 uA, MID up to 40 mA
# Calibration: 2026-12-17, 251 zero points
# Correction: On
# Sample rate: 400000 samples per second
# Averaging: Mean, min and max of 1 ms
`);
  assert.match(csvSettings(h, 400000, 0), /Averaging: None\n$/);
  assert.match(csvSettings(h, 400000, 0, 1, true), /Correction: Off, current as measured\n/);
});
test('what the file does not say is -, and no text breaks out of its line', () => {
  const t = csvSettings({ ...h, unit: 'a\r\nTime s,1', firmware: undefined, setV: null, calDate: undefined }, 400000, 0);
  assert.equal(t.split('\n').length, 13); assert.ok(t.trim().split('\n').every(l => l[0] === '#'));
  assert.match(t, /Firmware: -\n/); assert.match(t, /Set voltage: -\n/); assert.match(t, /Calibration: -\n/);
  assert.equal(csvSettings(null, 400000, 0).split('\n').length, 13);
  assert.match(csvSettings({ ...h, outOff: [] }, 4e5, 0, 2), /Output: On\n/); assert.match(csvSettings({ ...h, outOff: [[0, 1]] }, 4e5, 0, 2), /Output: Off in part\n/);
});
test('block lengths are exact', () => assert.deepEqual([1 / 400000, 0.0000075, 0.0012345, 1.25, 0.1].map(blockText), ['2.5 us', '7.5 us', '1.2345 ms', '1.25 s', '100 ms']));
test('the app reads its own export back, with and without the lines', () => {
  const body = 'Time s,Current mean A,Current min A,Current max A,Voltage mean V,Voltage min V,Voltage max V,Range,Samples,Gap\n0,1,1,1,3.3,3.2,3.4,0,400,0\n0.001,1,1,1,3.2,3.2,3.4,0,400,0\n';
  for (const t of [body, csvSettings(h, 400000, 0.001) + body, '\uFEFF' + csvSettings(h, 400000, 0.001).replace(/\n/g, '\r\n') + body]) {
    assert.ok(isTimeCsv(t) && !isSequenceCsv(t));
    assert.deepEqual(readVolts(t, 15), { t: [0, 0.001], v: [3.3, 3.2] });
  }
  const every = m => 'Time s,Current A,Voltage V,Range,Gap\n' + Array.from({ length: 100 }, (_, i) => `${(i * 2.5e-6).toFixed(7)},,${i < 5 || i > 95 || m(i) ? '' : 3},0,0\n`).join('');
  assert.equal(readVolts(every(i => i === 40), 15).v.length, 90); // off before and after, one slot not measured
  assert.equal(readVolts(every(i => i > 40 && i < 85), 15), 'Line 43 has no voltage.');
  assert.ok(isSequenceCsv('# a\n# b\nShape,Voltage V\n')); assert.ok('curve' in parseCurveCsv('# mine\n0,2\n100,3\n'));
});

test('an averaged CSV: each block holds the same number of rows', async () => {
  const { blockAt } = await import('../src/state/csvhead.ts');
  for (const [rate, per] of [[10_000, 1e-3], [10_000, 1e-4], [400_000, 1e-3], [1000, 0.01]]) for (const t0 of [0, 0.5, 12_345.6789]) {
    const n = Math.round(rate * per), rows = new Map();
    for (let i = 0; i < 20_000; i++) { const b = blockAt(t0 + i / rate, t0, per); rows.set(b, (rows.get(b) ?? 0) + 1); }
    const wrong = [...rows].slice(0, -1).filter(([, k]) => k !== n).length;
    assert.equal(wrong, 0, `${wrong} of ${rows.size} blocks of ${per} s at ${rate} a second from ${t0} s`);
  }
});
