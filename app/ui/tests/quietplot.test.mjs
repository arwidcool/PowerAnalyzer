// 12-27: the scale does not fill the plot with the unit's own noise, marks on peaks do not blink, the range strip never goes.
import test from 'node:test';
import assert from 'node:assert/strict';
import { fitScale, leastHeight, scaleSpan } from '../src/state/plotmath.ts';
import { clearOf, cutPeaks, PeakMemory, placeLabels } from '../src/state/peakmath.ts';
import { rangeRuns } from '../src/state/rangeruns.ts';

const LOW = Int8Array.from({ length: 1000 }, () => 0), share = (a, b, s) => (b - a) / (s[1] - s[0]);
test('noise alone takes a fifth of the height at most, in every range, raw and averaged', () => {
  for (const [r, rms] of [[0, 0.7e-6], [1, 33e-6], [2, 2.5e-3]]) for (const per of [1, 40]) {
    const pp = 7 * rms / Math.sqrt(per), a = 4e-6 - pp / 2, b = 4e-6 + pp / 2, s = fitScale(a, b, [0, 3], leastHeight('I', a, b, LOW.map(() => r), per));
    assert.ok(share(a, b, s) <= 0.21, `${r} ${per}: ${share(a, b, s)}`); assert.ok(s[0] < a && s[1] > b);
  }
});
test('a steady voltage is a line, not its last digits; a real step still fills the plot', () => {
  const s = fitScale(3.2995, 3.3005, [0, 16], leastHeight('V', 3.2995, 3.3005, LOW, 40)); assert.ok(share(3.2995, 3.3005, s) < 0.05);
  const t = fitScale(0, 5, [0, 16], leastHeight('V', 0, 5, LOW, 40)); assert.ok(share(0, 5, t) > 0.6);
});
test('pulses far above the noise fill the plot as before', () => {
  const s = fitScale(0, 0.002, [0, 3], leastHeight('I', 0, 0.002, LOW, 1)); assert.deepEqual(s, fitScale(0, 0.002, [0, 3]));
});
test('power without a known voltage still has a scale', () => {
  const s = fitScale(0, 1e-5, [0, 45], leastHeight('P', 0, 1e-5, LOW, 40, NaN)); assert.ok(isFinite(s[0]) && isFinite(s[1]));
});
test('a peak at the border of the noise does not switch on and off from frame to frame', () => {
  const N = 600, mem = new PeakMemory(); let seed = 7; const rnd = () => (seed = seed * 16807 % 2147483647) / 2147483647;
  let without = 0, withMem = 0, a = null, b = null;
  for (let f = 0; f < 200; f++) {
    const mn = new Float64Array(N), mx = new Float64Array(N); for (let i = 0; i < N; i++) { mn[i] = -1 - rnd() * 0.2; mx[i] = 1 + rnd() * 0.2; }
    mx[300] = 1.1 + 1.25 * 2.2 + (rnd() - 0.5) * 0.5;   // right at the threshold
    const q = held => cutPeaks(clearOf({ mn, mx }, null, N, 40, held), N, -9, 1.5).some(p => p.a <= 300 && p.b >= 300);
    const x = q(), y = q(mem.held(0, 1, N)); mem.take(cutPeaks(clearOf({ mn, mx }, null, N, 40, mem.held(0, 1, N)), N, -9, 1.5), 0, 1);
    if (a !== null && a !== x) without++; if (b !== null && b !== y) withMem++; a = x; b = y;
  }
  assert.ok(without > 20, `the test does not reach the border: ${without}`); assert.ok(withMem <= 1, `${withMem} changes`);
});
test('a value stays on its peak when equal peaks come in', () => {
  const pk = (at, v) => ({ a: at, b: at, at, v, side: 1 }), peaks = [pk(100, 2), pk(200, 2), pk(300, 2.01), pk(310, 2), pk(400, 2), pk(500, 2), pk(560, 2), pk(620, 2), pk(700, 2.02)];
  const w = peaks.map(() => 30), was = peaks.map((_, i) => (i === 1 ? 0 : undefined));
  assert.equal(placeLabels(peaks, w, 800, 3, () => 0.2, was)[0].peak, 1);
  peaks[6].v = 9; assert.equal(placeLabels(peaks, w, 800, 3, () => 0.2, was)[0].peak, 6);
});
test('range strip: closer in than one row it is still there', () => {
  const none = new Int8Array(500).fill(-1); assert.deepEqual(rangeRuns(none, 500, undefined, 0, 1, 900), [{ a: 0, b: 500, r: 1 }]);
  const one = none.slice(); one[200] = 2; assert.deepEqual(rangeRuns(one, 500, undefined, 0, 1, 900), [{ a: 0, b: 200, r: 1 }, { a: 200, b: 500, r: 2 }]);
  assert.deepEqual(rangeRuns(none, 500, undefined, 0, -1, 900), []);
  const lost = new Uint8Array(500).fill(1); assert.deepEqual(rangeRuns(none, 500, lost, 0, 1, 900), []);
});

test('auto scale: most pulses are shown whole, the few taller ones are not, at every length and wherever the view starts', () => {
  const N = 1400, view = (s, ph) => { const mn = new Float64Array(N).fill(3.9e-6), mx = new Float64Array(N).fill(4.5e-6), c = N / s; for (const [per, len, v] of [[0.25, 0.0063, 2.2e-3], [1, 0.01, 0.118]]) for (let t = ph * per; t < s; t += per) for (let i = Math.floor(t * c); i < Math.min(N, Math.ceil((t + len) * c)); i++) mx[i] = Math.max(mx[i], v); return scaleSpan({ mn, mx })[1]; };
  for (let ph = 0.02; ph < 1; ph += 0.05) { for (const w of [2, 5, 20]) assert.equal(view(w, ph), 2.2e-3); }
});
