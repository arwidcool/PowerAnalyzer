// The length of an unfinished recording that begins or ends with frames without samples (the unit's sampling was off).
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { fileEnd } from '../src/state/crashlist.ts';
import { encodeFrame } from '../src/link/pas1.ts';

const N = 2000, data = (seq, first) => encodeFrame({ seq, first, run: 1 }, new Uint16Array(N), new Uint8Array(N)), idle = seq => encodeFrame({ seq, first: 0, run: 1 }, new Uint16Array(0), new Uint8Array(0));
const length = l => { const b = new Uint8Array(l.reduce((n, x) => n + x.length, 0)); let o = 0; for (const x of l) { b.set(x, o); o += x.length; } const r = fileEnd(b.subarray(0, 8192), 0, b, b.length); assert.equal(r.end, b.length); return r.seconds; };
test('frames without samples do not change the length', () => {
  const four = [0, 1, 2, 3].map(k => data(k + 1, 1e6 + k * N));
  assert.equal(length(four), 0.01);
  assert.equal(length([idle(0), ...four]), 0.01);
  assert.equal(length([...four, idle(5)]), 0.01);
  assert.equal(length([idle(0), idle(1)]), 0);
});
