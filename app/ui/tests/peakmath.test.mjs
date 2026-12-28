import assert from 'node:assert/strict'; import test from 'node:test';
import { envelope, cutPeaks, clearOf, withClear, withRaw, placeLabels, pickWindows, halfWidth, peakLine, timeLabel, peakDigits } from '../src/state/peakmath.ts';

const cols = (n, f) => { const mn = new Float64Array(n), mx = new Float64Array(n); for (let i = 0; i < n; i++) [mn[i], mx[i]] = f(i); return { mn, mx }; };
const peak = (at, v, side = 1) => ({ a: at, b: at, at, v, side });

test('envelope: zoomed out, a mean never lowers a peak', () => {
  // from one picked point a column on: current and power from the history's lowest and highest, the voltage as picked
  for (const [s, r, a] of [[5, 10000, 1], [600, 100, 1], [5, 10000, 0], [0.088, 10000, 1]]) assert.deepEqual(envelope(s, 880, r, a), { rate: r, avg: a, rows: true });
  // held far back the history has 1 ms rows: read again, lowest and highest of each block
  assert.deepEqual(envelope(0.2, 880, 10000, 1, 400), { rate: 10000, avg: 2, rows: false });
});
test('envelope: zoomed in to single points, the mean stays', () => {
  for (const [s, r] of [[0.03, 10000], [20, 10], [5, 400000], [0.087, 10000]]) assert.deepEqual(envelope(s, 880, r, 1), { rate: r, avg: 1, rows: false });
});
test('envelope: points finer than a history row keep their rate', () => { assert.deepEqual(envelope(0.04, 880, 100000, 1), { rate: 100000, avg: 2, rows: false }); });

// one point in four columns, raw samples 1 spread around it, a mean of 10 to 10.3
const means = (spike, at) => { const v = i => 10 + (i % 7) * 0.05, has = i => i % 4 === 0;
  return { shown: cols(400, i => (has(i) ? [v(i), v(i)] : [NaN, NaN])), raw: cols(400, i => (has(i) ? [v(i) - 0.5 - (i % 3) * 0.1, i === at ? spike : v(i) + 0.5 + (i % 5) * 0.05] : [NaN, NaN])) }; };
test('noise past a scale of means is no peak, a spike is one', () => {
  const { shown, raw } = means(16, 200), cut = c => cutPeaks(c, 400, 9.9, 10.5, 1);
  assert.ok(cut(raw).length > 100);
  const clear = clearOf(raw, shown, 400, 40);
  assert.deepEqual(cut(clear).map(p => [p.a, p.b, p.v, p.side]), [[200, 200, 16, 1]]);
  const m = withClear(shown, clear);
  assert.equal(m.mx[200], 16); assert.equal(m.mx[196], shown.mx[196], 'the trace itself is not moved');
});
// noise of a real shape: the same samples in columns of 1 to 45, drawn raw and as means of 40
test('noise is no peak at any zoom, a spike in it is one', () => {
  let r = 7; const rnd = () => (r = (r * 16807) % 2147483647) / 2147483647, gauss = () => Math.sqrt(-2 * Math.log(rnd())) * Math.cos(2 * Math.PI * rnd());
  for (const per of [1, 3, 10, 45]) for (const mean of [true, false]) for (const spike of [0, 12]) {
    const n = 880, y = Float64Array.from({ length: n * per }, () => 100 + gauss()); if (spike) y[y.length >> 1] += spike;
    const raw = cols(n, i => { const s = y.subarray(i * per, (i + 1) * per); return [Math.min(...s), Math.max(...s)]; });
    const shown = cols(n, i => { const a = Math.floor(i * per / 40) * 40, s = y.subarray(a, a + 40), m = s.reduce((p, q) => p + q, 0) / s.length; return [m, m]; });
    const c = clearOf(raw, mean ? shown : null, n, per), k = [...c.mx, ...c.mn].filter(v => v === v).length;
    assert.equal(k, spike ? 1 : 0, `${per} samples a column, ${mean ? 'means' : 'raw'}, spike ${spike}: ${k}`);
  }
});
test('pulses of every fourth point are peaks, not noise', () => {
  const shown = cols(100, i => [i % 4 ? 2 : 28, i % 4 ? 2 : 28]), raw = cols(100, i => (i % 4 ? [1, 4] : [2, 66]));
  assert.equal(cutPeaks(clearOf(raw, shown, 100, 40), 100, -5, 40, 1).length, 25);
});
test('a peak the means show too keeps its highest sample', () => {
  const at = i => i >= 50 && i < 54, shown = cols(200, i => (at(i) ? [90, 90] : [2, 2])), raw = cols(200, i => (at(i) ? [89, 91] : [1, 3]));
  assert.deepEqual(cutPeaks(clearOf(raw, shown, 200, 40), 200, 0, 5, 1).map(p => [p.a, p.b, p.v]), [[50, 53, 91]]);
});
test('peaks: each run past a limit with its most extreme sample', () => {
  const c = cols(100, i => [i === 70 ? -3 : 0, i === 20 ? 5 : i === 22 ? 9 : i === 50 ? 2 : 1]);
  assert.deepEqual(cutPeaks(c, 100, -1, 1.5).map(p => [p.at, p.v, p.side]), [[22, 9, 1], [50, 2, 1], [70, -3, -1]]);
});
test('peaks: columns without a sample are no value', () => {
  const c = cols(20, i => (i % 3 ? [NaN, NaN] : [0, i === 9 ? 4 : 0]));
  assert.deepEqual(cutPeaks(c, 20, -1, 1).map(p => [p.at, p.v]), [[9, 4]]);
});
test('In scale: the span takes every raw sample', () => {
  assert.deepEqual(withRaw([0, 1.3], cols(4, i => [-0.2, i === 2 ? 2.05 : 1])), [-0.2, 2.05]);
  assert.deepEqual(withRaw([0, 1], cols(2, () => [NaN, NaN])), [0, 1]);
});

