import test from 'node:test'; import assert from 'node:assert/strict'; import { createHash } from 'node:crypto';
import { parseRelease, isNew, due, download, install, latest, EVERY_MS } from '../src/update/github.ts';
const enc = s => new TextEncoder().encode(s), sha = b => createHash('sha256').update(b).digest('hex');
const files = { 'INDEX.HTM': enc('<html>'), 'APP.JS': enc('new app') };
const ver = v => JSON.stringify({ app: 'PowerAnalyzer', version: v, files: Object.entries(files).map(([file, b]) => ({ file, bytes: b.length, sha256: sha(b) })) });
/** GitHub and the unit in one: what the page asks and what the card holds. */
function world({ bad, status = 200, holds = '0.1.2' } = {}) {
  const log = [], card = {}; let staged = null;
  globalThis.fetch = async (u, o = {}) => {
    log.push(`${o.method ?? 'GET'} ${u}`);
    const ok = (b, s = 200) => new Response(b, { status: s });
    if (u.startsWith('https://api.')) return ok(JSON.stringify({ tag_name: 'v0.1.2', body: '- New' }), status);
    if (u.startsWith('https://raw.')) { const f = u.split('/').pop(); return ok(f === 'PA.VER' ? ver(holds) : f === bad ? enc('broken!') : files[f]); }
    if (u.endsWith('/begin')) { staged = { 'PA.VER': o.body }; return ok('{"ok":true}'); }
    if (u.includes('/file/')) { const f = u.split('/').pop(), b = new Uint8Array(o.body); staged[f] = b; return ok(JSON.stringify({ ok: true, sha256: sha(b), size: b.length })); }
    if (u.endsWith('/commit')) { Object.assign(card, staged); return ok('{"ok":true}'); }
    if (u.endsWith('/PA.VER')) return ok(card['PA.VER'] ?? '', card['PA.VER'] ? 200 : 404);
    throw new Error('asked ' + u);
  };
  return { log, card };
}
test('version, newer, how often', () => {
  assert.deepEqual(parseRelease({ tag_name: 'v0.1.2', body: 'x' }), { version: '0.1.2', tag: 'v0.1.2', notes: 'x' });
  assert.throws(() => parseRelease({ tag_name: 'latest/../x' })); assert.throws(() => parseRelease({}));
  const r = { version: '0.1.10' }; assert.ok(isNew(r, '0.1.9') && isNew(r, null) && !isNew(r, '0.1.10') && !isNew(r, '0.2.0'));
  assert.ok(due(0, 1e12) && due(1e12, 1e12 + EVERY_MS) && !due(1e12, 1e12 + 1000) && due(2e12, 1e12));
});
test('a release goes onto the card, the version reads back', async () => {
  const w = world(), r = await latest(); assert.equal(await install(r, () => {}, () => {}), '0.1.2');
  assert.equal(new TextDecoder().decode(w.card['APP.JS']), 'new app');
  assert.ok(w.log.includes('GET https://raw.githubusercontent.com/arwidcool/PowerAnalyzer/webapp-v0.1.2/APP.JS'));
});
test('a damaged file or a wrong version: the unit is not asked at all', async () => {
  let w = world({ bad: 'APP.JS' }); await assert.rejects(download(await latest(), () => {}), /damaged/); assert.ok(!w.log.some(x => x.includes('/api/update')));
  w = world({ holds: '0.1.1' }); await assert.rejects(install(await latest(), () => {}, () => {}), /holds 0\.1\.1/); assert.ok(!w.log.some(x => x.includes('/api/update')));
});
test('what GitHub refuses is said', async () => {
  world({ status: 404 }); await assert.rejects(latest(), /not found/); world({ status: 403 }); await assert.rejects(latest(), /hour/);
  globalThis.fetch = async () => { throw new TypeError('x'); }; await assert.rejects(latest(), /not reachable/);
});
test('the newest release comes from the repository, GitHub itself only when that fails', async () => {
  const asked = []; let file = 200;
  globalThis.fetch = async u => { asked.push(u); return u.endsWith('/main/app/latest.json') ? new Response(file === 200 ? '{"tag_name":"v0.1.9","body":"a"}' : '', { status: file }) : new Response('{"tag_name":"v0.1.8","body":"b"}'); };
  assert.equal((await latest()).version, '0.1.9'); assert.equal(asked.length, 1); assert.ok(!asked[0].includes('api.github'));
  file = 404; assert.equal((await latest()).version, '0.1.8'); assert.ok(asked.at(-1).startsWith('https://api.github.com/'));
});
