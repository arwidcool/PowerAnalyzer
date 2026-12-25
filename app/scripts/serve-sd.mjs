// Mock unit: serves an SD card folder exactly as the unit's firmware must (docs/DEVICE-WEB.md) and, with --card,
// takes web app updates over HTTP the same way ("Updating the web app on the card"). For checking a card image and
// the update path on the PC, no board.
//   node scripts/serve-sd.mjs [folder] [port]                     read only, default dist-sd on 5321 (as before)
//        --demo   the plain address opens the demo (no unit behind this server)
//   node scripts/serve-sd.mjs --card <dir> [--from <dist-sd>] [--fresh] [--port N]
//        --card   the simulated card root (updates write here)       default D:/pio-build/PowerAnalyzer-app/card-sim
//        --from   copied into the card when it is empty or --fresh   default D:/pio-build/PowerAnalyzer-app/dist-sd
// Mock-only test hooks (the firmware has none of these):
//   header X-Mock-Client: <id>   client identity instead of the address (tests the one-driver rule from one PC)
//   POST /mock/driver  body <id> or empty: set or clear the driving client
//   header X-Mock-Cut: <n> on commit: the process exits after n root files were replaced (a power loss mid-swap)
// At start, a card with UPD/COMMIT.FLG finishes the swap first (what the unit does at boot).
import { createServer } from 'node:http';
import { readdirSync, readFileSync, writeFileSync, mkdirSync, rmSync, existsSync, copyFileSync, statSync, renameSync } from 'node:fs';
import { join } from 'node:path';
import { createHash } from 'node:crypto';

const argv = process.argv.slice(2);
const opt = (n, d) => { const i = argv.indexOf(n); return i >= 0 ? argv[i + 1] : d; };
const cardMode = argv.includes('--card');
const dir = cardMode ? opt('--card', 'D:/pio-build/PowerAnalyzer-app/card-sim') : (argv[0] || 'D:/pio-build/PowerAnalyzer-app/dist-sd');
const port = Number(cardMode ? opt('--port', 5322) : (argv[1] || 5321));
const from = opt('--from', 'D:/pio-build/PowerAnalyzer-app/dist-sd');

// DEVICE-WEB.md "Files on the card": type per extension; no-cache on INDEX.HTM and PA.VER, the rest may be cached.
const TYPES = { HTM: 'text/html', JS: 'text/javascript', CSS: 'text/css', WSM: 'application/wasm', WF2: 'font/woff2',
  TXT: 'text/plain', VER: 'application/json', SVG: 'image/svg+xml', JSN: 'application/json', ICO: 'image/x-icon' };
const IS83 = /^[A-Z0-9]{1,8}\.[A-Z0-9]{1,3}$/;
const UPD = join(dir, 'UPD'), FLAG = join(UPD, 'COMMIT.FLG');
const sha = b => createHash('sha256').update(b).digest('hex');
const log = s => console.log(`${new Date().toISOString().slice(11, 23)} ${s}`);

if (cardMode) {
  mkdirSync(dir, { recursive: true });
  const empty = readdirSync(dir).filter(f => f !== 'UPD').length === 0;
  if (argv.includes('--fresh') || empty) {
    for (const f of readdirSync(dir)) rmSync(join(dir, f), { recursive: true, force: true });
    for (const f of readdirSync(from)) copyFileSync(join(from, f), join(dir, f));
    log(`card ${dir} filled from ${from}`);
  }
  if (existsSync(FLAG)) { log('boot: COMMIT.FLG found, finishing the swap'); swap(Infinity); log('boot: swap finished'); }
}

