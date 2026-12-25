// Web app update end to end against the mock unit (scripts/serve-sd.mjs --card), the contract in docs/DEVICE-WEB.md
// "Updating the web app on the card". Every case prints PASS or FAIL as it finishes; exit 1 on any FAIL.
//   node scripts/test/webapp-update.mjs <old card image> <new card image> [pa-unit.exe]
// Cases: begin, files, commit; a wrong sha256 is refused and nothing changes; an abort leaves the old files; a PA.VER
// without INDEX.HTM is refused at begin; a
// commit cut halfway is finished at the next start ("boot"); another client gets 409; the desktop's Rust client
// (pa-unit push) does the whole update.
import { spawn, spawnSync } from 'node:child_process';
import { readFileSync, readdirSync, existsSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createHash } from 'node:crypto';

const root = join(dirname(fileURLToPath(import.meta.url)), '../..');
const [OLD, NEW, PAUNIT] = process.argv.slice(2);
if (!OLD || !NEW) { console.error('webapp-update <old card> <new card> [pa-unit.exe]'); process.exit(2); }
const CARD = 'D:/pio-build/PowerAnalyzer-app/card-sim';
const PORT = 5322, BASE = `http://127.0.0.1:${PORT}`;
const sha = b => createHash('sha256').update(b).digest('hex');
let fails = 0;
const result = (name, ok, detail = '') => { if (!ok) fails++; console.log(`${ok ? 'PASS' : 'FAIL'} ${name}${detail ? ': ' + detail : ''}`); };

