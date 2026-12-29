// The auto scale reads the points beside the plot: neither may change what the other gets, nor make it start over.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { ViewPts } from '../src/state/viewpts.ts';

const SPS = 400_000, cols = n => ({ mn: new Float64Array(n), mx: new Float64Array(n) });
const val = k => Math.sin(k / 37) + (k % 5003 === 0 ? 9 : 0);
const fill = (p, a, b) => { for (let k = a; k < b; k++) { const v = val(k); p.add(k * 4, v, v, v, v, v, v); } };
test('two readers of the 100 kSPS points, by turns, each as if alone', () => {
  const both = new ViewPts(), one = new ViewPts(), two = new ViewPts();
  let k = 0;
  for (let f = 0; f < 40; f++) {
    for (const p of [both, one, two]) fill(p, k, k + 5000);
    k += 5000;
    const step = 2 / 700, t1 = Math.floor(k * 4 / SPS / step) * step, s2 = 5 / 64, e2 = Math.floor(k * 4 / SPS / s2) * s2;
    const a = cols(700), b = cols(700), c = cols(64), d = cols(64);
    both.draw(t1 - 2, t1, 700, a, cols(700), cols(700), false, 4); both.draw(e2 - 5, e2, 64, c, cols(64), cols(64), false, 4, undefined, true);
    one.draw(t1 - 2, t1, 700, b, cols(700), cols(700), false, 4); two.draw(e2 - 5, e2, 64, d, cols(64), cols(64), false, 4);
    assert.deepEqual(a, b); assert.deepEqual(c, d);
  }
});
