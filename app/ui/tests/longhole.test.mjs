// A night without the unit: what is lost, and how long was measured, stay right over hours without samples.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { encode } from './unitframes.mjs';
import { ROW } from '../src/engine/row.ts';

test('a hole of 1 s, 2, 4 and 30 hours: the live history, a recording and a file of means', { skip: !built && 'wasm pkg not built', timeout: 60_000 }, async () => {
  await state();
  const S = await import('../src/state/stream.ts'), C = await import('../src/state/capture.ts'), { sinks } = await import('../src/engine/live/client.ts');
  const { Splice } = await import('../src/engine/live/splice.ts'), { loadEngine } = await import('../src/engine/wasm.ts'), { encodeRows, rowsHead } = await import('../src/state/rowfile.ts');
  const P = (await loadEngine()).Processor, cnt = new Float64Array(11), tot = new Float64Array(16);
  const live = new P(10_000, 1, 10, 0), means = new P(1000, 1, 10, 0), cap = new C.Capture('a', new P(4e5 / 12, 1, 10, 0), 4e5 / 12), join = new Splice();
  cap.start({}); cap.folds = true;
  const file = [], b = new Float64Array(ROW * 4096);
  let now = 0, run = 1, want = 0, k = 0;
  const feed = n => { for (let i = 0; i < n; i++) {
    now += 2048 / 8e5; const f = join.feed(encode(k++, 2048, { run, us: now * 1e6 }), now);
    live.feed(f); means.feed(f); cap.push(f); let m;
    while ((m = means.takeLive(b))) file.push(encodeRows(b, m));
    while ((m = live.takeLive(b))) sinks.rows({ k: 'rows', id: -1, n: m, rows: b.slice(), v: 0, vn: 0, vcut: false, vfill: false, vt: null, vy: null, prev: null, loss: null, pauses: null, tot, cnt, unc: false, bytes: 0, rawFrom: 0, rawKept: null, edges: null, own: null, relays: null, timed: null });
  } };
  feed(400);
  for (const h of [1 / 3600, 2, 4, 30]) { now += h * 3600; want += h * 3600; run++; k = 0; join.link(); feed(400); }
  cap.end(); means.finish(); for (let m; (m = means.takeLive(b));) file.push(encodeRows(b, m));
  const back = await C.captureFromRows('m', { rows: rowsHead(1000) }, [new Blob(file)]), took = 2000 * 1024 / 4e5;
  // 5 parts of 1.02 s, in each some samples left out on purpose
  for (const [what, s, tol] of [['live', S.windowCols(0, S.nowS(), 1000).stats, 0.05], ['recording', cap.cols(cap.t0, cap.t1, 1000).stats, 0.05], ['means', back.cols(back.t0, back.t1, 1000).stats, 0.05]]) {
    assert.ok(Math.abs(s.lost / 4e5 - want) < tol, `${what}: ${s.lost / 4e5} s lost, ${want} gone`);
    assert.ok(s.dur > took * 0.9 && s.dur < took * 1.01, `${what}: ${s.dur} s measured, ${took} fed`);
    assert.ok(Math.abs(s.gaps - s.lost - s.skipped - s.unmeasured) < 20_000, `${what}: ${s.gaps} in gaps, ${s.lost} lost`);
  }
});