/** Parse and check a PA.VER text. Returns [ver, null] or [null, error]. */
function parseVer(buf) {
  let v;
  try { v = JSON.parse(buf.toString('utf8')); } catch { return [null, 'PA.VER is not JSON']; }
  if (v?.app !== 'PowerAnalyzer' || typeof v.version !== 'string' || !Array.isArray(v.files)) return [null, 'PA.VER is not a PowerAnalyzer web app'];
  for (const f of v.files) {
    if (!IS83.test(f.file ?? '') || f.file === 'PA.VER') return [null, `bad name ${f.file}`];
    if (!Number.isInteger(f.bytes) || !/^[0-9a-f]{64}$/.test(f.sha256 ?? '')) return [null, `bad entry ${f.file}`];
  }
  if (!v.files.some(f => f.file === 'INDEX.HTM')) return [null, 'PA.VER: INDEX.HTM is not listed'];
  return [v, null];
}

/** The commit's swap from UPD/ into the root, PA.VER last, then UPD/ goes. Safe to run again after a cut: every
 *  step only copies the staged file over the root one. Files the old PA.VER named and the new one does not are
 *  removed; files no PA.VER names (the firmware's own, FONTS.BIN) are never touched. */
function swap(cutAfter) {
  const [nv] = parseVer(readFileSync(join(UPD, 'PA.VER')));
  let old = null;
  try { old = parseVer(readFileSync(join(dir, 'PA.VER')))[0]; } catch { /* first install */ }
  let n = 0;
  for (const f of nv.files) {
    const tmp = join(dir, f.file + '~');
    copyFileSync(join(UPD, f.file), tmp);
    renameSync(tmp, join(dir, f.file));
    if (++n >= cutAfter) { log(`MOCK CUT after ${n} files`); process.exit(99); }
  }
  if (old && old.version !== nv.version) {
    const keep = new Set(nv.files.map(f => f.file));
    for (const f of old.files) if (!keep.has(f.file)) rmSync(join(dir, f.file), { force: true });
  }
  copyFileSync(join(UPD, 'PA.VER'), join(dir, 'PA.VER~'));
  renameSync(join(dir, 'PA.VER~'), join(dir, 'PA.VER'));
  rmSync(UPD, { recursive: true, force: true });
}

let driver = null;          // the driving client (mock: set by /mock/driver); null = none, anyone may update
let owner = null, ownerAt = 0;  // the client that began the update in progress
const OWNER_IDLE_MS = 60_000;

function body(req) {
  return new Promise((res, rej) => {
    const parts = []; let n = 0;
    req.on('data', c => { n += c.length; if (n > 16 << 20) { rej(new Error('too large')); req.destroy(); } else parts.push(c); });
    req.on('end', () => res(Buffer.concat(parts))); req.on('error', rej);
  });
}

function json(res, status, obj) {
  res.writeHead(status, { 'Content-Type': 'application/json', 'Cache-Control': 'no-store' });
  res.end(JSON.stringify(obj));
}

