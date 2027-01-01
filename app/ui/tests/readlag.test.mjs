// While raw samples are read again for the plot the stream goes on: it fell ever further behind, and a recording with it.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built } from './app.mjs';

test('live data that waits is taken in while a read goes on and on', { skip: !built && 'wasm pkg not built' }, async () => {
  const { LiveCore } = await import('../src/engine/live/core.ts'), { demoLink } = await import('../src/link/demo.ts');
  const sleep = ms => new Promise(r => setTimeout(r, ms));
  const got = []; let n = 0; const demo = demoLink('?demo'); demo.onStream(b => { got.push(b.slice()); n += b.length; });
  while (n < 6e6) await sleep(50);
  demo.close();
  let bytes = 0, reading = false, asks = 0;
  const ask = () => core.handle({ k: 'bins', n: ++asks, t0: 0, t1: 1.5, per: 1, rate: 400_000, avg: 0 });
  const core = new LiveCore(m => { if (m.k === 'rows') bytes += m.bytes; if (m.k === 'bins' && reading) ask(); });
  core.handle({ k: 'open', id: 1, kind: 'bytes', host: '', search: '', wasm: '' });
  await sleep(300);
  /** How long this part of the stream takes, all of it waiting at once. */
  const time = async (from, to) => { const t = performance.now(), want = bytes + got.slice(from, to).reduce((a, b) => a + b.length, 0); for (const b of got.slice(from, to)) core.handle({ k: 'bytes', id: 1, b: b.slice() }); while (bytes < want) await sleep(2); return performance.now() - t; };
  const half = got.length >> 1, alone = await time(0, half);
  reading = true; ask(); await sleep(20);
  const beside = await time(half, got.length); reading = false; core.handle({ k: 'close' });
  // It shares the thread with the read, two to three times as long. It had a tenth of it.
  assert.ok(beside < 6 * alone, `${beside.toFixed(0)} ms instead of ${alone.toFixed(0)}`);
});
