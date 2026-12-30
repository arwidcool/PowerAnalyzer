// The pulse overlay draws every raw sample.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { cutPulse, tracePoints, readSpans } from '../src/state/overlaytrace.ts';

const y = (amps) => { const a = new Float64Array(amps.length * 6); amps.forEach((v, i) => { a[i * 6 + 1] = v; }); return a; };
test('a pulse is cut sample by sample, from where it passes the level', () => {
  const amps = Array.from({ length: 400 }, (_, i) => (i >= 93 && i < 141 ? 0.1 + i * 1e-4 : -0.001));
  const v = cutPulse(y(amps), 1000, { t0: (1000 + 80) / 400_000, len: 48 / 400_000 }, 1e-4, 0.05);
  assert.equal(v.length, 48);
  for (let i = 0; i < 48; i++) assert.equal(v[i], amps[93 + i]); // each sample as read, none in steps
  assert.equal(cutPulse(y(amps), 1000, { t0: 0, len: 1e-4 }, 1e-4, 0.05), null);
});
test('every sample is a point while there is room', () => {
  const v = [1, 5, 2, 4, 3];
  assert.deepEqual(tracePoints(v, 5, 800), v.map((x, i) => [i, x]));
});
test('crowded: no single sample spike or dip is lost', () => {
  const v = new Float64Array(20000).fill(0.01); v[7777] = 3; v[7778] = -0.2;
  const p = tracePoints(v, v.length, 700);
  assert.ok(p.length <= 1402);
  assert.ok(p.some(([i, x]) => i === 7777 && x === 3)); assert.ok(p.some(([i, x]) => i === 7778 && x === -0.2));
  for (let k = 1; k < p.length; k++) assert.ok(p[k][0] > p[k - 1][0]);
});
test('near pulses are read together, never much at once', () => {
  const l = [{ t0: 1, t1: 1.001 }, { t0: 1.002, t1: 1.003 }, { t0: 3, t1: 3.001 }];
  const s = readSpans(l, 3e-4);
  assert.equal(s.length, 2); assert.equal(s[0].list.length, 2); assert.ok(s[0].t0 < 1 && s[0].t1 > 1.003);
});
