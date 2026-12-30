// Hard rule (owner 12-29): zoomed out the plot never shows more than the highest sample of the chosen rate, nor less than
// its lowest, and a zoom never changes the highest peak of a stretch. The real live engine, the real plot columns, live
// and in a recording, against the samples of each rate worked out here from the engine's 400 kSPS output.
import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync, writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { createServer } from 'vite';
import { encodeFrame } from '../src/link/pas1.ts';
import { ROW } from '../src/engine/row.ts';

const root = fileURLToPath(new URL('..', import.meta.url)), pkg = root + 'src/engine/wasm/pkg/';
const have = existsSync(pkg + 'pa_wasm_bg.wasm'), skip = !have && 'wasm pkg not built';
const SPS = 400_000, PER_FRAME = 1000, SECONDS = 32;

/* ---------- the signal: 3.3 V, 1 to 2 mA, single samples and short pulses standing out ---------- */
const code = uv => Math.max(0, Math.min(65535, Math.round(uv * 65536 / 2_500_000)));
const vCode = v => code(v * 0.153976 * 1e6), iCode = a => code(50_080 + a * 40 * 1e6);
const at = s => Math.round(s * SPS);
const spikes = new Map(), dips = new Map(), volts = new Map();
for (const [s, a] of [[0.71234, 0.030], [3.33333, 0.022], [6.0001, 0.035], [11.11117, 0.027], [17.5, 0.033], [24.87654, 0.025], [28.00001, 0.031], [30.5005, 0.029], [31.20002, 0.024]]) spikes.set(at(s), a);
for (const s of [2.2, 9.9, 19.19, 29.29]) dips.set(at(s), -0.004);
for (const [s, v] of [[4.4, 3.6], [14.00002, 2.9], [30.1, 3.55]]) volts.set(at(s), v);
/** 0.6 ms pulses across the edges of 1 ms blocks. */
const pulse = n => [5.0007, 21.0007, 30.9007].some(s => n >= at(s) && n < at(s) + 240);
function* frames() {
  const codes = new Uint16Array(2 * PER_FRAME), flags = new Uint8Array(2 * PER_FRAME);
  for (let seq = 0, n = 0; seq < SECONDS * SPS / PER_FRAME; seq++) {
    for (let k = 0; k < PER_FRAME; k++, n++) {
      const base = 0.0015 + 0.0004 * Math.sin(n / 90_000) + (((n * 2654435761) >>> 24) - 128) * 4e-7;
      codes[2 * k] = vCode(volts.get(n) ?? 3.3); codes[2 * k + 1] = iCode(spikes.get(n) ?? dips.get(n) ?? (pulse(n) ? 0.018 : base));
      flags[2 * k] = 3; flags[2 * k + 1] = 1;
    }
    yield encodeFrame({ seq, first: seq * 2 * PER_FRAME }, codes, flags);
  }
}

let server, stream, client, engine, capture, recview, rawzoom;
const all = []; // the frames
/** Every sample as the engine gives it: current, voltage, power. */
const s400 = [0, 1, 2].map(() => new Float64Array(SECONDS * SPS));
let count = 0;
const tick = (ms = 0) => new Promise(r => setTimeout(r, ms));

