// The unit starts again in the middle of a stream: a new run, a reconnect, a restart. What was there stays, the new part
// follows after a gap of the real length, and every reader gives the same times.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { Splice } from '../src/engine/live/splice.ts';
import { HOLE, LOST } from '../src/state/gapkind.ts';
import { readBins, readSpan } from '../src/engine/live/detail.ts';

const pkg = fileURLToPath(new URL('../src/engine/wasm/pkg/', import.meta.url)), have = existsSync(pkg + 'pa_wasm.js');
const N = 2048, SPS = 400_000, FR = N / 2 / SPS, ROW = 18;
/** Frame `k` of a run, sent when its samples are in: `us` is the unit's clock at the start of the run. */
function frame(run, k, us, code = 21000, n = N) {
  const total = 64 + 3 * n, b = new Uint8Array(total), v = new DataView(b.buffer);
  v.setUint32(0, 0x31534150, true); v.setUint16(4, 1, true); v.setUint16(6, 64, true); v.setUint32(8, total, true);
  v.setUint32(12, k, true); v.setUint32(16, run, true); v.setUint32(20, k * n, true); v.setUint16(24, n, true); v.setUint32(40, 800000, true);
  v.setUint32(44, (us + (k + 1) * 2560) >>> 0, true); v.setUint32(52, 64, true); v.setUint32(56, 64 + 2 * n, true);
  for (let j = 0; j < n; j++) { v.setUint16(64 + 2 * j, j & 1 ? 20000 : code, true); b[64 + 2 * n + j] = j & 1 ? 3 : 0; }
  return b;
}
const run = (id, us, n, code) => Array.from({ length: n }, (_, k) => frame(id, k, us, code));
const head = b => { const v = new DataView(b.buffer, b.byteOffset); return { seq: v.getUint32(12, true), run: v.getUint32(16, true), lost: v.getUint32(28, true) }; };
const eng = async () => { const m = await import(new URL('../src/engine/wasm/pkg/pa_wasm.js', import.meta.url).href); m.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') }); return m; };

test('a stream without a break stays as it is, in pieces of any size', () => {
  const all = run(7, 5e6, 40), one = new Uint8Array(all.length * all[0].length); all.forEach((f, i) => one.set(f, i * f.length));
  for (const cut of [one.length, 6208, 1000, 63, 7001]) {
    const s = new Splice(), out = new Uint8Array(one.length); let n = 0;
    for (let p = 0; p < one.length; p += cut) { const g = s.feed(one.slice(p, p + cut), 0); out.set(g, n); n += g.length; }
    assert.equal(n, one.length); assert.ok(Buffer.from(out).equals(Buffer.from(one))); assert.equal(s.joins, 0);
  }
});

/** Two parts through one Splice and one Processor. `gap`: seconds between them. */
async function joined(first, second, link, gap) {
  const m = await eng(), s = new Splice(), p = new m.Processor(10000, 1, SPS, 0), rows = [], buf = new Float64Array(ROW * 4096), bytes = [];
  let now = 100;
  const feed = f => { const b = s.feed(f.slice(), now += FR); bytes.push(b); p.feed(b); for (let k; (k = p.takeLive(buf)) > 0;) for (let j = 0; j < k; j++) rows.push(Array.from(buf.subarray(j * ROW, j * ROW + ROW))); };
  first.forEach(feed); now += gap; if (link) s.link(); second.forEach(feed);
  assert.equal(s.joins, 1);
  for (let i = 1; i < rows.length; i++) assert.ok(rows[i][0] > rows[i - 1][0], `time goes back at row ${i}`);
  const good = rows.filter(r => r[12] > 0), k = good.findIndex((r, i) => i && r[0] - good[i - 1][0] > 100);
  return { m, p, rows, good, bytes, before: k, hole: (good[k][0] - good[k - 1][0]) / SPS };
}
const cases = [
  ['a new run on the same link', run(1, 5e6, 200, 21000), run(2, 5e6 + 200 * 2560 + 1.5e6, 200, 23000), false, 0.0, 1.5],
  ['a reconnect, the unit went on', run(1, 5e6, 200, 21000), run(1, 5e6 + 200 * 2560 + 0.7e6, 200, 23000), true, 0.8, 0.7],
  ['a restart of the unit: the PC clock counts', run(9, 900e6, 200, 21000), run(1, 3e6, 200, 23000), true, 6.25, 6.25],
  ['the clock of the unit wraps', run(1, 2 ** 32 - 400000, 200, 21000), run(2, 2 ** 32 - 400000 + 200 * 2560 + 1e6, 200, 23000), false, 0, 1],
  ['away for three hours', run(1, 5e6, 200, 21000), run(1, 1e6, 200, 23000), true, 10800, 10800],
];
for (const [name, a, b, link, gap, want] of cases) test(name, { skip: !have && 'wasm pkg not built' }, async () => {
  const r = await joined(a, b, link, gap);
  assert.ok(Math.abs(r.hole - want) < 0.004, `${r.hole} s, ${want} wanted`);
  assert.ok(r.before * 1e-4 > 200 * FR - 0.001, 'all of the first part is there');
  assert.ok(r.rows.length < 40000, `${r.rows.length} rows`);
  const lost = r.rows.reduce((s, q) => s + q[13], 0); assert.ok(Math.abs(lost / SPS - want) < 0.004, `${lost / SPS} s lost`);
  const h = r.bytes.map(head); assert.ok(h.every((q, i) => q.run === h[0].run && (!i || q.seq > h[i - 1].seq)));
  // the raw bytes read again from the second part on, and over the gap: the same times
  const seqTime = s => r.p.seqTime(s), at = r.good[r.before][0] / SPS, end = r.p.arrived();
  const far = await readSpan(r.m, r.bytes.slice(190), at + 0.05, at + 0.1, seqTime, () => true);
  assert.ok(Math.abs(far.n - 20001) <= 1, `${far.n}`); assert.equal(far.lost, 0);
  const t0 = at - want - 0.05, per = Math.ceil((end - t0) * SPS / 500), z = await readBins(r.m, r.bytes.slice(150), { t0, t1: end, per, rate: 10000, avg: 0 }, t0, seqTime, () => true);
  const empty = [...z.g].filter((g, i) => !g && z.y[i * 6] !== z.y[i * 6]).length; assert.equal(empty, 0, 'every part has a value or says why not');
  if (want * SPS > HOLE) assert.ok([...z.g].filter(g => g === LOST).length > 100);
});
test('idle time counts, and a start during it', () => {
  const s = new Splice(); let last;
  for (const f of run(1, 0, 4)) s.feed(f.slice(), 0);
  for (let k = 0; k < 10; k++) { const f = frame(1, 4 + k, 10240 + k * 1e5, 0, 0); s.feed(f, 0); }
  for (const f of run(2, 2e6, 1)) last = s.feed(f.slice(), 0);
  const h = head(last); assert.equal(h.run, 1); assert.ok(Math.abs(h.lost / 8e5 - (2 - 0.01024)) < 0.0001, `${h.lost / 8e5}`); assert.equal(h.seq % 64, 0);
  assert.equal(s.away, h.lost); assert.ok(Math.abs(s.awayS - 2) < 0.0001, `${s.awayS}`); // the time away is told apart from what was dropped
});