async function api(req, res, path, who) {
  if (path === '/mock/driver' && req.method === 'POST') { driver = (await body(req)).toString().trim() || null; return json(res, 200, { ok: true, driver }); }
  if (!cardMode) return json(res, 403, { ok: false, error: 'read-only card (start with --card)' });
  if (req.method !== 'POST' && req.method !== 'PUT') return json(res, 405, { ok: false, error: 'method' });
  if (driver && who !== driver) return json(res, 409, { ok: false, error: 'another page drives the unit' });
  if (owner && owner !== who && Date.now() - ownerAt < OWNER_IDLE_MS) return json(res, 409, { ok: false, error: 'another update is running' });
  const staged = existsSync(join(UPD, 'PA.VER'));
  if (path === '/api/update/begin' && req.method === 'POST') {
    const b = await body(req);
    const [v, e] = parseVer(b);
    if (!v) return json(res, 400, { ok: false, error: e });
    rmSync(UPD, { recursive: true, force: true });
    mkdirSync(UPD);
    writeFileSync(join(UPD, 'PA.VER'), b);
    owner = who; ownerAt = Date.now();
    log(`begin ${v.version}, ${v.files.length} files`);
    return json(res, 200, { ok: true });
  }
  if (path.startsWith('/api/update/file/') && req.method === 'PUT') {
    if (!staged || existsSync(FLAG)) return json(res, 400, { ok: false, error: 'no update begun' });
    const name = decodeURIComponent(path.slice('/api/update/file/'.length)).toUpperCase();
    const [v] = parseVer(readFileSync(join(UPD, 'PA.VER')));
    if (!IS83.test(name) || !v.files.some(f => f.file === name)) return json(res, 400, { ok: false, error: `${name} is not in the new PA.VER` });
    const b = await body(req);
    writeFileSync(join(UPD, name), b);
    ownerAt = Date.now();
    return json(res, 200, { ok: true, sha256: sha(b), size: b.length });
  }
  if (path === '/api/update/commit' && req.method === 'POST') {
    if (!staged) return json(res, 400, { ok: false, error: 'no update begun' });
    const [v] = parseVer(readFileSync(join(UPD, 'PA.VER')));
    for (const f of v.files) {
      const p = join(UPD, f.file);
      if (!existsSync(p)) return json(res, 400, { ok: false, error: `${f.file} missing` });
      const b = readFileSync(p);
      if (b.length !== f.bytes) return json(res, 400, { ok: false, error: `${f.file} size ${b.length}, PA.VER ${f.bytes}` });
      if (sha(b) !== f.sha256) return json(res, 400, { ok: false, error: `${f.file} sha256 mismatch` });
    }
    writeFileSync(FLAG, v.version);
    const cut = Number(req.headers['x-mock-cut'] ?? Infinity);
    swap(cut);
    owner = null;
    log(`commit ${v.version}`);
    return json(res, 200, { ok: true });
  }
  if (path === '/api/update/abort' && req.method === 'POST') {
    rmSync(UPD, { recursive: true, force: true });
    owner = null;
    log('abort');
    return json(res, 200, { ok: true });
  }
  if (path.startsWith('/api/file/') && req.method === 'PUT') {
    const name = decodeURIComponent(path.slice('/api/file/'.length)).toUpperCase();
    if (!IS83.test(name) || !name.endsWith('.PAV')) return json(res, 400, { ok: false, error: 'only .PAV' });
    if (staged) return json(res, 409, { ok: false, error: 'an update is staged' });
    const b = await body(req);
    writeFileSync(join(dir, name), b);
    return json(res, 200, { ok: true, sha256: sha(b), size: b.length });
  }
  return json(res, 404, { ok: false, error: 'no such endpoint' });
}

createServer(async (req, res) => {
  try {
    if (argv.includes('--demo') && req.url === '/') { res.writeHead(302, { Location: '/?demo', 'Cache-Control': 'no-store' }); res.end(); return; }
    const path = decodeURIComponent(req.url.split('?')[0]);
    const who = String(req.headers['x-mock-client'] ?? req.socket.remoteAddress);
    if (path.startsWith('/api/') || path.startsWith('/mock/')) return await api(req, res, path, who);
    if (req.method !== 'GET' && req.method !== 'HEAD') { res.writeHead(405); res.end(); return; }
    const want = (path.replace(/^\/+/, '') || 'INDEX.HTM').toUpperCase();
    const name = IS83.test(want) && want !== 'COMMIT.FLG' ? readdirSync(dir).find(f => f.toUpperCase() === want && statSync(join(dir, f)).isFile()) : null;
    if (!name) { res.writeHead(404); res.end(); log(`404 ${want}`); return; }
    const ext = name.split('.').pop().toUpperCase();
    const b = readFileSync(join(dir, name));
    res.writeHead(200, { 'Content-Type': TYPES[ext] ?? 'application/octet-stream', 'Content-Length': b.length,
      'Cache-Control': ext === 'HTM' || ext === 'VER' ? 'no-cache' : 'max-age=31536000' });
    res.end(req.method === 'HEAD' ? undefined : b);
  } catch (e) {
    json(res, 500, { ok: false, error: String(e.message ?? e) });
  }
}).listen(port, '127.0.0.1', () => log(`${cardMode ? 'mock unit, card' : 'SD card'} ${dir} on http://127.0.0.1:${port}/ pid ${process.pid}`));
