// Releases with firmware (src/update/release.ts): GitHub and the unit are made up here, nothing leaves the PC.
import test from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { crcWords } from '../src/update/pafw.ts';
import { anyDue, due, installRelease, newest, parseManifest } from '../src/update/release.ts';
import { fwRun } from '../src/update/firmware.ts';

const enc = s => new TextEncoder().encode(s), sha = b => createHash('sha256').update(b).digest('hex');
const PAGE = { 'INDEX.HTM': enc('<html>'), 'APP.JS': enc('new app') };
const paVer = v => enc(JSON.stringify({ app: 'PowerAnalyzer', version: v, files: Object.entries(PAGE).map(([file, b]) => ({ file, bytes: b.length, sha256: sha(b) })) }));
/** A .pafw: kind -> version. */
function pafw(parts, board = 'SMU-MAIN-V1') {
  const NUM = { display: 1, main: 2, panel: 3, loader: 4, pictures: 5 }, head = Buffer.alloc(512), body = []; let off = 512, i = 0;
  const list = Object.entries(parts);
  head.write('PAFW'); head.writeUInt32LE(1, 4); head.writeUInt32LE(list.length, 12); head.write(board, 16); head.write(parts.main ?? 'x', 32);
  for (const [k, v] of list) {
    const d = Buffer.alloc(512, NUM[k]), at = 72 + 72 * i++;
    head.writeUInt32LE(NUM[k], at); head.writeUInt32LE(off, at + 4); head.writeUInt32LE(512, at + 8); createHash('sha256').update(d).digest().copy(head, at + 16); head.write(v, at + 48);
    body.push(d); off += 512;
  }
  head.writeUInt32LE(off, 8);
  head.writeUInt32LE(crcWords(new DataView(head.buffer, head.byteOffset, 512), 508), 508);
  return new Uint8Array(Buffer.concat([head, ...body]));
}
const FW = { display: '0.2.0+aaaaaaa', main: '0.2.0+aaaaaaa', pictures: '', loader: '3', panel: '0.3.0+aaaaaaa' };
const it = (version, b) => ({ version, bytes: b.length, sha256: sha(b) });
/** What scripts/release-web.mjs publishes. */
function release({ page, fw, version = '0.2.0' }) {
  const f = {}, man = { app: 'PowerAnalyzerRelease', format: 1, version };
  if (page) { Object.assign(f, PAGE); f['PA.VER'] = paVer(page); man.page = it(page, f['PA.VER']); }
  if (fw) {
    f['FW.PAF'] = pafw(fw); man.firmware = { ...it(fw.main ?? fw.panel, f['FW.PAF']), board: 'SMU-MAIN-V1', file: 'FW.PAF' };
    for (const k of ['main', 'panel', 'loader']) if (fw[k]) man.firmware[k] = it(fw[k], enc(k));
  }
  f['RELEASE.VER'] = enc(JSON.stringify(man));
  return { tag: `v${version}`, files: f };
}
const UNIT = { stage: 'idle', what: 'main', pct: 0, err: '', fw: '0.1.0+old', panel: '0.1', loader: 2, back: '', hold: '', flash: 960 };
function world(rel, { status = 200, bad, cut, hold = '', offline } = {}) {
  const log = [], card = {}; let staged = null;
  const st = { ...UNIT, hold };
  globalThis.fetch = async (u, o = {}) => {
    const github = u.startsWith('https://');
    if (offline && github) throw new TypeError('Failed to fetch');
    if (!github) log.push(`${o.method ?? 'GET'} ${u}`);
    const ok = (b, s = 200) => new Response(b, { status: s });
    if (u.startsWith('https://api.')) return ok(JSON.stringify({ tag_name: rel.tag, body: '- New' }), status);
    if (github) {
      const f = u.split('/').pop(), b = rel.files[f];
      if (!b) return ok('', 404);
      if (f === cut) return new Response(new ReadableStream({ start(c) { c.enqueue(b.slice(0, 100)); c.error(new TypeError('network')); } }));
      return ok(f === bad ? Uint8Array.from(b, (x, i) => (i === b.length - 1 ? x ^ 1 : x)) : b);
    }
    if (u.endsWith('/begin')) { staged = { 'PA.VER': o.body }; return ok('{"ok":true}'); }
    if (u.includes('/api/update/file/')) { const f = u.split('/').pop(), b = new Uint8Array(o.body); staged[f] = b; return ok(JSON.stringify({ ok: true, sha256: sha(b), size: b.length })); }
    if (u.endsWith('/commit')) { Object.assign(card, staged); return ok('{"ok":true}'); }
    if (u.endsWith('/PA.VER')) return ok(card['PA.VER'] ?? '', card['PA.VER'] ? 200 : 404);
    throw new Error('asked ' + u);
  };
  const way = {
    async call(path, method) {
      if (method === 'POST') log.push(`FW ${path}`);
      if (path === '/check') st.stage = 'ready';
      if (path.startsWith('/start')) {
        if (st.hold) throw new Error(st.hold);   // the unit refuses too
        const w = Number(path.slice(7)); st.stage = 'done'; st.what = w & 2 ? 'panel' : w & 1 ? 'main' : 'loader';
        if (w & 1) st.fw = rel.fw?.main ?? '0.2.0+aaaaaaa'; if (w & 2) st.panel = '0.3'; if (w === 4) st.loader = 3;
      }
      return { ...st };
    },
    async put(b, on) { log.push('FW put'); on(100); return { size: b.byteLength, sha256: sha(new Uint8Array(b)) }; },
  };
  fwRun.value = { busy: false, step: '', pct: null, done: '', err: '' };
  return { log, card, st, way };
}
const go = async (w, page = '0.1.6') => { const { rel, man } = await newest(), d = due(man, page, w.st); return { d, man, run: () => installRelease(rel, man, d, w.way, () => {}) }; };

