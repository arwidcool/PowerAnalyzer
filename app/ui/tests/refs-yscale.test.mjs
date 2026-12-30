// Offset axis labels (shell/axisLabels.ts), Y scale limits and max hold (state/ymath.ts), the change against a
// reference (state/selmath.ts). Expected values are written by hand or read back from the text on screen.
import test from 'node:test';
import assert from 'node:assert/strict';
import { axisLabels, labelDigits, placeLabels, logTicks, tickLabels } from '../src/shell/axisLabels.ts';
import { parseLimit, checkLimits, limitText, roundLimits, grow, outside } from '../src/state/ymath.ts';
import { changePct } from '../src/state/selmath.ts';

const near = (a, b, tol = 1e-9) => assert.ok(Math.abs(a - b) <= tol * Math.max(1e-12, Math.abs(b)), `${a} != ${b}`);
/** Text of a label back to a number, the way a person reads it. */
const back = t => { const m = /^([−-]?[\d.]+)(?: ([mµn]?)[AVW])?/.exec(t); return Number(m[1].replace('−', '-')) * ({ m: 1e-3, 'µ': 1e-6, n: 1e-9 }[m[2]] ?? 1); };

test('offset: the mockup, 3.3 V in steps of 1 mV', () => {
  const a = axisLabels([3.3, 3.299, 3.298, 3.297], 0.001, 'V');
  assert.equal(a.base, '3.3000 V +');
  assert.deepEqual(a.labels, ['0', '−1.0 mV', '−2.0 mV', '−3.0 mV']);
});
test('offset only from five digits on', () => {
  assert.equal(labelDigits(3.3, 0.001), 5); assert.equal(labelDigits(3.3, 0.01), 4); assert.equal(labelDigits(0.4, 0.2), 2);
  const a = axisLabels([3.32, 3.31, 3.3], 0.01, 'V');
  assert.equal(a.base, null); assert.deepEqual(a.labels, ['3.32 V', '3.31 V', '3.30 V']);
  assert.equal(axisLabels([0.4, 0.2, 0], 0.2, 'W').base, null);
});
test('offset: the roundest tick is the base, also between the others and below zero', () => {
  const a = axisLabels([0.10002, 0.10001, 0.1, 0.09999], 1e-5, 'A');
  assert.equal(back(a.base), 0.1); near(a.baseValue, 0.1);
  assert.deepEqual(a.labels, ['20 µA', '10 µA', '0', '−10 µA']);
  const b = axisLabels([-4.999, -5, -5.001], 0.001, 'V');
  assert.equal(b.baseValue, -5); assert.deepEqual(b.labels, ['1.0 mV', '0', '−1.0 mV']);
});
test('offset: base plus label is the tick, over many levels and steps', () => {
  let n = 0;
  for (const level of [15, 3.3, 1.2345, 0.25, 0.0421, 3.1e-3, 4.2e-6, -7.77]) for (const mul of [1, 2, 2.5, 5]) for (let e = -4; e >= -6; e--) {
    const step = mul * 10 ** (Math.floor(Math.log10(Math.abs(level))) + e), k0 = Math.round(level / step);
    const ticks = [3, 2, 1, 0].map(i => +((k0 + i) * step).toPrecision(12));
    const a = axisLabels(ticks, step, 'V'); assert.ok(a.base, `${level} ${step}`);
    ticks.forEach((t, i) => { const sum = back(a.base) + back(a.labels[i]); assert.ok(Math.abs(sum - t) < step * 0.01, `${a.base} ${a.labels[i]} is ${sum}, not ${t}`); });
    assert.equal(new Set(a.labels).size, 4); n++;
  }
  assert.equal(n, 96);
});
test('offset: a narrow axis drops zeros of the base, never its value', () => {
  const a = axisLabels([3.3, 3.29999, 3.29998], 1e-5, 'V', t => t.length <= 9);
  assert.equal(back(a.base), 3.3); assert.ok(a.base.length <= 9, a.base);
  assert.equal(back(axisLabels([3.29991, 3.2999, 3.29989], 1e-5, 'V', () => false).base), 3.2999);
});
test('labels keep 12 px between them at every track height', () => {
  for (let ph = 28; ph <= 400; ph++) for (const n of [2, 3, 5, 9]) for (const first of [null, 11]) for (const shift of [0, 3, 6]) {
    const ys = Array.from({ length: n }, (_, i) => 5 + shift + i * (ph - 12 - shift) / n).filter(y => y < ph - 4);
    const p = [first, ...placeLabels(ys, first, ph - 4)].filter(y => y !== null);
    for (let i = 1; i < p.length; i++) assert.ok(p[i] - p[i - 1] >= 12 - 1e-9, `${ph} ${n}: ${p}`);
    placeLabels(ys, first, ph - 4).forEach((y, i) => { if (y !== null) assert.ok(y - ys[i] <= 7 && y - ys[i] >= 0 && y <= ph - 4); });
  }
});
test('log axis: decades, then 2 and 5, then even steps', () => {
  assert.deepEqual(logTicks(1e-6, 0.2, 'A').labels, ['1 µA', '10 µA', '100 µA', '1 mA', '10 mA', '100 mA']);
  assert.deepEqual(logTicks(2e-3, 9e-3, 'A').labels, ['2 mA', '5 mA']);
  assert.deepEqual(logTicks(0.011, 0.019, 'A').labels, tickLabels([0.012, 0.014, 0.016, 0.018], 'A'));
});

