// A unit that was away: the time is in a frame without samples when it is too long for one header (Splice). A crop keeps it.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { encodeFrame } from '../src/link/pas1.ts';
import { cropBytes } from '../src/state/cropmath.ts';

const N = 2000, data = (seq, lostGap = 0) => encodeFrame({ seq, run: 1, first: 0, lostGap }, new Uint16Array(N).map((_, k) => (k % 2 ? 20_000 : 21_000)), new Uint8Array(N).map((_, k) => (k % 2 ? 3 : 0)));
const idle = (seq, lostGap = 0, us = 0) => { const b = encodeFrame({ seq, run: 1, first: 0, lostGap }, new Uint16Array(0), new Uint8Array(0)); new DataView(b.buffer, b.byteOffset).setUint32(44, us, true); return b; };
const join = l => { const b = new Uint8Array(l.reduce((n, x) => n + x.length, 0)); let o = 0; for (const x of l) { b.set(x, o); o += x.length; } return b; };

test('a crop over them is as long as the recording, by the engine', { skip: !built && 'wasm pkg not built' }, async () => {
  await state();
  const { loadEngine } = await import('../src/engine/wasm.ts');
  const eng = await loadEngine();
  const length = b => { const p = new eng.Processor(400_000, 0, 10, 0); p.feed(b); p.finish(); const c = new Float64Array(10); p.counters(c); return { s: p.arrived(), lost: c[4] }; };
  for (const [name, l, lost] of [['idle between', [data(0), data(1), idle(2), data(3)], 0], ['away for long', [data(0), data(1), idle(2, 4_000_000), data(3, 600), data(4)], 4_000_600]]) {
    const all = join(l), whole = length(all), r = cropBytes(all, 0, 1e9), cut = length(r.bytes);
    assert.equal(whole.lost, lost, name);
    assert.ok(Math.abs(cut.s - whole.s) < 1e-5, `${name}: ${cut.s} s of ${whole.s} s`);
    assert.equal(cut.lost, lost, name);
  }
});
