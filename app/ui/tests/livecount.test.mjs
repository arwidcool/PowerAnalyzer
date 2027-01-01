// The live counts beside "Samples", at 400,000 a second as the statistics and a recording of the same stream count them, also over a link that broke.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { frame } from './follow-frames.mjs';
import { ROW } from '../src/engine/row.ts';

const sleep = ms => new Promise(r => setTimeout(r, ms));
/** 10 ms lost on the way, then 1.25 ms skipped by the unit and 2.5 ms not measured. Then the link is gone for a moment and comes back. */
async function live(sps, back) {
  await state();
  const { LiveCore } = await import('../src/engine/live/core.ts'), { Capture } = await import('../src/state/capture.ts'), { loadEngine } = await import('../src/engine/wasm.ts');
  const volt = sps === 1e6 ? k => k % 10 === 3 || k % 10 === 7 : k => k % 2 === 1, K = sps / 800, gone = 8;
  const cap = new Capture('r', new (await loadEngine()).Processor(400_000, 1, 10, 0), 400_000); cap.start({});
  const sum = [0, 0, 0]; let cnt, lines = 0;
  const core = new LiveCore(m => {
    if (m.k === 'raw') cap.push(m.b);
    if (m.k === 'rows') { cnt = m.cnt; lines += m.loss?.n ?? 0; for (let i = 0; i < m.n; i++) for (const j of [0, 1, 2]) sum[j] += m.rows[i * ROW + 13 + j]; }
  });
  const open = async id => { core.handle({ k: 'open', id, kind: 'bytes', host: 'u', search: '', wasm: '' }); await sleep(60); core.handle({ k: 'rec', on: true }); };
  const feed = (id, a, b, run) => { for (let s = a; s < b; s++) if (run > 1 || s < 100 || s >= 100 + gone) {
    const f = frame({ seq: s, first: s * K, n: K, sps, lostGap: run === 1 && s === 100 + gone ? gone * K : 0, lostTotal: 0, ch: k => (volt(k) ? 3 : 0), code: k => (volt(k) ? 20000 : 21000), state: () => (run === 1 && s === 150 ? 1 : run === 1 && (s === 160 || s === 161) ? 2 : 0) });
    new DataView(f.buffer).setUint32(16, run, true); new DataView(f.buffer).setUint32(44, (s + 1) * 1250, true);
    core.handle({ k: 'bytes', id, b: f });
  } };
  await open(1); feed(1, 0, 300, 1); await sleep(150);
  if (back) { core.handle({ k: 'close' }); await sleep(back); await open(2); feed(2, 0, 200, 2); await sleep(150); }
  core.handle({ k: 'close' }); cap.end();
  return { cnt, sum, lines, missing: cap.missing, length: cap.t1 - cap.t0 };
}
const need = { skip: !built && 'wasm pkg not built', timeout: 60_000 };
for (const sps of [800_000, 1_000_000]) test(`${sps} readings a second: lost, skipped, not measured`, need, async () => {
  const { cnt, sum, lines, missing } = await live(sps);
  assert.ok(Math.abs(cnt[4] - 4000) <= 2, `lost ${cnt[4]}`); assert.equal(lines, cnt[4], 'the lines of the log');
  assert.ok(Math.abs(cnt[8] - 500) <= 5, `skipped ${cnt[8]}`); assert.ok(Math.abs(cnt[9] - 1000) <= 5, `not measured ${cnt[9]}`);
  assert.deepEqual([cnt[8], cnt[9]], sum.slice(1), 'as the statistics');
  for (const [k, c] of [['lost', 4], ['skipped', 8], ['unmeasured', 9]]) assert.ok(Math.abs(missing[k] - cnt[c]) <= 4, `recording, ${k}: ${missing[k]}`);
});
test('the link comes back during a recording: the gap has its real length, and is no loss on the way', need, async () => {
  const { cnt, missing, length } = await live(1_000_000, 700);
  assert.ok(Math.abs(cnt[4] - 4000) <= 2, `lost ${cnt[4]}`); assert.ok(cnt[10] > 0.6 && cnt[10] < 1.6, `away ${cnt[10]} s`);
  assert.ok(Math.abs(length - (0.625 + cnt[10])) < 0.01, `${length} s long, ${cnt[10]} s away`);
  assert.ok(Math.abs(missing.lost / 4e5 - cnt[10] - 0.01) < 0.01, `recording: ${missing.lost / 4e5} s lost`);
});
