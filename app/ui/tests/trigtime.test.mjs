import test from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { EdgeWatch, timeWatch, timeWords } from '../src/state/trigtime.ts';
import { demoLink } from '../src/link/demo.ts';
const pkg = fileURLToPath(new URL('../src/engine/wasm/pkg/', import.meta.url)), have = existsSync(pkg + 'pa_wasm.js');
const S = { src: 'I', line: 0, kind: 'long', high: true, level: 0.001, hyst: 0.05, time: 0.005 };

test('words', () => {
  assert.equal(timeWords(S, '1 mA', '5 ms'), 'Current over 1 mA for 5 ms or more.');
  assert.equal(timeWords({ ...S, kind: 'short', high: false, src: 'V' }, '2 V', '1 ms'), 'Voltage under 2 V for less than 1 ms.');
  assert.equal(timeWords({ ...S, kind: 'miss', src: 'D', line: 3 }, '', '1 s'), 'D3 high not seen for 1 s.');
});
test('what the engine is told', () => {
  assert.deepEqual(timeWatch(S), { src: 0, kind: 0, high: true, level: 0.001, hyst: 0.00005, seconds: 0.005 });
  assert.equal(timeWatch({ ...S, src: 'D', line: 5, kind: 'miss' }).src, 15); assert.equal(timeWatch({ ...S, kind: 'edge' }), null);
});
/** The same by hand, from the rows of single samples: a plain list of pulses first, then the times. */
function byHand(t, x, s) {
  const p = []; let on = null, end = NaN;
  for (let k = 0; k < t.length; k++) {
    const now = on ? x[k] >= s.level * (1 - s.hyst) : x[k] >= s.level;
    if (on === false && now) p.push([t[k], Infinity]); if (on && !now && p.length) p[p.length - 1][1] = t[k];
    on = now; end = t[k];
  }
  const T = s.time * 400_000, first = (a, f) => { for (const y of t) if (y >= a && f(y)) return y; };
  if (s.kind === 'short') return p.filter(q => q[1] - q[0] < T).map(q => q[1]);
  if (s.kind === 'long') return p.filter(q => Math.min(q[1], end + 1) - q[0] > T).map(q => first(q[0] + T, () => true)).filter(y => y !== undefined);
  return [[t[0]], ...p].map((q, k, all) => { const d = q[0] + T; const next = all[k + 1]?.[0] ?? Infinity; const y = first(d, z => z > d); return y !== undefined && y < next ? y : undefined; }).filter(y => y !== undefined);
}
test('2.6 s of the demo unit: every kind fires at the samples found by hand', { skip: !have && 'wasm pkg not built' }, async () => {
  const m = await import(new URL('../src/engine/wasm/pkg/pa_wasm.js', import.meta.url).href); m.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') });
  const l = demoLink(''), parts = []; l.onStream(b => parts.push(b.slice())); await new Promise(r => setTimeout(r, 2600)); l.close();
  const p = new m.Processor(400000, 0, 10, 0), t = [], x = [], buf = new Float64Array(18 * 4096);
  const take = () => { for (let k; (k = p.takeLive(buf));) for (let j = 0; j < k; j++) if (buf[j * 18 + 12] > 0) { t.push(buf[j * 18]); x.push(buf[j * 18 + 1]); } };
  for (const b of parts) { p.feed(b); take(); } p.finish(); take();
  assert.ok(t.length > 900_000);
  const all = {};
  for (const s of [S, { ...S, kind: 'short' }, { ...S, kind: 'miss', level: 0.01, time: 0.8 }, { ...S, kind: 'miss', time: 0.2 }, { ...S, level: 0.01, time: 0.0055 }, { ...S, kind: 'long', level: 0.01, time: 0.0093 }]) {
    const w = timeWatch(s), q = new m.Processor(10000, 1, 10, 0), out = [];
    q.watchTime(w.src, w.kind, w.high, w.level, w.hyst, w.seconds);
    // cut into odd pieces: nothing depends on where a chunk ends
    for (const b of parts) { for (let k = 0; k < b.length; k += 5003) q.feed(b.subarray(k, k + 5003)); out.push(...q.takeTimed()); }
    q.finish(); out.push(...q.takeTimed());
    assert.deepEqual(out, byHand(t, x, s), JSON.stringify(s)); all[`${s.kind} ${s.time}`] = out.length;
  }
  // The demo's current falls to its sleep value for one sample at 0.6232 s: that ends the pulse there.
  // One burst a second is over 1 mA for 10 ms, the four ticks for 4.5 ms.
  assert.ok(all['long 0.005'] >= 2 && all['short 0.005'] >= 8, JSON.stringify(all)); assert.equal(all['long 0.0093'], 0); assert.ok(all['long 0.0055'] >= 2); assert.ok(all['miss 0.8'] >= 1);
});
test('a rise is no fall with noise on it', () => {
  const e = new EdgeWatch(), n = (a, b) => { let r = 0, f = 0; for (let i = 0; i <= 400; i++) { const v = a + (b - a) * i / 400, x = e.row(v - 0.02, v + 0.02, 2, 0.1); r += x.rise; f += x.fall; } return [r, f]; };
  assert.deepEqual(n(1, 3), [1, 0], 'slow rise'); assert.deepEqual(n(3, 1), [0, 1], 'slow fall');
  assert.deepEqual(e.row(0.99, 3, 2, 0.1), { rise: true, fall: false }, 'a step inside one row');
  e.reset(); assert.deepEqual(e.row(1.9, 2.1, 2, 0), { rise: false, fall: false }, 'the first row says nothing');
});