test('a release with everything: firmware first, the page last, the loader not with them', async () => {
  const w = world(release({ page: '0.2.0', fw: FW })), r = await go(w);
  assert.deepEqual(r.d, { page: '0.2.0', main: '0.2.0+aaaaaaa', panel: '0.3.0+aaaaaaa', loader: '3' });
  assert.equal((await r.run()).page, '0.2.0');
  assert.deepEqual(w.log.slice(0, 3), ['FW put', 'FW /check', 'FW /start/3']);
  assert.ok(w.log.findIndex(x => x.includes('/api/update/begin')) > 2);
  // the next look: only the loader is left, then nothing
  const s = await go(w, '0.2.0'); assert.deepEqual(s.d, { page: '', main: '', panel: '', loader: '3' });
  await s.run(); assert.equal(w.log.at(-1), 'FW /start/4'); assert.ok(!anyDue((await go(w, '0.2.0')).d));
});
test('only the page: the firmware is not asked for anything', async () => {
  const w = world(release({ page: '0.2.0' })), r = await go(w);
  assert.deepEqual(r.d, { page: '0.2.0', main: '', panel: '', loader: '' }); await r.run();
  assert.ok(!w.log.some(x => x.startsWith('FW'))); assert.equal(new TextDecoder().decode(w.card['APP.JS']), 'new app');
});
test('an older release without a list is the web app alone', async () => {
  const x = release({ page: '0.2.0' }); delete x.files['RELEASE.VER'];
  const w = world(x), r = await go(w); assert.equal(r.d.page, '0.2.0'); await r.run(); assert.ok(w.card['APP.JS']);
});
test('only firmware: the page stays', async () => {
  const w = world(release({ fw: { display: FW.main, main: FW.main, pictures: '' } })), r = await go(w);
  assert.deepEqual(r.d, { page: '', main: FW.main, panel: '', loader: '' }); assert.equal((await r.run()).page, '');
  assert.deepEqual(w.log, ['FW put', 'FW /check', 'FW /start/1']);
  const p = world(release({ fw: { panel: FW.panel } })), q = await go(p); assert.equal(q.d.panel, FW.panel); await q.run(); assert.ok(p.log.includes('FW /start/2'));
});
test('older or the same: never offered', async () => {
  const m = parseManifest(JSON.parse(new TextDecoder().decode(release({ page: '0.1.5', fw: { ...FW, main: '0.0.9+b', panel: '0.1.7+b', loader: '2' } }).files['RELEASE.VER'])));
  assert.ok(!anyDue(due(m, '0.1.6', UNIT)));
  assert.equal(due(m, '0.1.5', UNIT).page, '');
  assert.equal(due({ ...m, firmware: { ...m.firmware, main: it('0.1.0+zzz', enc('x')) } }, '0.1.6', UNIT).main, '', 'the same version from another commit is not newer');
});
test('another board, 480 KB flash, a unit without updates, no unit', async () => {
  const man = (await go(world(release({ fw: FW })))).man;
  assert.ok(!anyDue(due({ ...man, firmware: { ...man.firmware, board: 'OTHER' } }, '9.0.0', UNIT)));
  assert.deepEqual(due(man, '9.0.0', { ...UNIT, flash: 480 }), { page: '', main: '', panel: FW.panel, loader: '' });
  assert.ok(!anyDue(due(man, undefined, null)));
});
const untouched = async (opts, why, x = release({ page: '0.2.0', fw: FW })) => {
  const w = world(x, opts), r = await go(w); await assert.rejects(r.run(), why); assert.deepEqual(w.log, [], 'the unit was asked for something'); assert.deepEqual(w.card, {});
};
test('a wrong checksum or a download cut off: the unit is not touched', async () => {
  await untouched({ bad: 'FW.PAF' }, /Firmware came damaged/); await untouched({ cut: 'FW.PAF' }, /cut off/);
  await untouched({ bad: 'APP.JS' }, /damaged/); await untouched({ cut: 'APP.JS' }, /./);
  const x = release({ page: '0.2.0', fw: FW }), m = JSON.parse(new TextDecoder().decode(x.files['RELEASE.VER'])); m.firmware.main.version = '0.2.1+aaaaaaa';
  x.files['RELEASE.VER'] = enc(JSON.stringify(m)); await untouched({}, /Release damaged/, x);
});
test('output on: the unit refuses, the page is not changed either', async () => {
  const w = world(release({ page: '0.2.0', fw: FW }), { hold: 'Output is on.' }), r = await go(w);
  await assert.rejects(r.run(), /Output is on/); assert.deepEqual(w.log, ['FW put', 'FW /check', 'FW /start/3']); assert.deepEqual(w.card, {});
});
test('offline, rate limit, a damaged list', async () => {
  const x = release({ page: '0.2.0', fw: FW });
  world(x, { offline: true }); await assert.rejects(newest(), /not reachable/);
  world(x, { status: 403 }); await assert.rejects(newest(), /hour/);
  for (const t of ['{', '{}', '{"app":"PowerAnalyzerRelease","format":1,"version":"1","firmware":{"version":"1"}}']) { x.files['RELEASE.VER'] = enc(t); world(x); await assert.rejects(newest(), /damaged/); }
  x.files['RELEASE.VER'] = enc('{"app":"PowerAnalyzerRelease","format":2,"version":"1"}'); world(x); await assert.rejects(newest(), /too new/);
});
