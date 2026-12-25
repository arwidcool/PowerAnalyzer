import { test } from 'node:test';
import assert from 'node:assert/strict';
import { evaluate, summary, checkName } from '../src/state/checkmath.ts';

const m = { data: true, lost: 0, peak: 0.118, mean: 313.5e-6, sleep: 4.2e-6, vmin: 3.296, charge: 6.27e-3, pulses: [{ name: 'Radio', q: 269.3e-6 }] };
const c = (kind, limit, pulse) => ({ id: 1, kind, limit, pulse });
const res = (k, lim, over = {}, pulse) => evaluate(c(k, lim, pulse), { ...m, ...over }).result;

test('screen 61 by hand', () => {
  const r = [res('peak', 0.110), res('mean', 350e-6), res('sleep', 5e-6), res('pulse', 300e-6, {}, 'Radio')];
  assert.deepEqual(r, ['fail', 'pass', 'pass', 'pass']);
  assert.equal(summary(r).text, '1 of 4 failed');
  assert.equal(checkName(c('pulse', 1, 'Radio')), 'Charge per radio pulse');
});
test('lowest voltage is a minimum', () => {
  assert.equal(res('vmin', 3.2), 'pass');
  assert.equal(res('vmin', 3.3), 'fail');
});
test('lost samples never pass', () => {
  const lost = { lost: 10 };
  for (const [k, lim] of [['peak', 1], ['mean', 1], ['sleep', 1], ['charge', 1], ['vmin', 0]]) assert.equal(res(k, lim, lost), 'unknown');
  assert.equal(res('peak', 0.110, lost), 'fail');
  assert.equal(res('charge', 1e-3, lost), 'fail');
  assert.equal(res('vmin', 3.3, lost), 'fail');
  assert.equal(res('mean', 1e-6, lost), 'unknown');
  assert.equal(res('pulse', 300e-6, lost, 'Radio'), 'unknown');
  assert.equal(res('pulse', 200e-6, lost, 'Radio'), 'fail');
});
test('nothing to judge is unknown', () => {
  assert.equal(res('peak', 1, { data: false }), 'unknown');
  assert.equal(res('pulse', 1, {}, 'Other'), 'unknown');
  assert.equal(res('sleep', 1, { sleep: NaN }), 'unknown');
  assert.equal(summary(['pass', 'unknown']).text, '1 of 2 unknown');
  assert.equal(summary(['pass', 'pass']).text, 'All 2 passed');
});