const widths = l => l.map(() => 40), peakVal = (l, o) => l[o.peak].v;
const apart = out => out.every((a, i) => out.every((b, j) => i === j || a.row !== b.row || Math.abs(a.x - b.x) > 40));
test('labels: up to eight peaks each get one, never over each other', () => {
  const l = [peak(10, 5), peak(14, 4), peak(18, 3), peak(500, 1)];
  const out = placeLabels(l, widths(l), 900, 3);
  assert.equal(out.length, 4); assert.ok(apart(out));
});
test('labels: in a crowd only the tallest of each neighbourhood', () => {
  const l = Array.from({ length: 100 }, (_, i) => peak(i * 9, i === 37 ? 9 : 1 + (i % 5) / 10));
  const out = placeLabels(l, widths(l), 900, 3);
  assert.ok(out.length >= 4 && out.length <= 9, `${out.length}`);
  assert.equal(out[0].peak, 37);
  assert.ok(out.every(o => o.row === 0)); assert.ok(apart(out));
});
test('labels: in a crowd no height twice', () => {
  const l = Array.from({ length: 20 }, (_, i) => peak(i * 44, i === 4 ? 2.05 : 0.07 + (i % 3) * 1e-3));
  assert.deepEqual(placeLabels(l, widths(l), 900, 3, () => 0.005).map(o => +peakVal(l, o).toFixed(4)), [2.05, 0.072]);
});
test('labels: inside the plot', () => {
  const l = [peak(0, 2), peak(899, 3)];
  assert.deepEqual(placeLabels(l, widths(l), 900, 1).map(o => o.x).sort((a, b) => a - b), [4, 856]);
});

test('windows: the tallest in time order, equal ones the newest', () => {
  assert.deepEqual(pickWindows([peak(10, 2), peak(20, 0.4), peak(30, 0.2), peak(40, 0.3)], 3).map(p => p.at), [10, 20, 40]);
  const train = Array.from({ length: 20 }, (_, i) => peak(i * 40, 0.118 + (i % 3) * 1e-4));
  assert.deepEqual(pickWindows(train, 3).map(p => p.at), [680, 720, 760]);
});
test('half width: over columns without a sample', () => {
  assert.deepEqual(halfWidth([0, 0, 6, 10, 6, 1, 0], 7), [2, 4]);
  assert.deepEqual(halfWidth([0, NaN, 8, NaN, 10, NaN, 0], 7), [2, 4]);
});
test('line over the track', () => {
  const t = v => `${v} A`;
  assert.equal(peakLine([peak(1, 2.05), peak(9, 0.4), peak(5, -1, -1)], 'labels', 2.05, t), '2 peaks above scale, up to 2.05 A');
  assert.equal(peakLine([peak(5, -1, -1)], 'labels', 1, t), '1 dip below scale, down to -1 A');
  assert.equal(peakLine([], 'scale', 2.05, t), 'Peaks in scale, up to 2.05 A');
  assert.equal(peakLine([], 'labels', 2, t), 'Peaks'); assert.equal(peakLine([], 'labels', 2, t, 1), 'Peaks up to 2 A');
  assert.equal(peakLine([{ ...peak(5, 2), b: 40 }], 'labels', 2, t), 'Peaks above scale, up to 2 A', 'one wide run may be many');
  assert.equal(peakLine([peak(5, -1, -1)], 'scale', 2.05, t), 'Peaks in scale, up to 2.05 A');
  assert.equal(timeLabel(91e-6), '91 µs'); assert.equal(timeLabel(0.0021), '2.1 ms');
});
test('digits of a value on a narrow scale', () => { assert.equal(peakDigits(2.05, 0.08), 3); assert.equal(peakDigits(0.118, 0.12), 3); assert.equal(peakDigits(3.299, 0.0005), 5); });
