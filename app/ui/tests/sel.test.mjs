// Selections table and battery life maths (state/selmath.ts): pure, fed with raw-sample statistics.
import test from 'node:test';
import assert from 'node:assert/strict';
import { rowOf, changePct, tableText, batteryLife, COLS } from '../src/state/selmath.ts';

const near = (a, b, tol = 1e-9) => assert.ok(Math.abs(a - b) <= tol * Math.max(1, Math.abs(b)), `${a} != ${b}`);
// Statistics as the engine hands them over: [mean, min, max], the seconds the valid samples cover, the valid samples.
const stats = (iMean, iMin, iMax, pMean, dur) => ({ a: [iMean, iMin, iMax], v: [3.3, 3.29, 3.3], p: [pMean, 0, 1], dur, n: Math.round(dur * 400000), gaps: 0, q: iMean * dur, e: pMean * dur });

test('row: charge and energy are the sums of the engine', () => {
  const r = rowOf(stats(96.3e-3, 1e-3, 117.9e-3, 0.3178, 0.07));
  near(r.charge, 96.3e-3 * 0.07); near(r.energy, 0.3178 * 0.07);
  near(r.meanI, 96.3e-3); near(r.maxI, 117.9e-3); near(r.minI, 1e-3); near(r.dur, 0.07);
});
test('row: a span with no valid sample is NaN, never zero', () => {
  for (const s of [null, undefined, { ...stats(1, 0, 1, 1, 0), n: 0 }, { ...stats(1, 0, 1, 1, 1), n: 0 }]) {
    const r = rowOf(s);
    assert.equal(r.fine, -1, 'no range known');
    for (const k of Object.keys(r).filter(k => k !== 'fine')) assert.ok(Number.isNaN(r[k]), `${k} of ${JSON.stringify(s)}`);
  }
});
test('two spans add up: the whole holds the charge of its parts', () => {
  const a = rowOf(stats(8.41e-3, 0, 42e-3, 0.0278, 2.4)), b = rowOf(stats(4.19e-6, 0, 11e-6, 1.4e-5, 17.6));
  // mean of the union, weighted by the seconds each covers
  const mean = (a.meanI * a.dur + b.meanI * b.dur) / (a.dur + b.dur);
  near(rowOf(stats(mean, 0, 42e-3, 0, a.dur + b.dur)).charge, a.charge + b.charge);
});
test('column list holds the four default and the five more', () => {
  assert.deepEqual(COLS.map(c => c.id), ['meanI', 'maxI', 'minI', 'meanV', 'meanP', 'charge', 'energy', 'dur', 'unmeas']);
});
test('change in percent against the reference', () => {
  near(changePct(7.34, 6.74), 8.902077151335311, 1e-9); near(changePct(6.16, 6.74), -8.605341246290802, 1e-9);
  assert.ok(Number.isNaN(changePct(1, 0))); assert.ok(Number.isNaN(changePct(NaN, 1))); assert.ok(Number.isNaN(changePct(1, NaN)));
});
test('table text: header, then one tab separated line per row', () => {
  assert.equal(tableText(['Name', 'Mean I'], [['Whole', '1 mA'], ['View', '-']]), 'Name\tMean I\nWhole\t1 mA\nView\t-');
});

const base = { capacity: 220, selfPct: 0, marginPct: 0, activeA: 0.1, activeS: 0.07, sleepA: 4e-6, sleepS: 59.93 };
test('battery: mean current is the time weighted mean of the two parts', () => {
  const r = batteryLife(base);
  near(r.meanA, (0.1 * 0.07 + 4e-6 * 59.93) / 60);
  near(r.perDay, r.meanA * 24 * 1000);
  near(r.activeShare, 0.1 * 0.07 / (0.1 * 0.07 + 4e-6 * 59.93));
});
test('battery: no self discharge and no margin is capacity over the daily draw', () => {
  const r = batteryLife(base);
  near(r.days, 220 / r.perDay, 1e-9);
  assert.equal(r.capped, false);
});
test('battery: the margin keeps part of the capacity back', () => {
  const r = batteryLife({ ...base, marginPct: 10 });
  near(r.days, 198 / batteryLife(base).perDay, 1e-9);
});
test('battery: self discharge shortens it, by the per day loss of what remains', () => {
  const none = batteryLife({ ...base, marginPct: 10 }), some = batteryLife({ ...base, marginPct: 10, selfPct: 2 });
  assert.ok(some.days < none.days);
  // by hand: day by day, the way the panel says it works
  let rem = 220, d = 0; const per = none.perDay, floor = 22;
  for (;;) { const loss = per + rem * 0.02 / 30; if (rem - loss <= floor) { d += (rem - floor) / loss; break; } rem -= loss; d++; }
  near(some.days, d, 1e-12);
});
test('battery: a load of zero with no self discharge never ends, capped', () => {
  const r = batteryLife({ ...base, activeA: 0, sleepA: 0 });
  assert.equal(r.days, Infinity); assert.equal(r.capped, true);
});
test('battery: a very small load stops at the day limit and says so', () => {
  const r = batteryLife({ ...base, activeA: 0, sleepA: 1e-9 });
  assert.equal(r.capped, true); assert.equal(r.days, 36500);
});
test('battery: missing or impossible inputs give null, not a number', () => {
  for (const bad of [{ capacity: NaN }, { capacity: 0 }, { activeS: NaN }, { sleepA: NaN }, { marginPct: 100 }, { selfPct: -1 }, { activeS: 0, sleepS: 0 }])
    assert.equal(batteryLife({ ...base, ...bad }), null, JSON.stringify(bad));
});
