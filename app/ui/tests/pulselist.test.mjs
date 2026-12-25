import test from 'node:test';
import assert from 'node:assert/strict';
import { findPulses, groupPulses } from '../src/state/pulses.ts';
import { pulseCsv, pulseRows, sortRows } from '../src/state/pulselist.ts';
// 1 ms rows of 10 samples: pulses at 10 (5 rows, 2 A), 30 (2 rows, 5 A), 50 (5 rows, 2 A), 90 to the end.
const n = 95, R = { n, t: [], amax: [], a: [], cnt: [], gap: [] };
for (let i = 0; i < n; i++) { const v = (i >= 10 && i < 15) || (i >= 50 && i < 55) ? 2 : i >= 30 && i < 32 ? 5 : i >= 90 ? 1 : 0; R.t.push(100 + i / 1000); R.amax.push(v); R.a.push(v); R.cnt.push(10); R.gap.push(i === 40 ? 3 : 0); }
const f = findPulses(R, 0, n, { level: 0.5, rowDur: 0.001, sps: 10000 }); groupPulses(f, 0.001);
const rows = pulseRows(f.pulses, R, ['Radio', 'Short'], 100, 10000);
const near = (a, b) => assert.ok(Math.abs(a - b) < 1e-9, `${a} ${b}`);

test('a row for every pulse, figures by hand', () => {
  assert.equal(rows.length, 4); near(rows[0].start, 0.01); near(rows[0].len, 0.005); near(rows[0].q, 0.01); near(rows[0].mean, 2); assert.equal(rows[1].peak, 5);
  assert.deepEqual(rows.map(r => r.type), ['Radio', 'Short', 'Radio', 'Cut']);
});
test('rest: from end to start, none for the first or across lost samples', () => {
  assert.ok(isNaN(rows[0].rest)); near(rows[1].rest, 0.015); assert.ok(isNaN(rows[2].rest)); near(rows[3].rest, 0.035);
});
test('sort by each column, no value last both ways, ties in time order', () => {
  const o = (c, d) => sortRows(rows, c, d).map(r => r.n);
  assert.deepEqual(o('peak', true), [2, 1, 3, 4]); assert.deepEqual(o('peak', false), [4, 1, 3, 2]); assert.deepEqual(o('n', true), [4, 3, 2, 1]);
  assert.deepEqual(o('rest', true), [4, 2, 1, 3]); assert.deepEqual(o('rest', false), [2, 4, 1, 3]); assert.deepEqual(o('type', false), [4, 1, 3, 2]);
});
test('CSV reads back to the same figures', () => {
  const l = pulseCsv(rows).trim().split('\n').map(x => x.split(',')); assert.equal(l.length, 5); assert.equal(l[0].length, 9); assert.ok(l.every(x => x.length === 9));
  near(+l[2][1], 0.03); near(+l[2][6], 5 * 20 / 10000); assert.equal(l[1][7], '');
  assert.match(pulseCsv([{ ...rows[0], type: 'a, "b"' }]), /"a, ""b"""/);
});