/** The samples of a rate: mean of each block of the grid, or its first sample. */
const ofRate = new Map();
function samples(rate, avg) {
  const key = `${rate}|${avg}`;
  if (ofRate.has(key)) return ofRate.get(key);
  const per = SPS / rate, n = Math.floor(count / per), out = s400.map(() => new Float64Array(n));
  for (let s = 0; s < 3; s++) for (let b = 0; b < n; b++) {
    if (avg === 0) { out[s][b] = s400[s][b * per]; continue; }
    let sum = 0; for (let i = b * per; i < (b + 1) * per; i++) sum += s400[s][i];
    out[s][b] = sum / per;
  }
  ofRate.set(key, { per, n, out });
  return ofRate.get(key);
}
/** Lowest and highest sample of `s` whose block touches `a` to `b` (samples of time). */
function ends(q, s, a, b) {
  let lo = Infinity, hi = -Infinity;
  for (let i = Math.max(0, Math.floor(a / q.per)); i < Math.min(q.n, Math.ceil(b / q.per)); i++) { const x = q.out[s][i]; if (x < lo) lo = x; if (x > hi) hi = x; }
  return [lo, hi];
}
const drawnEnds = c => { let lo = Infinity, hi = -Infinity; for (let i = 0; i < c.mn.length; i++) { if (c.mn[i] < lo) lo = c.mn[i]; if (c.mx[i] > hi) hi = c.mx[i]; } return [lo, hi]; };
const NAMES = ['amps', 'volts', 'watts'];
const table = [];
/** What is drawn of t0 to t1, and what peaks and scale are read from, against the samples of the rate. */
function check(where, w, rate, avg, t0, t1, cols, bad, coarse = 0) {
  // `coarse`: samples the history's points stand together far back, where the span is not read again (the readers beside the plot).
  const q = samples(rate, avg), col = (t1 - t0) * SPS / cols, edge = Math.max(col * 2, q.per * 1.5, coarse);
  for (let s = 0; s < 3; s++) {
    const [most, least] = [ends(q, s, t0 * SPS - edge, t1 * SPS + edge), ends(q, s, t0 * SPS + edge, t1 * SPS - edge)];
    const tol = 2e-6 * Math.max(Math.abs(most[0]), Math.abs(most[1])) + 1e-9;
    for (const [what, c] of [['drawn', w[NAMES[s]]], ['peaks', (w.raw ?? w)[NAMES[s]]]]) {
      const [lo, hi] = drawnEnds(c);
      const line = `${where} ${rate} SPS ${avg ? 'mean' : 'off'} ${(t1 - t0).toPrecision(3)} s ${NAMES[s]} ${what}: drawn ${lo.toPrecision(7)} .. ${hi.toPrecision(7)}, samples ${least[0].toPrecision(7)} .. ${least[1].toPrecision(7)}`;
      if (s === 0 && what === 'drawn') table.push([where, rate, avg, +(t1 - t0).toPrecision(3), +t1.toFixed(2), least[1], hi]);
      if (hi > most[1] + tol || lo < most[0] - tol || (least[1] > -Infinity && (hi < least[1] - tol || lo > least[0] + tol))) bad.push(line);
    }
  }
}
const report = bad => assert.equal(bad.length, 0, `${bad.length} views wrong\n${bad.slice(0, 12).join('\n')}`);

before(async () => {
  if (!have) return;
  globalThis.__PA_DEVICE__ = false; globalThis.__PA_VERSION__ = 'test';
  globalThis.requestAnimationFrame = () => 0;
  globalThis.innerWidth = 1600; globalThis.innerHeight = 900; globalThis.window = globalThis;
  const nothing = () => {};
  globalThis.addEventListener = nothing; globalThis.removeEventListener = nothing; globalThis.location = { search: '', host: '', href: 'file:///' };
  const kept = new Map();
  globalThis.localStorage = { getItem: k => kept.get(k) ?? null, setItem: (k, v) => kept.set(k, String(v)), removeItem: k => kept.delete(k) };
  globalThis.getComputedStyle = () => ({ getPropertyValue: () => '' }); globalThis.matchMedia = () => ({ matches: false, addEventListener: nothing });
  globalThis.document = { hidden: false, baseURI: 'file:///', addEventListener: nothing, removeEventListener: nothing, documentElement: { addEventListener() {}, removeEventListener() {}, dataset: {}, style: { setProperty: nothing }, setAttribute: nothing }, body: {}, createElement: () => ({ style: {}, getContext: () => null }), fonts: { addEventListener: nothing, ready: Promise.resolve() } };
  const link = `import { openCore } from '@/engine/live/client';
    export async function openLink(target) { const { id } = await openCore('bytes', target); return { id, kind: 'demo', where: 'test', kept: false, scpi: async () => '', onStream: () => () => {}, close() {} }; }`;
  server = await createServer({ root, configFile: false, logLevel: 'silent', server: { middlewareMode: true, hmr: false, watch: null }, optimizeDeps: { noDiscovery: true },
    define: { __PA_DEVICE__: 'false', __PA_VERSION__: '"test"' },
    resolve: { alias: [{ find: /^@\/link$/, replacement: 'virtual:testlink' }, { find: '@', replacement: root + 'src' }] },
    plugins: [{ name: 'testlink', resolveId: id => (id === 'virtual:testlink' ? '\0testlink' : null), load: id => (id === '\0testlink' ? link : null) }] });
  engine = await server.ssrLoadModule('/src/engine/wasm/pkg/pa_wasm.js');
  engine.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') });
  client = await server.ssrLoadModule('/src/engine/live/client.ts');
  await server.ssrLoadModule('/src/state/unit.ts'); // before the plot: they import each other
  stream = await server.ssrLoadModule('/src/state/stream.ts');
  capture = await server.ssrLoadModule('/src/state/capture.ts');
  recview = await server.ssrLoadModule('/src/state/recview.ts');
  rawzoom = await server.ssrLoadModule('/src/state/rawzoom.ts');
  const p = new engine.Processor(SPS, 0, 10, 0), rows = new Float64Array(ROW * 4096);
  const take = () => { for (let k; (k = p.takeLive(rows)) > 0;) for (let j = 0; j < k; j++) { const i = rows[j * ROW]; s400[0][i] = rows[j * ROW + 2]; s400[1][i] = rows[j * ROW + 5]; s400[2][i] = rows[j * ROW + 10]; count = Math.max(count, i + 1); } };
  for (const f of frames()) { all.push(f); p.feed(f); take(); }
  p.finish(); take(); p.free();
});
after(async () => { if (process.env.PA_ZOOM_TABLE) writeFileSync(process.env.PA_ZOOM_TABLE, JSON.stringify(table)); await server?.close(); setTimeout(() => process.exit(), 200).unref(); });