test('limits: units, prefixes, and the prefix the field had', () => {
  near(parseLimit('1 µA', 'A'), 1e-6); near(parseLimit('200 mA', 'A'), 0.2); near(parseLimit('200mA', 'A', 'µA'), 0.2);
  near(parseLimit('300', 'A', 'mA'), 0.3); near(parseLimit('3,3', 'V'), 3.3); near(parseLimit('−5 mV', 'V'), -0.005);
  near(parseLimit('0.5 A', 'A', 'mA'), 0.5); near(parseLimit('2 \u03bcA', 'A'), 2e-6);
  for (const t of ['', 'abc', '5 V', '1..2', '3 mm']) assert.ok(Number.isNaN(parseLimit(t, 'A', 'mA')), t);
});
test('limits: bad ones are refused with the field and the reason', () => {
  assert.deepEqual(checkLimits(1e-6, 0.2, true), { lo: 1e-6, hi: 0.2 });
  assert.deepEqual(checkLimits(-1, 2, false), { lo: -1, hi: 2 });
  assert.equal(checkLimits(NaN, 1, false).at, 'lo'); assert.equal(checkLimits(0, NaN, false).at, 'hi');
  assert.match(checkLimits(2, 1, false).err, /below high/); assert.match(checkLimits(1, 1, false).err, /below high/);
  assert.match(checkLimits(0, 1, true).err, /log axis/); assert.match(checkLimits(-2, -1, true).err, /log axis/);
  assert.ok('err' in checkLimits(0, Infinity, false)); assert.ok('err' in checkLimits(1, 1 + 1e-12, false));
});
test('limits: the text reads back as the same value', () => {
  for (const v of [0, 1e-6, 0.2, 3, 16, -0.005, 1.2345678e-4, 45]) near(parseLimit(limitText(v, 'A'), 'A'), v);
  assert.equal(limitText(1e-6, 'A'), '1 µA'); assert.equal(limitText(0.2, 'A'), '200 mA'); assert.equal(limitText(0, 'V'), '0 V');
});
test('Fixed starts at round limits that hold the shown range', () => {
  assert.deepEqual(roundLimits([1e-6, 0.13], true), [1e-6, 0.2]);
  assert.deepEqual(roundLimits([0, 0.4123], false), [0, 0.42]);
  for (const r of [[3.29612, 3.30051], [-0.013, 0.7], [4.1e-6, 9.9e-6]]) { const q = roundLimits(r, false); assert.ok(q[0] <= r[0] && q[1] >= r[1] && q[1] - q[0] < 1.3 * (r[1] - r[0]), `${q}`); }
});
test('max hold: the range after each step is the least and most seen so far', () => {
  const seen = [[1, 2], [1.5, 1.8], [0.5, 1], [3, 9], [2, 3]], lows = [1, 1, 0.5, 0.5, 0.5], highs = [2, 2, 2, 9, 9];
  let h;
  seen.forEach((r, i) => { h = grow(h, r); assert.deepEqual(h, [lows[i], highs[i]]); });
});
test('edge marks: every column outside the limits is in a mark, none for a trace inside', () => {
  const mn = [1, 1, 1, NaN, 1, -3, 1, 1], mx = [2, 9, 2, NaN, 9, 2, 2, 2];
  assert.deepEqual(outside(mn, mx, 8, 0, 5, 1), [[1, 1, 1], [4, 4, 1], [5, 5, -1]]);
  assert.deepEqual(outside(mn, mx, 8, 0, 5, 10), [[1, 4, 1], [5, 5, -1]]);
  assert.deepEqual(outside(mn, mx, 8, -5, 10), []);
});
test('change: shown mean over reference mean less one, the mockup figures', () => {
  for (const [ref, txt] of [[341.2e-6, '-8.0'], [388.0e-6, '-19.1'], [452.6e-6, '-30.7']]) {
    const c = changePct(313.8e-6, ref); near(c, (313.8e-6 / ref - 1) * 100, 1e-9); assert.equal(c.toFixed(1), txt);
  }
  assert.ok(Number.isNaN(changePct(1, 0))); assert.ok(Number.isNaN(changePct(NaN, 1)));
});

test('axis labels at 5 nA per division', () => {
  assert.deepEqual(tickLabels([0, 5e-9, 10e-9, 15e-9, 20e-9, 25e-9], 'A'), ['0 nA', '5 nA', '10 nA', '15 nA', '20 nA', '25 nA']);
  assert.deepEqual(tickLabels([-10e-9, -5e-9, 0, 5e-9], 'A'), ['−10 nA', '−5 nA', '0 nA', '5 nA']);
  assert.deepEqual(tickLabels([995e-9, 1000e-9, 1005e-9], 'A'), ['0.995 µA', '1.000 µA', '1.005 µA']);
  const a = axisLabels([4.21e-6, 4.205e-6, 4.2e-6], 5e-9, 'A');
  assert.deepEqual([a.base, a.labels], ['4.2000 µA +', ['10.0 nA', '5.0 nA', '0']]);
});

test('current scale stops at 5 nA per division', async () => {
  const { atLeast, I_SPAN } = await import('../src/state/ymath.ts');
  const near = (a, b) => assert.ok(Math.abs(a - b) < 1e-15, `${a} != ${b}`);
  let r = atLeast([1e-9, 3e-9], false); near(r[1] - r[0], I_SPAN); near((r[0] + r[1]) / 2, 2e-9);
  assert.deepEqual(atLeast([0, 1e-6], false), [0, 1e-6]);
  assert.deepEqual(atLeast([1e-9, 1e-3], true), [5e-9, 1e-3]);
  assert.match(checkLimits(0, 2e-8, false, true).err, /25 nA/); assert.deepEqual(checkLimits(0, 2.5e-8, false, true), { lo: 0, hi: 2.5e-8 });
  assert.match(checkLimits(1e-9, 1, true, true).err, /5 nA/); assert.deepEqual(checkLimits(0, 2e-8, false), { lo: 0, hi: 2e-8 });
});
