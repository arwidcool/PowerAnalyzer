// Lost, skipped and not measured stay apart from the raw frames to the plot's columns.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { captureKind, isQuiet, kindOf, LOST, mark, NO_CURRENT, NOT_MEASURED, rowKind, settle, SKIPPED, withKind, worse } from '../src/state/gapkind.ts';
import { Pyramid, checkViews } from '../src/state/pyramid.ts';
import { countKinds, downRows, emptyRows } from '../src/state/cropmath.ts';

const pkg = fileURLToPath(new URL('../src/engine/wasm/pkg/', import.meta.url)), have = existsSync(pkg + 'pa_wasm.js');
const SPS = 400000;

/** A PAS1 frame, see engine.test.mjs. `lost`: raw samples missing before it. */
function frame(seq, first, codes, flags, lost = 0) {
  const n = codes.length, total = 64 + 3 * n, b = new Uint8Array(total), v = new DataView(b.buffer);
  v.setUint32(0, 0x31534150, true); v.setUint16(4, 1, true); v.setUint16(6, 64, true); v.setUint32(8, total, true);
  v.setUint32(12, seq, true); v.setUint32(20, first, true); v.setUint16(24, n, true); v.setUint32(28, lost, true); v.setUint32(40, 800000, true);
  v.setUint32(52, 64, true); v.setUint32(56, 64 + 2 * n, true);
  codes.forEach((c, k) => v.setUint16(64 + 2 * k, c, true)); b.set(flags, 64 + 2 * n);
  return b;
}
const codes = Array.from({ length: 1000 }, (_, k) => (k % 2 ? 20000 : 21000));
const flags = st => codes.map((_, k) => (k % 2 ? 3 : 0) | (k >= 200 && k < 800 ? st << 4 : 0));

test('kind of a row', () => {
  assert.deepEqual([[0, 5, 0], [-3, 0, 1], [7, 1, 0], [7 + 1 / 4096, 1, 0], [7 + 2 / 4096, 1, 0], [0, 0, -2], [0, 0, -1], [0, 0, 0]].map(a => rowKind(...a)),
    [0, NO_CURRENT, LOST, NOT_MEASURED, SKIPPED, SKIPPED, NOT_MEASURED, NOT_MEASURED]);
  assert.equal([SKIPPED, NO_CURRENT, NOT_MEASURED, LOST, SKIPPED, 0].reduce(worse, 0), LOST);
  for (const k of [LOST, SKIPPED, NOT_MEASURED]) assert.equal(captureKind({ gaps: [1], gapN: [withKind(12.9, k)], range: [0] }, 0), k);
});
test('a quiet row marks only a column without any value', () => {
  const g = new Uint8Array(3);
  mark(g, 0, SKIPPED, true); mark(g, 1, SKIPPED, true); mark(g, 2, SKIPPED, true); mark(g, 2, LOST, false); mark(g, 2, NOT_MEASURED, true);
  assert.ok(isQuiet(g[0]) && kindOf(g[0]) === SKIPPED);
  settle(g, c => c !== 0);
  assert.deepEqual([...g], [0, SKIPPED, LOST]);
});
test('engine: each kind keeps its name, at every row rate', { skip: !have && 'wasm pkg not built' }, async () => {
  const m = await import(new URL('../src/engine/wasm/pkg/pa_wasm.js', import.meta.url).href);
  m.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') });
  const kinds = (rate, avg, feed) => {
    const p = new m.Processor(rate, avg, SPS, 0); feed(p);
    const b = new Float64Array(18 * 4096), n = p.takeLive(b), t = new Float64Array(16), set = new Set(); let count = 0;
    p.totals(t);
    for (let r = 0; r < n; r++) { const o = r * 18; count += Math.floor(Math.abs(b[o + 7])); set.add(rowKind(b[o + 7], b[o + 12], b[o + 8])); }
    return { set, count, total: t[7] };
  };
  for (const [rate, avg] of [[400000, 0], [100000, 1], [10000, 2]]) {
    const run = st => kinds(rate, avg, p => { p.feed(frame(0, 0, codes, flags(st))); p.feed(frame(1, 1000, codes, codes.map((_, k) => (k % 2 ? 3 : 0)))); });
    const drop = run(1), blank = run(2), lost = kinds(rate, avg, p => { p.feed(frame(0, 0, codes, flags(0))); p.feed(frame(1, 2000, codes, flags(0), 1000)); });
    assert.ok(drop.set.has(SKIPPED) && !drop.set.has(LOST), `skipped at ${rate}: ${[...drop.set]}`);
    assert.ok((blank.set.has(NOT_MEASURED) || blank.set.has(NO_CURRENT)) && !blank.set.has(LOST) && !blank.set.has(SKIPPED), `not measured at ${rate}: ${[...blank.set]}`);
    assert.ok(lost.set.has(LOST) && !lost.set.has(SKIPPED), `lost at ${rate}: ${[...lost.set]}`);
    if (avg) for (const r of [drop, blank, lost]) assert.equal(r.count, r.total); // the kind never changes the count
  }
});
/** Rows with every kind in runs, some with valid samples next to the gap. */
function rows(n) {
  const r = emptyRows(n); let seed = 7; const rnd = () => (seed = seed * 16807 % 2147483647) / 2147483647;
  for (let i = 0, k = 0, left = 0; i < n; i++) {
    if (!left--) { k = rnd() < 0.7 ? 0 : 1 + Math.floor(rnd() * 6); left = Math.floor(rnd() * 90); }
    const ok = k === 0 || (k < 5 && k !== 3 && rnd() < 0.3);
    r.t[i] = i * 40 / SPS; r.cnt[i] = ok ? 20 : 0; r.range[i] = 1;
    if (k === 5 || k === 6) { r.gaps[i] = 2; r.range[i] = k === 5 ? -2 : -1; }
    else if (k) { r.gaps[i] = k === 3 ? 3 : 1; r.gapN[i] = k === 3 ? 40 : withKind(20, k); }
    const v = 3 + rnd(); r.v[i] = r.vmin[i] = r.vmax[i] = v; r.a[i] = r.amin[i] = r.amax[i] = rnd() * 1e-3; r.p[i] = r.pmin[i] = r.pmax[i] = v * r.a[i];
  }
  r.n = n; countKinds(r); return r;
}
test('recording: columns show the same kinds through the pyramid as row by row', () => {
  const r = rows(60000), py = new Pyramid(SPS), res = checkViews(r, (a, b, n) => py.cols(r, a, b, n), 300, SPS, 3);
  assert.equal(res.bad, 0, res.first);
  assert.equal(new Set(py.cols(r, 0, 1, 2000).gaps).size, 5);
});
test('downsample keeps the kind and whole counts', () => {
  const r = rows(20000), d = downRows(r, 0, r.n, 1000), sum = x => { let s = 0; for (let i = 0; i < x.n; i++) s += Math.floor(x.gapN[i]); return s; };
  assert.equal(sum(d), sum(r));
  const all = (x, k) => x[k].subarray(0, x.n).reduce((a, b) => a + b, 0);
  for (const k of ['lostN', 'skipN', 'unmeasN']) { assert.ok(all(r, k) > 0); assert.equal(all(d, k), all(r, k), k); }
  for (let i = 0; i < d.n; i++) {
    let w = 0; for (let j = i * 10; j < i * 10 + 10; j++) if (r.gaps[j] === 1) w = worse(w, captureKind(r, j));
    if (w) assert.equal(captureKind(d, i), w, `step ${i}`);
  }
});