const SPANS = [31, 12, 4, 1, 0.2, 0.05, 0.004];
const RATES = [[10_000, 1], [1000, 1], [100, 1], [10, 1], [1000, 0], [100_000, 1], [10_000, 0]];
const COLS = 900;

/** The live stream fed to the running page. */
async function feed() {
  for (let i = 0; i < all.length; i += 40) {
    for (let j = i; j < Math.min(all.length, i + 40); j++) client.send({ k: 'bytes', id: stream.link.value.id, b: all[j].slice() });
    await tick(1);
  }
  for (let last = -1, i = 0; stream.nowS() !== last || stream.nowS() < SECONDS - 0.1; i++) { assert.ok(i < 600, `the plot has ${stream.nowS()} s`); last = stream.nowS(); await tick(100); }
}
/** A still view, once everything read for it is there. */
async function still(t0, t1) {
  let w = stream.plotCols(t0, t1, COLS, true, false);
  for (let quiet = 0, i = 0; quiet < 3 && i < 500; i++) { await tick(5); quiet = stream.zoomBusy() ? 0 : quiet + 1; w = stream.plotCols(t0, t1, COLS, true, false); }
  return w;
}
/** Where the views end: the newest part, and around single spikes further back. */
const viewsOf = (span, now) => (span >= 31 ? [[0.05, now - 0.15]] : [now - 0.15, 30.5005 + span * 0.37, 17.5 + span * 0.21, 3.33333 + span * 0.4].map(t1 => [t1 - span, t1]));

for (const [rate, avg] of RATES) test(`live, ${rate} SPS ${avg ? 'mean' : 'off'}: every zoom shows the peaks of that rate`, { skip, timeout: 600_000 }, async () => {
  stream.disconnect(); stream.setView(rate, avg);
  assert.ok(await stream.start(`${rate} ${avg}`));
  await tick(20);
  await feed();
  const bad = [], now = stream.nowS();
  for (const span of SPANS) for (const [t0, t1] of viewsOf(span, now)) {
    check('live', await still(t0, t1), rate, avg, t0, t1, COLS, bad);
    // the strip under the plot and every other reader of the plot's columns
    if (stream.shownCols) check('live columns', stream.shownCols(t0, t1, COLS), rate, avg, t0, t1, COLS, bad, t0 < now - 5 ? SPS / 1000 : 0);
  }
  // the view that follows the stream, at each length
  for (const span of SPANS) { stream.plotCols(now - 0.15 - span, now - 0.15, COLS); await tick(30); check('following', stream.plotCols(now - 0.15 - span, now - 0.15, COLS), rate, avg, now - 0.15 - span, now - 0.15, COLS, bad); }
  report(bad);
});

async function recording(sizeHint) {
  const cap = await capture.newCapture('t', sizeHint);
  const head = { app: 'PowerAnalyzer', version: 'test', unit: 'test', started: '', setV: null, limitA: null };
  cap.start(head);
  for (const f of all) cap.push(f);
  cap.end();
  cap.source = new Blob([new TextEncoder().encode(capture.MAGIC + JSON.stringify(head) + '\n'), ...all]);
  return { id: 7, cap, view: [cap.t0, cap.t1], mark: null };
}
/** The plot of a recording, once everything read for it is there. */
async function shown(tab, t0, t1) {
  const draw = () => { const w = tab.cap.cols(t0, t1, COLS); recview.layPicked(tab, t0, t1, COLS, w); return w; };
  let w = draw(), rev = -1;
  for (let quiet = 0, i = 0; quiet < 5 && i < 2000; i++) { await tick(30); const r = rawzoom.rawRev.value; quiet = r === rev && !recview.reading?.() ? quiet + 1 : 0; rev = r; w = draw(); }
  return w;
}
// rows of every few samples, and rows of 2.4 ms as in a long recording
for (const [name, size] of [['short rows', 32 * 2_430_000], ['long rows', 4800 * 2_430_000]]) test(`recording with ${name}: every zoom shows the peaks of the chosen rate`, { skip, timeout: 900_000 }, async () => {
  const tab = await recording(size), bad = [];
  for (const [rate, avg] of RATES.filter(([r, a]) => r !== 1000 || !a)) {
    stream.liveRate.value = rate; stream.liveAvg.value = avg;
    for (const span of SPANS) for (const [t0, t1] of viewsOf(span, tab.cap.t1).slice(0, 2)) check(`recording ${name}`, await shown(tab, t0, t1), rate, avg, t0, t1, COLS, bad);
  }
  report(bad);
});
