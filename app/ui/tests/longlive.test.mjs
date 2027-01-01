// The live view over more than the 36.4 h its history holds: what Statistics calls it, its length, and the longest window right after a start.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { draw } from './dom.mjs';
import { ROW } from '../src/engine/row.ts';

const need = { skip: !built && 'wasm pkg not built', timeout: 110_000 };
const SPS = 400_000, tot = new Float64Array(16), cnt = new Float64Array(11);
async function rows(from, to, every, amps) {
  const { sinks } = await import('../src/engine/live/client.ts'), b = new Float64Array(ROW * 1000);
  let n = 0;
  const out = () => { if (n) sinks.rows({ k: 'rows', id: -1, n, rows: b.slice(), v: 0, vn: 0, vcut: false, vfill: false, vt: null, vy: null, prev: null, loss: null, pauses: null, tot, cnt, unc: false, bytes: 0, rawFrom: 0, rawKept: null, edges: null, timed: null }); n = 0; };
  for (let t = from; t < to; t += every) {
    const o = n * ROW, a = amps(t);
    b.fill(0, o, o + ROW); b[o] = t * SPS; b[o + 1] = b[o + 2] = b[o + 3] = a; b[o + 4] = b[o + 5] = b[o + 6] = 5; b[o + 9] = b[o + 10] = b[o + 11] = 5 * a; b[o + 12] = 40;
    if (++n === 1000) out();
  }
  out();
}

test('a window of 36 h shows the first minute', need, async () => {
  await state();
  const S = await import('../src/state/stream.ts'), { followEnd } = await import('../src/state/plotmath.ts');
  await rows(0, 60, 0.01, () => 0.002);
  const step = S.WIN_MAX / 900, t1 = followEnd(S.nowS(), step), w = S.plotCols(t1 - S.WIN_MAX, t1, 900);
  assert.ok(w.amps.mx.some(x => x === x), 'nothing drawn');
  assert.equal(followEnd(0, step), 0); assert.equal(followEnd(2.5 * step, step), 2 * step);
});

test('after the history is full, Statistics says how much it covers', need, async () => {
  await state();
  const S = await import('../src/state/stream.ts'), L = await import('../src/state/sel.ts'), { StatsTab } = await import('../src/shell/Readouts.tsx?real');
  const { statScope } = await import('../src/state/units.ts');
  S.link.value = { id: 1, kind: 'device', where: 'x', onStream: () => () => {}, close() {}, async scpi() { return ''; } };
  statScope.value = 'whole';
  const said = async () => (await draw(StatsTab, { stats: null, winLabel: '10 s' })).textContent;
  await rows(60, 3600, 1, () => 0.002);
  assert.match(await said(), /Whole/); assert.deepEqual(L.wholeOf(0), [0, S.nowS()]);
  S.resetStats('q'); assert.match(await said(), /since/);
  // the first hour carried 2 mA, the rest 1 mA
  await rows(3600, 40 * 3600, 1, () => 0.001);
  const text = await said(), [a, b] = L.wholeOf(0);
  assert.ok(Math.abs(b - a - 131_072) <= 2, `${b - a} s`);
  assert.match(text, /Last 36\.4 h/); assert.doesNotMatch(text, /Whole|since/, 'no reset reaches further back than the history');
  assert.equal(L.statsFor(0, a, b).a[2], Math.fround(0.001));
});
