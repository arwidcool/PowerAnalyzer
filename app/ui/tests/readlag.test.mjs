// While raw samples are read again for the plot the stream goes on: it fell ever further behind, and a recording with it.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built } from './app.mjs';

test('live data keeps up with a read that goes on and on', { skip: !built && 'wasm pkg not built' }, async () => {
  const { LiveCore } = await import('../src/engine/live/core.ts');
  const sleep = ms => new Promise(r => setTimeout(r, ms));
  let end = 0, reads = 0, on = false;
  const ask = () => core.handle({ k: 'bins', n: ++reads, t0: 0, t1: 3, per: 1, rate: 400_000, avg: 0 });
  const core = new LiveCore(m => { if (m.k === 'rows' && m.n) end = m.rows[(m.n - 1) * 18] / 400_000; if (m.k === 'bins' && on) ask(); });
  core.handle({ k: 'open', id: 1, kind: 'demo', host: '', search: '?demo', wasm: '' });
  await sleep(3500);
  const lag = () => performance.now() / 1000 - end, before = lag();
  on = true; ask();
  let worst = 0; for (let i = 0; i < 40; i++) { await sleep(100); worst = Math.max(worst, lag() - before); }
  on = false; core.handle({ k: 'close' });
  assert.ok(reads > 2, 'it read'); assert.ok(worst < 0.6, `${worst.toFixed(2)} s behind`);
});
