// I/V sweep: its voltages, and points out of rows made of a known diode, with the start of the run unknown.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { checkSweep, findStart, pointOf, stepIn, sweepCsv, sweepRate, sweepSteps, sweepVolts, ticks, SWEEP_DEF } from '../src/state/sweepmath.ts';
import { runCommands } from '../src/state/seqmath.ts';

const S = p => ({ ...SWEEP_DEF, ...p }), L = { v: 15, i: 3, trip: 16 };
test('voltages', () => {
  assert.deepEqual(sweepVolts(S({ start: 0, stop: 0.3 })), [0, 0.1, 0.2, 0.3]);
  assert.deepEqual(sweepVolts(S({ start: 1, stop: 0.75 })), [1, 0.9, 0.8, 0.75]);
  assert.deepEqual(sweepVolts(S({ start: 0, stop: 0.2, both: true })), [0, 0.1, 0.2, 0.1, 0]);
  assert.equal(sweepVolts(S({ stop: 15, step: 0.01 })).length, 1501);
});
test('refusals', () => {
  assert.deepEqual(checkSweep(S({}), L), []);
  assert.deepEqual(checkSweep(S({ stop: 16 }), L), ['Voltage: 0 to 15 V.']); assert.deepEqual(checkSweep(S({ stop: 5 }), { ...L, trip: 5 }), ['Voltage reaches the 5 V trip.']);
  assert.deepEqual(checkSweep(S({ limit: 4 }), L), ['Current limit: up to 3 A.']); assert.deepEqual(checkSweep(S({ stop: 15, step: 0.01 }), L), ['Over 256 points.']);
  assert.deepEqual(checkSweep(S({ step: 0 }), L), ['Step: 5 mV or more.']); assert.deepEqual(checkSweep(S({ stop: 0 }), L), ['Start and stop are the same.']);
  assert.deepEqual(checkSweep(S({ dwell: 0.01 }), L), ['Time per step: 50 ms to 60 s.']); assert.equal(checkSweep(S({ start: -1 }), L).length, 1); assert.equal(checkSweep(S({ stop: 1e9, step: 0.005 }), { ...L, v: 2e9, trip: null }).length, 1);
});
test('the unit gets one run of steps and then ends it', () => {
  const c = runCommands(sweepSteps(S({ start: 1, stop: 2, step: 1 })), 1);
  assert.deepEqual(c, ['SOUR:SEQ:CLE', 'SOUR:SEQ:ADD STEP,1,0.1,0,0.2,0', 'SOUR:SEQ:ADD STEP,2,0.1,0,0.2,0', 'SOUR:SEQ:REP 1', 'SOUR:SEQ:STAT ON', 'OUTP ON']);
});
/** Rows of a run that begins at `t0`: a diode behind 10 ohm, the output settling in 3 ms, the limit holding it down. */
function rows(set, t0, rate, { noise = 0, lose = () => false, off = Infinity } = {}) {
  const volts = sweepVolts(set), n = Math.round((t0 + volts.length * set.dwell + 0.5) * rate), per = 4e5 / rate, r = { n, t: [], v: [], a: [], amin: [], amax: [], cnt: [], lostN: [] };
  const iOf = v => { let lo = 0, hi = 1; for (let k = 0; k < 60; k++) { const i = (lo + hi) / 2; if (i * 10 + 0.05 * Math.log(1 + i / 1e-9) > v) hi = i; else lo = i; } return lo; };
  const memo = volts.map(v => { const i = Math.min(iOf(v), set.limit); return [i < set.limit ? v : i * 10 + 0.05 * Math.log(1 + i / 1e-9), i]; });
  let s = 1; const rnd = () => { s = s * 16807 % 2147483647; return s / 2147483647 - 0.5; };
  for (let k = 0; k < n; k++) {
    const t = k / rate, q = Math.floor((t - t0) / set.dwell), live = q >= 0 && q < volts.length && t < off, [V, I] = live ? memo[q] : [0, 0];
    const e = live ? Math.exp(-(t - t0 - q * set.dwell) / 0.003) : 0, from = live && q > 0 ? memo[q - 1][0] : 0, v = V + (from - V) * e, x = lose(t);
    r.t.push(t); r.v.push(v + noise * rnd()); r.a.push(I + 1e-3 * e); r.amin.push(I - 1e-6); r.amax.push(I + 1e-6); r.cnt.push(x ? 0 : per); r.lostN.push(x ? per : 0);
  }
  return { r, volts, memo };
}
test('the points are the diode, wherever the run began', () => {
  for (const set of [S({ stop: 2 }), S({ stop: 2, both: true, dwell: 0.05 }), S({ start: 2, stop: 0.5, step: 0.05 }), S({ stop: 0.5, step: 0.005, dwell: 0.1 }), S({ stop: 3, limit: 0.02 })]) for (const [t0, err] of [[1, 0.05], [1.0037, 0.3], [0.9, -0.2]]) {
    const { r, volts, memo } = rows(set, t0, 10_000, { noise: 1e-3 }), at = findStart(r, volts, set.dwell, t0 + err);
    assert.ok(Math.abs(at - t0) < set.dwell * 0.09, `${JSON.stringify(set)} start ${at} is not ${t0}`);
    volts.forEach((v, k) => {
      assert.ok(stepIn(r, at, set.dwell, k)); const p = pointOf(r, at, set, volts, k);
      assert.ok(Math.abs(p.i - memo[k][1]) < 5e-7 + 1e-3 * Math.exp(-set.dwell * 0.4 / 0.003), `${k}: ${p.i} is not ${memo[k][1]}`); assert.ok(Math.abs(p.v - memo[k][0]) < 1e-3 + Math.exp(-set.dwell * 0.4 / 0.003));
      assert.equal(p.set, v); assert.ok(Math.abs(p.n - 0.4 * set.dwell * 4e5) <= 81, `${p.n}`); assert.equal(p.held, memo[k][1] >= set.limit); assert.equal(p.back, set.both && k > (volts.length - 1) / 2);
    });
  }
});
test('no voltage that follows: no points. Lost samples are counted, a point without samples is none', () => {
  const set = S({ stop: 2 }), dead = rows(set, 1, 10_000, { off: 0 }); assert.equal(findStart(dead.r, dead.volts, set.dwell, 1), null);
  const { r, volts } = rows(set, 1, 10_000, { lose: t => (t >= 1.13 && t < 1.14) || (t >= 1.3 && t < 1.4) }), a = pointOf(r, 1, set, volts, 0);
  assert.equal(a.lost, 4000); assert.equal(a.n, 28_000); assert.equal(pointOf(r, 1, set, volts, 1), null);
  assert.ok(!stepIn(r, 1, set.dwell, 5, 2.1)); assert.ok(stepIn(r, 1, set.dwell, 5, 2.2));
});
test('CSV, rate, ticks', () => {
  assert.equal(sweepCsv('# a: b\n', [{ set: 1, back: false, v: 1.00012, i: 1.5e-6, lo: 1e-6, hi: 2e-6, n: 9, lost: 0, held: false }]), '# a: b\nPoint,Direction,Set V,Voltage V,Current A,Lowest A,Highest A,Samples,Lost,At limit\n1,Forth,1,1.00012,0.0000015,0.000001,0.000002,9,0,0\n');
  assert.equal(sweepRate(0.2, 20, 2e6), 10_000); assert.equal(sweepRate(60, 256 * 60, 2e6), 100); assert.deepEqual(ticks(0, 3.3, 5), [0, 1, 2, 3]); assert.deepEqual(ticks(-0.1, 0.1, 4), [-0.1, -0.05, 0, 0.05, 0.1]);
});
