// The raw samples on the disk (engine/live/rawkeep.ts): a read across memory and disk gives the bytes as they came, none
// twice, none missing. Full, refused or missing disk: said as gone, never a wrong read.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { RawKeep } from '../src/engine/live/rawkeep.ts';
import { join, pick } from '../src/engine/live/cold.ts';

const L = { hot: 1000, disk: 1e9, mem: 5000, hold: 1e9, block: 200 }, no = () => false, tick = () => new Promise(r => setTimeout(r, 0));
const mem = () => { const m = new Map(); return { m, async put(n, b) { m.set(n, structuredClone(b)); }, async get(n) { return m.get(n) ?? null; }, async drop(a, b) { for (const k of [...m.keys()]) if (k >= a && k <= b) m.delete(k); } }; };
/** Chunk k covers k to k+1 s and holds 10 to 29 bytes of its own number. */
const size = k => 10 + (k * 7) % 20, chunk = k => new Uint8Array(size(k)).fill(k % 251);
async function fill(r, n, from = 0, keep = no) { for (let k = from; k < n; k++) { r.push(chunk(k), k, k + 1); r.trim(k + 1, keep); if (k % 3 === 0) await tick(); } await tick(); }
const flat = p => p.flatMap(x => [...x]), want = (a, b) => { const o = []; for (let k = a; k <= b; k++) o.push(...chunk(k)); return o; };

test('a read across disk and memory is what came', async () => {
  const s = mem(), r = new RawKeep(L, s); await fill(r, 2000);
  assert.ok(r.cold.length > 100 && r.hot.reduce((n, c) => n + c.b.length, 0) < 1500, 'memory stays small');
  assert.equal(r.from(no).t0, 0);
  for (const [a, b] of [[0.5, 0.6], [3.5, 300.5], [1500.5, 1999.5], [1900.5, 1999.5], [0.5, 1999.5], [777.5, 777.6]]) assert.deepEqual(flat(await r.bytes(a, b)), want(Math.floor(a), Math.floor(b)), `${a} to ${b}`);
  const lazy = r.parts(3.5, 300.5), got = []; for (const p of lazy.parts) got.push(...(typeof p === 'function' ? await p() : p));
  assert.deepEqual(got, want(3, 300)); assert.ok(lazy.t0 <= 3);
});
test('a full disk loses the oldest and says so', async () => {
  const s = mem(), r = new RawKeep({ ...L, disk: 4000 }, s); await fill(r, 2000);
  const from = r.from(no).t0; assert.ok(from > 1600, `${from}`);
  assert.deepEqual(flat(await r.bytes(from + 0.5, 1999.5)), want(from, 1999));
  assert.equal(s.m.size, r.cold.length, 'nothing left behind on the disk');
});
test('a disk that refuses while it holds much: goes on with what fits', async () => {
  const s = mem(), put = s.put; s.put = async (n, b) => { if (s.m.size >= 30) throw new Error('QuotaExceededError'); return put(n, b); };
  const w = console.warn; console.warn = () => {}; const r = new RawKeep(L, s); await fill(r, 4000); console.warn = w;
  assert.ok(r.store && r.cold.length > 10); const from = r.from(no).t0;
  assert.deepEqual(flat(await r.bytes(from + 0.5, 3999.5)), want(from, 3999), 'no hole');
});
test('a disk with no room: memory only, as without one', async () => {
  const s = { async put() { throw new Error('no'); }, async get() { return null; }, async drop() {} };
  const w = console.warn; console.warn = () => {}; const r = new RawKeep(L, s); await fill(r, 1000); console.warn = w;
  assert.equal(r.store, null); const from = r.from(no).t0;
  assert.ok(from > 0 && from < 900); assert.deepEqual(flat(await r.bytes(from + 0.5, 999.5)), want(from, 999));
});
test('no disk: what a still view shows stays, with the hole told', async () => {
  const r = new RawKeep(L), keep = c => c.t1 >= 10 && c.t0 <= 20; await fill(r, 1000, 0, keep);
  const f = r.from(keep); assert.ok(f.t0 > 500 && f.kept[0] <= 10 && f.kept[1] >= 20, JSON.stringify(f));
  assert.deepEqual(flat(await r.bytes(12.5, 18.5)), want(12, 18));
});
test('a block that is gone makes the read empty, not shorter', async () => {
  const s = mem(), r = new RawKeep(L, s); await fill(r, 500); s.m.delete(r.cold[3].n);
  assert.deepEqual(await r.bytes(r.cold[2].t0 + 0.5, r.cold[4].t1 - 0.5), []);
});
test('another unit: the old bytes go, also one on its way to the disk', async () => {
  const s = mem(), r = new RawKeep(L, s); await fill(r, 500); for (let k = 500; k < 520; k++) { r.push(chunk(k), k, k + 1); r.trim(k, no); }
  r.clear(); await tick(); await tick(); assert.equal(s.m.size, 0); assert.deepEqual(await r.bytes(0, 1000), []);
});
test('pick keeps the chunks that touch', () => { const k = join([{ b: chunk(1), t0: 1, t1: 2 }, { b: chunk(2), t0: 2, t1: 3 }]); assert.deepEqual([...pick(k, (a, b) => b >= 2.5)], [...chunk(2)]); assert.equal(pick(k, () => false).length, 0); });
/** A disk as slow as `ms`. */
const slow = ms => { const s = mem(), put = s.put; s.put = async (n, b) => { await new Promise(r => setTimeout(r, ms)); return put(n, b); }; return s; };
test('a disk slower than the stream: no block is left on it that nobody knows', async () => {
  const s = slow(20), r = new RawKeep(L, s);
  for (let k = 0; k < 4000; k++) { r.push(chunk(k), k, k + 1); r.trim(k + 1, no); if (k % 100 === 0) await new Promise(x => setTimeout(x, 1)); }
  await new Promise(x => setTimeout(x, 80));
  assert.deepEqual([...s.m.keys()].sort((a, b) => a - b), r.cold.map(c => c.n));
});
test('a disk slower than the stream: the hole between disk and memory is told', async () => {
  const s = slow(20), r = new RawKeep(L, s); await fill(r, 200); await new Promise(x => setTimeout(x, 60));
  for (let k = 200; k < 1200; k++) { r.push(chunk(k), k, k + 1); r.trim(k + 1, no); } // far more than the memory holds, at once
  await new Promise(x => setTimeout(x, 60));
  const f = r.from(no).t0, got = flat(await r.bytes(f + 0.5, 1199.5));
  assert.deepEqual(got, want(Math.floor(f), 1199), `from ${f}: a hole that nobody told`);
});
