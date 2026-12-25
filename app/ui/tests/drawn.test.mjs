// Hard rules: the picked rate is what is drawn, at every zoom (owner 12-25); at 400 kSPS that is every raw sample (12-23).
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { drawn } from '../src/state/drawn.ts';
const SPS = 400_000, RATES = [400_000, 100_000, 10_000, 1000, 100, 10], WIDTHS = [300, 1200, 3800];

test('every rate under 400 kSPS stays itself at every zoom, window and width', () => {
  for (const rate of RATES.slice(1)) for (const avg of [0, 1, 2]) for (const n of WIDTHS) for (let s = 100_000; s > 0.0005; s /= 1.3) assert.deepEqual(drawn(s, n, rate, avg), { rate, avg, raw: false, keep: 0 }, `${rate} SPS, ${s} s`);
});
test('400 kSPS: every sample, or the lowest and highest of three blocks or more to a column', () => {
  for (const n of WIDTHS) for (const avg of [0, 1, 2]) for (let s = 1000; s > 0.0005; s /= 1.3) {
    const d = drawn(s, n, SPS, avg), col = s * SPS / n, own = SPS / d.rate;
    assert.ok(d.raw);
    if (own > 1) assert.ok(d.avg === 2 && own * 3 <= col, `${own} ${col}`); else assert.equal(d.avg, 0);
    // The core keeps the last `keep` seconds of what is finer than the history: no longer window may need more.
    if (d.keep) assert.ok(s <= d.keep); else assert.ok(d.rate <= 10_000);
  }
});
