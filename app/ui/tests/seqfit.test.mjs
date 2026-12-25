import test from 'node:test';
import assert from 'node:assert/strict';
import { readVolts, pointVolts, columnVolts, fitVolts, voltAt, drawVolts, FLOOR } from '../src/state/seqfit.ts';
import { stepSeconds, runCommands } from '../src/state/seqmath.ts';
import { checkSequence } from '../src/state/seqcheck.ts';
const L = { v: 15, i: 3, trip: null };
const total = f => f.steps.reduce((a, s) => a + stepSeconds(s), 0);
/** The largest distance of the steps from y(t), found by walking the time in small pieces. */
const walk = (f, y, n = 20000, skip = () => false) => { let e = 0; for (let k = 0; k < n; k++) { const x = (k + 0.5) / n * f.seconds; if (!skip(x)) e = Math.max(e, Math.abs(voltAt(f.steps, x) - y(x))); } return e; };

test('a file: names, units, separators', () => {
  assert.deepEqual(readVolts('Time s,Voltage V\n0,3.3\n1,5\n', 15), { t: [0, 1], v: [3.3, 5] });
  assert.deepEqual(readVolts('0,3.3\r\n1,5\r\n', 15), { t: [0, 1], v: [3.3, 5] });
  assert.deepEqual(readVolts('time_ms;I;volt_mV\n0;1;3300\n500,5;1;5000\n', 15), { t: [0, 0.5005], v: [3.3, 5] });
  assert.deepEqual(readVolts('Voltage (V)\tTime (ms)\n3.3\t0\n5\t2\n', 15).t, [0, 0.002].map(Number));
  assert.deepEqual(readVolts('Time s,Current mean A,Voltage mean V\n0,1,3\n1,1,4\n', 15), { t: [0, 1], v: [3, 4] });
});
test('a file that cannot be used says why, and no value is bent to fit', () => {
  assert.equal(readVolts('0,3\n1,16\n', 15), 'Line 2: 16 V. The unit makes 0 to 15 V.');
  assert.equal(readVolts('0,3\n1,-1\n', 15), 'Line 2: -1 V. The unit makes 0 to 15 V.');
  assert.equal(readVolts('0,3\n2,3\n1,3\n', 15), 'Line 3: the time goes back.');
  assert.equal(readVolts('0,3\n1,x\n', 15), 'Line 2 is not a time and a voltage.');
  assert.equal(readVolts('time,current\n0,1\n', 15), 'No voltage column.');
  assert.match(readVolts('0,3\n', 15), /Two points/); assert.match(readVolts('', 15), /Two points/);
});
test('few points: exact, as ramps', () => {
  const f = fitVolts(pointVolts({ t: [5, 6, 8, 9], v: [3, 3, 5, 1] }, false), 0.5);
  assert.ok(f.err < 1e-5, `${f.err}`); assert.equal(f.seconds, 4); assert.ok(Math.abs(total(f) - 4) < 1e-9);
  const y = x => x < 1 ? 3 : x < 3 ? 3 + (x - 1) : 5 - 4 * (x - 3);
  assert.ok(walk(f, y) < 1e-4); assert.deepEqual(checkSequence(f.steps, L), []);
});
test('few points held: one step each, no error', () => {
  const f = fitVolts(pointVolts({ t: [0, 1, 3], v: [3.3, 5, 2] }, true), 0.5);
  assert.deepEqual(f.steps.map(s => [s.shape, s.v, s.hold]), [['Step', 3.3, 1], ['Step', 5, 2], ['Step', 2, 0.00025]]); assert.equal(f.err, 0);
});
test('a jump in the file (the same time twice) stays a jump', () => {
  const f = fitVolts(pointVolts({ t: [0, 1, 1, 2], v: [3, 3, 5, 5] }, false), 0.5);
  assert.deepEqual(f.steps.map(s => [s.shape, s.v, s.hold]), [['Step', 3, 1], ['Step', 5, 1]]); assert.equal(f.err, 0);
});
test('a long curve: 256 steps at most, the error it says is the error there is', () => {
  const y = x => 3.7 + 0.5 * Math.cos(x / 3) - 0.03 * x + 0.2 * Math.sin(x * 2), n = 50_001, t = Array.from({ length: n }, (_, k) => k / 1000);
  const f = fitVolts(pointVolts({ t, v: t.map(y) }, false), 0.5);
  const w = walk(f, y, 200_000);
  assert.ok(f.steps.length <= 256); assert.ok(f.err < 0.003, `${f.err}`); assert.ok(Math.abs(w - f.err) < 5e-5, `${w} against ${f.err}`);
  assert.ok(Math.abs(total(f) - 50) < 1e-6); assert.equal(runCommands(f.steps, 1).length, f.steps.length + 4); assert.deepEqual(checkSequence(f.steps, L), []);
  // the time it names is where the error is
  assert.ok(Math.abs(Math.abs(voltAt(f.steps, f.at) - y(f.at)) - f.err) < 5e-5);
});
test('fewer steps, larger error, still the true one', () => {
  const y = x => 5 + 2 * Math.sin(x), t = Array.from({ length: 10_001 }, (_, k) => k / 1000), d = pointVolts({ t, v: t.map(y) }, false);
  const a = fitVolts(d, 0.5, 8), b = fitVolts(d, 0.5, 40);
  assert.ok(a.steps.length <= 8 && b.steps.length <= 40); assert.ok(a.err > b.err * 5);
  for (const f of [a, b]) assert.ok(Math.abs(walk(f, y, 100_000) - f.err) < 1e-3 * 2, `${walk(f, y, 100_000)} ${f.err}`);
});
test('noise under a millivolt makes no steps of its own', () => {
  let s = 1; const r = () => { s = (s * 16807) % 2147483647; return s / 2147483647 - 0.5; };
  const n = 8192, mn = new Float64Array(n), mx = new Float64Array(n);
  for (let c = 0; c < n; c++) { const m = 3.3 + r() * 2e-4; mn[c] = m - 1.5e-4; mx[c] = m + 1.5e-4; }
  const f = fitVolts(columnVolts(mn, mx, 10, () => 0), 0.5);
  assert.equal(f.steps.length, 1); assert.ok(Math.abs(f.steps[0].v - 3.3) < 1e-4); assert.ok(f.err < FLOOR && f.err > 1.5e-4);
});
test('a recording: jumps land where the samples pass them, not at a column', () => {
  // 3 V, 5 V at 1.0037 s, 2 V at 2.0061 s; columns of 10 ms
  const n = 300, mn = new Float64Array(n), mx = new Float64Array(n), at = [1.0037, 2.0061], y = x => x < at[0] ? 3 : x < at[1] ? 5 : 2;
  for (let c = 0; c < n; c++) { const a = y(c / 100), b = y((c + 0.9999) / 100); mn[c] = Math.min(a, b); mx[c] = Math.max(a, b); }
  const d = columnVolts(mn, mx, 3, c => (c === 100 ? at[0] : at[1])), f = fitVolts(d, 0.5);
  assert.equal(d.edges, 2); assert.deepEqual(f.steps.map(s => [s.v, s.hold]), [[3, 1.0037], [5, 1.0024], [2, 0.9939]]); assert.equal(f.err, 0);
});
test('a jump exactly between two columns', () => {
  const f = fitVolts(columnVolts(Float64Array.of(3, 3, 5, 5), Float64Array.of(3, 3, 5, 5), 4, () => 0), 1);
  assert.deepEqual(f.steps.map(s => [s.v, s.hold]), [[3, 2], [5, 2]]); assert.equal(f.edges, 1);
});
test('a dip that comes back is not hidden: it is in the error', () => {
  const mn = new Float64Array(3000).fill(3.3), mx = new Float64Array(3000).fill(3.3); mn[1500] = 2.8;
  const f = fitVolts(columnVolts(mn, mx, 3, () => 0), 0.5);
  assert.ok(f.err >= 0.25 && f.err <= 0.5, `${f.err}`); assert.ok(Math.abs(f.at - 1.5) < 0.01); assert.equal(f.edges, 0);
  assert.ok(walk(f, () => 3.3, 60_000, x => x > 1.4999 && x < 1.5011) < FLOOR, 'the rest is not moved for it');
});
test('time without a voltage: the step before is held, and it is said', () => {
  const v = Float64Array.of(3, 3, NaN, NaN, 5, 5), d = columnVolts(v, v, 6, () => 0), f = fitVolts(d, 0.5);
  assert.equal(d.lost, 2); assert.deepEqual(f.steps.map(s => [s.v, s.hold]), [[3, 4], [5, 2]]);
});
test('more jumps than steps: the error says so', () => {
  const v = Array.from({ length: 600 }, (_, k) => k % 2 ? 5 : 3), f = fitVolts(pointVolts({ t: v.map((_, k) => k), v }, true), 0.5);
  assert.ok(f.steps.length <= 256); assert.ok(Math.abs(f.err - 1) < 1e-5);
});
test('a staircase of 600 small steps held: joined, error as walked', () => {
  const v = Array.from({ length: 600 }, (_, k) => 3 + k * 0.001 + (k % 7) * 0.0003), t = v.map((_, k) => k * 0.01), f = fitVolts(pointVolts({ t, v }, true), 0.5);
  const w = walk(f, x => v[Math.min(599, Math.floor(x / 0.01 + 1e-9))], 60_000);
  assert.ok(f.steps.length <= 256 && f.err < 0.0025, `${f.steps.length} ${f.err}`); assert.ok(Math.abs(w - f.err) < 2e-5, `${w} ${f.err}`);
});
test('dense points on a slope: no run of shortest steps, the start alone is off', () => {
  const t = Array.from({ length: 20_001 }, (_, k) => k / 10_000), y = x => 4 + 1.1 * x + 0.02 * Math.sin(9 * x), f = fitVolts(pointVolts({ t, v: t.map(y) }, false), 0.5, 256, 0.000119);
  assert.ok(f.steps.filter(s => stepSeconds(s) < 0.0003).length <= 2); assert.ok(f.err < 0.0005, `${f.err}`); assert.ok(f.at < 0.001 || f.err < 0.00015); assert.ok(Math.abs(walk(f, y, 200_000) - f.err) < 3e-5);
});
test('it starts on a slope: the shortest step, then the ramps', () => {
  const f = fitVolts(pointVolts({ t: [0, 1, 2], v: [3.3, 5, 2] }, false), 0.5), y = x => x < 1 ? 3.3 + 1.7 * x : 5 - 3 * (x - 1);
  assert.deepEqual(f.steps.map(s => [s.shape, s.v]), [['Step', 3.30042], ['Ramp', 5], ['Ramp', 2]]);
  assert.ok(Math.abs(f.err - 1.7 * 0.00025) < 2e-5, `${f.err}`); assert.ok(Math.abs(walk(f, y, 80_000) - f.err) < 5e-5); assert.deepEqual(checkSequence(f.steps, L), []);
});
test('100 random curves: the error it says is the walked one, times add up, the check passes', () => {
  let s = 7; const r = () => { s = (s * 16807) % 2147483647; return s / 2147483647; };
  for (let q = 0; q < 100; q++) {
    const n = 5 + Math.floor(r() * 400), held = r() < 0.5, t = [0], v = [r() * 15];
    for (let k = 1; k < n; k++) { t.push(t[k - 1] + 0.001 + r() * 0.1); v.push(r() < 0.1 ? r() * 15 : Math.min(15, Math.max(0, v[k - 1] + (r() - 0.5) * 0.1))); }
    const f = fitVolts(pointVolts({ t, v }, held), 0.5, 60), y = x => { let k = 0; while (k + 1 < n && t[k + 1] <= x) k++; return held || k + 1 >= n ? v[k] : v[k] + (v[k + 1] - v[k]) * (x - t[k]) / (t[k + 1] - t[k]); };
    // both sides of each point and each start of a step, a little away from it
    let w = 0, a = 0; const near = [...t]; for (const x of f.steps) { near.push(a, a + x.ramp); a += stepSeconds(x); }
    for (const x of near) for (const z of [x - 3e-6, x + 3e-6]) if (z > 0 && z < f.seconds) w = Math.max(w, Math.abs(voltAt(f.steps, z) - y(z)));
    assert.ok(Math.abs(w - f.err) < 0.045 /* 3 us on the steepest slope, 15 V in 1 ms */, `${q}: ${w} against ${f.err}`); assert.ok(Math.abs(total(f) - f.seconds) < 1e-5); assert.deepEqual(checkSequence(f.steps, L), []); assert.ok(f.steps.length <= 60);
  }
});
test('drawn columns hold the extremes', () => {
  const d = drawVolts(pointVolts({ t: [0, 1, 2], v: [1, 5, 2] }, false), 100);
  assert.equal(Math.max(...d.mx), 5); assert.equal(Math.min(...d.mn), 1); assert.ok(d.mn.every(x => x === x));
});
