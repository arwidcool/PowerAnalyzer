// A short pause of the measuring (a range change, a slot not measured) is no sample: the histogram does not count it as zero.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { encodeFrame } from '../src/link/pas1.ts';

test('short pauses are not counted as samples of zero', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const { fromRaw } = await import('../src/engine/hist.ts');
  const { newCapture } = await import('../src/state/capture.ts');
  const { capHist } = await import('../src/shell/Histogram.tsx?real');
  // Current and voltage in turn at 800 kSPS. Every 500th point has no current: two slots not measured.
  const N = 2000, parts = Array.from({ length: 40 }, (_, q) => encodeFrame({ seq: q, first: q * N },
    new Uint16Array(N).map((_, k) => (k % 2 ? 20_000 : 21_000)), new Uint8Array(N).map((_, k) => ((k % 2 ? 3 : 0) | (k % 500 < 2 ? 0x20 : 0)))));
  const h = await fromRaw(parts, 0, 1, null, false);
  assert.ok(h.total > 39_000, `${h.total}`);
  assert.equal(h.zeroOrBelow, 0, 'the current is never zero here');
  const cap = await newCapture('t', 1000); cap.start({}); for (const p of parts) cap.push(p); cap.end();
  const c = await capHist({ cap }, 0, 1);
  assert.equal(c.zeroOrBelow, 0); assert.equal(c.total, h.total);
});
