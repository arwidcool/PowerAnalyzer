// A crop of an hour is 8.7 GB: only a small part of it may be in memory at once, and every byte of it in the new recording.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { encode } from './unitframes.mjs';

test('a crop of 130 MB holds 70 MB at most while it is cut', { skip: !built && 'wasm pkg not built', timeout: 120_000 }, async () => {
  await state();
  const { tabs } = await import('../src/state/capture.ts'), { captureFromBlob, cropTab } = await import('../src/state/recedit.ts'), { addTab } = await import('../src/state/capture.ts');
  const { FrameCutter } = await import('../src/state/cropmath.ts'), N = 21_000, parts = ['PACAP1\n{"app":"PowerAnalyzer","version":"1","unit":"x","started":"2026-12-31T20:00:00.000Z"}\n'];
  for (let k = 0; k < N; k += 1000) { const f = []; for (let i = k; i < k + 1000; i++) f.push(encode(i, 2048, { whole: true })); parts.push(new Blob(f)); }
  const cap = await captureFromBlob('big', new Blob(parts)), id = addTab(cap), feed = FrameCutter.prototype.feed;
  let most = 0; FrameCutter.prototype.feed = function (c) { feed.call(this, c); most = Math.max(most, this.parts.reduce((n, p) => n + p.length, 0)); };
  try { await cropTab(id, [cap.t0, cap.t1]); } finally { FrameCutter.prototype.feed = feed; }
  const out = tabs.value.at(-1).cap;
  assert.equal(out.name, 'big-crop'); assert.ok(most < 70e6, `${Math.round(most / 1e6)} MB held`);
  assert.equal(out.counters[7], cap.counters[7]); assert.equal(out.totals[5], cap.totals[5]); assert.equal(out.totals[2], cap.totals[2]);
});