let mock = null;
async function startMock(fresh) {
  const args = [join(root, 'scripts/serve-sd.mjs'), '--card', CARD, '--from', OLD, '--port', String(PORT)];
  if (fresh) args.push('--fresh');
  mock = spawn(process.execPath, args, { windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'] });
  mock.stdout.on('data', d => process.stdout.write(`  mock: ${d}`));
  mock.stderr.on('data', d => process.stdout.write(`  mock err: ${d}`));
  mock.exited = new Promise(r => mock.on('exit', c => r(c)));
  for (let i = 0; i < 50; i++) {
    try { await fetch(`${BASE}/PA.VER`); return; } catch { await new Promise(r => setTimeout(r, 100)); }
  }
  throw new Error('mock did not start');
}
async function stopMock() { if (mock && mock.exitCode === null) { mock.kill(); await mock.exited; } mock = null; }

const ver = dir => JSON.parse(readFileSync(join(dir, 'PA.VER'), 'utf8'));
/** True when every file the card serves is the one in `dir` (PA.VER included). */
async function serves(dir) {
  const v = ver(dir);
  for (const n of ['PA.VER', ...v.files.map(f => f.file)]) {
    const r = await fetch(`${BASE}/${n.toLowerCase()}?v=x`);
    if (r.status !== 200) return `${n}: HTTP ${r.status}`;
    const b = Buffer.from(await r.arrayBuffer());
    if (sha(b) !== sha(readFileSync(join(dir, n)))) return `${n} differs`;
  }
  return '';
}
const post = (p, body, h = {}) => fetch(BASE + p, { method: 'POST', body, headers: h });
const put = (n, body, h = {}) => fetch(`${BASE}/api/update/file/${n}`, { method: 'PUT', body, headers: h });

async function upload(dir, { cutAt, badFile, abortAfter, who } = {}) {
  const h = who ? { 'X-Mock-Client': who } : {};
  const v = ver(dir);
  let r = await post('/api/update/begin', readFileSync(join(dir, 'PA.VER')), h);
  if (r.status !== 200) return { step: 'begin', status: r.status, body: await r.json() };
  let i = 0;
  for (const f of v.files) {
    let b = readFileSync(join(dir, f.file));
    if (badFile === f.file) { b = Buffer.from(b); b[0] ^= 0xff; }
    r = await put(f.file, b, h);
    const j = await r.json();
    if (r.status !== 200) return { step: f.file, status: r.status, body: j };
    if (badFile !== f.file && (j.sha256 !== f.sha256 || j.size !== f.bytes)) return { step: f.file, status: 0, body: j };
    if (abortAfter !== undefined && ++i >= abortAfter) {
      r = await post('/api/update/abort', undefined, h);
      return { step: 'abort', status: r.status, body: await r.json() };
    }
  }
  try {
    r = await post('/api/update/commit', undefined, cutAt ? { ...h, 'X-Mock-Cut': String(cutAt) } : h);
  } catch (e) {
    return { step: 'commit', status: 0, body: { error: `no answer (${e.cause?.code ?? e.message})` } };
  }
  let body = null;
  try { body = await r.json(); } catch { /* the mock died on purpose */ }
  return { step: 'commit', status: r.status, body };
}

try {
  const vo = ver(OLD).version, vn = ver(NEW).version;
  console.log(`old ${vo} (${OLD}), new ${vn} (${NEW}), card ${CARD}`);

  await startMock(true);
  result('card serves the old web app', (await serves(OLD)) === '');
  const types = {};
  for (const n of ['INDEX.HTM', 'ENGINE.WSM', 'APP.JS', 'PA.VER']) {
    const r = await fetch(`${BASE}/${n}`); types[n] = [r.headers.get('content-type'), r.headers.get('cache-control')];
  }
  result('types and cache', types['ENGINE.WSM'][0] === 'application/wasm' && types['INDEX.HTM'][1] === 'no-cache' && types['PA.VER'][1] === 'no-cache', JSON.stringify(types));

  // 1. wrong sha256: commit refuses, nothing changes
  let u = await upload(NEW, { badFile: 'APP.JS' });
  result('wrong sha256 is refused at commit', u.step === 'commit' && u.status === 400 && /APP\.JS/.test(u.body?.error ?? ''), JSON.stringify(u.body));
  await post('/api/update/abort');
  result('after the refusal the old web app stays', (await serves(OLD)) === '');

  // 2. abort halfway: old files stay, staging gone
  u = await upload(NEW, { abortAfter: 3 });
  result('abort answers ok', u.step === 'abort' && u.body?.ok === true);
  result('after the abort the old web app stays', (await serves(OLD)) === '' && !existsSync(join(CARD, 'UPD')));

  // 2b. a PA.VER without INDEX.HTM: begin refuses it with the reason, nothing staged
  {
    const v = ver(NEW);
    v.files = v.files.filter(f => f.file !== 'INDEX.HTM');
    const r = await post('/api/update/begin', JSON.stringify(v));
    const b = await r.json();
    result('begin refuses a PA.VER without INDEX.HTM', r.status === 400 && /INDEX\.HTM/.test(b?.error ?? ''), JSON.stringify(b));
    result('after the refusal the old web app stays, nothing staged', (await serves(OLD)) === '' && !existsSync(join(CARD, 'UPD')));
  }

  // 3. another client while one drives: 409
  await post('/mock/driver', 'A');
  u = await upload(NEW, { who: 'B' });
  result('a client that does not drive gets 409', u.status === 409, JSON.stringify(u.body));
  await post('/mock/driver', '');

  // 4. the whole update
  u = await upload(NEW);
  result('begin, files, commit', u.step === 'commit' && u.status === 200 && u.body?.ok === true, JSON.stringify(u.body));
  result('card serves the new web app', (await serves(NEW)) === '');
  result('staging folder gone', !existsSync(join(CARD, 'UPD')));

  // 5. a commit cut halfway (power loss), finished at the next start
  await stopMock();
  await startMock(true);
  u = await upload(NEW, { cutAt: 3 });
  const code = await mock.exited;
  result('the mock died mid-swap', code === 99, `exit ${code}`);
  const flag = existsSync(join(CARD, 'UPD/COMMIT.FLG'));
  const mixed = ver(CARD).version === vo && readdirSync(CARD).length > 0;
  result('card is half swapped, COMMIT.FLG kept, PA.VER still old', flag && mixed);
  await startMock(false);
  result('boot finished the swap', (await serves(NEW)) === '' && !existsSync(join(CARD, 'UPD')));

  // 6. the desktop's Rust client against the mock
  if (PAUNIT) {
    await stopMock();
    await startMock(true);
    const r = spawnSync(PAUNIT, ['push', `127.0.0.1:${PORT}`, NEW], { encoding: 'utf8', windowsHide: true, timeout: 60000 });
    result('pa-unit push (desktop client)', r.status === 0 && (await serves(NEW)) === '', (r.stdout + r.stderr).trim().split('\n').pop());
    const r2 = spawnSync(PAUNIT, ['version', `127.0.0.1:${PORT}`], { encoding: 'utf8', windowsHide: true, timeout: 20000 });
    result('pa-unit version reads the new version', r2.stdout.startsWith(vn), r2.stdout.trim());
  }
} catch (e) {
  result('test ran', false, String(e?.stack ?? e));
} finally {
  await stopMock();
}
console.log(fails ? `${fails} FAILED` : 'ALL PASS');
process.exit(fails ? 1 : 0);
