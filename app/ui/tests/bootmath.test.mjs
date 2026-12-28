// Repeat start-up: a run out of rows, the figures over the runs, the raw bytes kept, the CSV.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { BOOT_DEF, RunAcc, SPS, bootCsv, checkBoot, ranks, rawToDrop, settleTime, stat } from '../src/state/bootmath.ts';

const ROW = 18;
/** One sample a row: `of(k)` gives [amps, volts] of sample k, null for a sample with no value. */
function feed(acc, n, of, chunk = 997) {
  const rows = new Float64Array(ROW * chunk);
  for (let k = 0; k < n && !acc.done;) {
    let j = 0;
    for (; j < chunk && k < n; j++, k++) {
      const s = of(k), o = j * ROW; rows.fill(0, o, o + ROW); rows[o] = k;
      if (s) { const [a, v] = s; rows[o + 1] = rows[o + 2] = rows[o + 3] = a; rows[o + 4] = v; rows[o + 9] = a * v; rows[o + 12] = 1; }
    }
    acc.take(rows, j);
  }
}
/** Off for 1000 samples, then on: 10 mA, one sample of 200 mA, after 20 ms 1 mA. */
const boot = k => (k < 1000 ? [0, 0.001] : [k === 1000 + 4321 ? 0.2 : k < 1000 + 0.02 * SPS ? 0.01 : 0.001, 3.3]);

test('settings', () => {
  assert.deepEqual(checkBoot(BOOT_DEF), []);
  assert.deepEqual(checkBoot({ ...BOOT_DEF, runs: 1 }), ['Runs: 2 to 100.']);
  assert.deepEqual(checkBoot({ ...BOOT_DEF, runs: 101 }), ['Runs: 2 to 100.']);
  assert.equal(checkBoot({ runs: 2.5, on: 0, off: 0, discharge: false }).length, 3);
});
test('time 0 is the rise of the voltage, peak and charge are of every sample', () => {
  const acc = new RunAcc(0.1, 3.3);
  feed(acc, 1000 + 0.2 * SPS, boot);
  assert.equal(acc.onset, 1000);
  assert.ok(acc.done);
  const r = acc.result();
  assert.equal(r.peak, 0.2);
  const want = (0.01 * 0.02 * SPS + 0.001 * 0.08 * SPS + (0.2 - 0.01)) / SPS;
  assert.ok(Math.abs(r.charge - want) < 1e-12, `${r.charge} is not ${want}`);
  assert.ok(Math.abs(r.energy - want * 3.3) < 1e-11);
  assert.ok(Math.abs(r.settle - 0.02) < 1e-9, `${r.settle}`);
  assert.equal(r.missing, 0);
  assert.equal(r.curve.mx.length, 2000);
  assert.ok(Math.max(...r.curve.mx) > 0.19, 'the one sample is in the curve');
});
test('a voltage still there before the start, samples lost, no rise', () => {
  const acc = new RunAcc(0.01, 3.3);
  feed(acc, 20000, k => (k < 1000 ? [0, 1.2] : k >= 2000 && k < 2100 ? null : [0.01, 3.3]));
  assert.equal(acc.onset, 1000);
  assert.ok(Math.abs(acc.result().missing - 100 / SPS) < 1e-12);
  const dead = new RunAcc(0.01, 3.3);
  feed(dead, 20000, () => [0, 0.001]);
  assert.equal(dead.onset, null);
  assert.equal(dead.done, false);
});
test('settled: near the end value from then on, or not at all', () => {
  const at = f => Float32Array.from({ length: 100 }, (_, k) => f(k));
  assert.equal(settleTime(at(() => 0.001), 1), 0);
  assert.equal(settleTime(at(k => (k < 30 ? 0.1 : 0.001)), 1), 0.3);
  assert.equal(settleTime(at(k => (k === 95 ? 0.1 : 0.001)), 1), null);
  assert.equal(settleTime(at(k => k ** 4 * 1e-9), 1), null);
  assert.equal(settleTime(at(() => NaN), 1), null);
});
const run = (f, extra = {}) => ({ curve: { mean: Float32Array.from({ length: 50 }, (_, k) => f(k)) }, peak: 0.2, charge: 1e-3, settle: 0.1, energy: 3.3e-3, missing: 0, ...extra });
test('the median run and the one that differs most', () => {
  const runs = [run(() => 0.010), run(() => 0.011), run(k => (k < 20 ? 0.05 : 0.0105)), run(() => 0.0105)];
  assert.deepEqual(ranks(runs), { median: 3, odd: 2 });
  assert.deepEqual(ranks(runs.slice(0, 2)), { median: 0, odd: null });
  assert.deepEqual(ranks([run(() => 1), run(() => 1), run(() => 1)]), { median: 0, odd: null });
  assert.deepEqual(ranks([]), { median: null, odd: null });
});
test('mean, lowest, highest, spread; a run that did not settle is left out of its row', () => {
  const s = stat([1, 2, null, 3]);
  assert.deepEqual([s.n, s.mean, s.min, s.max, s.sd], [3, 2, 1, 3, 1]);
  assert.equal(stat([null]), null);
  assert.equal(stat([5]).sd, 0);
});
test('raw bytes: the oldest go first, the median and the odd run stay longest', () => {
  assert.deepEqual(rawToDrop([10, 10, 10], 0, 1, 100), []);
  assert.deepEqual(rawToDrop([10, 10, 10, 10, 10], 0, 1, 30), [2, 3]);
  assert.deepEqual(rawToDrop([10, 10, 10, 10], 0, 1, 10), [2, 3, 0]);
  assert.deepEqual(rawToDrop([10, 0, 10, 10], null, null, 20), [0]);
  assert.deepEqual(rawToDrop([50], 0, null, 10), [0]);
});
test('CSV', () => {
  const csv = bootCsv('# head\n', [run(() => 0.01), run(() => 0.01, { settle: null, peak: 0.4 }), run(() => 0.02)]).split('\n');
  assert.equal(csv[0], '# head');
  assert.equal(csv[1], 'Run,Peak A,Charge C,Settled s,Energy J,Not read s,Mark');
  assert.equal(csv[2], '1,0.2,0.001,0.1,0.0033,0,Median');
  assert.equal(csv[3], '2,0.4,0.001,,0.0033,0,');
  assert.equal(csv[4], '3,0.2,0.001,0.1,0.0033,0,Differs most');
  assert.equal(csv[5].split(',')[0], 'Mean');
  assert.equal(csv[7], 'Highest,0.4,0.001,0.1,0.0033,,');
  assert.equal(csv[8].split(',')[0], 'Spread');
});
