// Desktop update end to end, headless (no window is shown: PA_UPDATE_AUTOTEST): version N installed by its NSIS
// setup, version N+1 released as a signed patch on a local update server, the installed app checks, downloads,
// verifies, patches itself, starts again as N+1 and puts its web app on the mock unit. Also: a bad latest.json
// signature is refused, a patch signed by another key is refused with nothing changed, a patch cut halfway is put
// back at the next start. Every case prints PASS or FAIL as it finishes. The test install is removed at the end.
//   node scripts/test/desktop-update.mjs [--pkg D:/pio-build/PowerAnalyzer-app/pkg] [--n 0.1.0] [--n1 0.1.1]
// Needs: scripts/package.mjs run for both versions (setup-<V>, tree-<V> in --pkg), pa-patch and pa-unit release builds.
import { spawn, spawnSync } from 'node:child_process';
import { createServer } from 'node:http';
import { readFileSync, writeFileSync, rmSync, mkdirSync, existsSync, copyFileSync, cpSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = join(dirname(fileURLToPath(import.meta.url)), '../..');
const argv = process.argv.slice(2);
const opt = (n, d) => { const i = argv.indexOf(n); return i >= 0 ? argv[i + 1] : d; };
const PKG = opt('--pkg', 'D:/pio-build/PowerAnalyzer-app/pkg'), N = opt('--n', '0.1.0'), N1 = opt('--n1', '0.1.1');
const W = 'D:/pio-build/PowerAnalyzer-app/upd/desk';
const INSTALL = join(W, 'install').replace(/\//g, '\\');
const SITE = join(W, 'site'), SITE_PORT = 5323, SITE_URL = `http://127.0.0.1:${SITE_PORT}/u`, UNIT = '127.0.0.1:5322';
const REL = 'D:/pio-build/PowerAnalyzer-app/target/release';
const KEY = 'D:/pio-build/PowerAnalyzer-app/keys/dev-signing.key';
let fails = 0;
const result = (name, ok, detail = '') => { if (!ok) fails++; console.log(`${ok ? 'PASS' : 'FAIL'} ${name}${detail ? ': ' + detail : ''}`); };
const exe = () => join(INSTALL, 'poweranalyzer.exe');
const version = () => spawnSync(exe(), ['--version'], { encoding: 'utf8', windowsHide: true, timeout: 15000 }).stdout.trim();
const webappVer = () => { try { return JSON.parse(readFileSync(join(INSTALL, 'webapp/PA.VER'), 'utf8')).version; } catch { return 'none'; } };

// the update server: static files from SITE under /u
const site = createServer((req, res) => {
  const p = join(SITE, decodeURIComponent(req.url.split('?')[0]).replace(/^\/u\/?/, ''));
  if (!p.startsWith(SITE) || !existsSync(p)) { res.writeHead(404); res.end(); return; }
  const b = readFileSync(p);
  res.writeHead(200, { 'Content-Length': b.length }); res.end(b);
});

/** Run the installed app unattended; resolves with the autotest log when the run (and any restart) is over. */
async function autotest(tag, withUnit, waitFor) {
  const log = join(W, `autotest-${tag}.log`);
  rmSync(log, { force: true });
  const env = { ...process.env, PA_UPDATE_AUTOTEST: log, PA_UPDATE_SITE: SITE_URL, PA_CONFIG_DIR: join(W, 'config') };
  if (withUnit) env.PA_UPDATE_AUTOTEST_UNIT = UNIT;
  const p = spawn(exe(), [], { env, windowsHide: true, stdio: 'ignore' });
  const t0 = Date.now();
  // the first process exits; a restarted one writes "restarted as" and exits too
  for (;;) {
    await new Promise(r => setTimeout(r, 500));
    const text = existsSync(log) ? readFileSync(log, 'utf8') : '';
    if (waitFor.test(text) || (p.exitCode !== null && !/installed/.test(text))) { await new Promise(r => setTimeout(r, 1500)); break; }
    if (Date.now() - t0 > 120000) { try { process.kill(p.pid); } catch { /* gone */ } console.log(`  ${tag}: timeout, killed pid ${p.pid}`); break; }
  }
  const text = existsSync(log) ? readFileSync(log, 'utf8') : '(no log)';
  for (const l of text.trim().split('\n')) console.log(`  ${tag}: ${l}`);
  return text;
}

let mock;
try {
  for (const f of [`setup-${N}/PowerAnalyzer-${N}-Windows-Setup.exe`, `setup-${N1}/PowerAnalyzer-${N1}-Windows-Setup.exe`, `tree-${N}`, `tree-${N1}`]) {
    if (!existsSync(join(PKG, f))) throw new Error(`missing ${join(PKG, f)}: run scripts/package.mjs first`);
  }
  rmSync(W, { recursive: true, force: true }); mkdirSync(W, { recursive: true });
  await new Promise(r => site.listen(SITE_PORT, '127.0.0.1', r));

  // install N with its setup, silently, into the test folder
  const st = spawnSync(join(PKG, `setup-${N}/PowerAnalyzer-${N}-Windows-Setup.exe`), ['/S', `/D=${INSTALL}`], { windowsHide: true, timeout: 180000 });
  result(`setup ${N} installs`, st.status === 0 && version() === `poweranalyzer ${N}`, `exit ${st.status}, ${version()}, web app ${webappVer()}`);
  result('the install holds the web app', webappVer() === JSON.parse(readFileSync(join(PKG, `tree-${N}/webapp/PA.VER`), 'utf8')).version);

  // the release N+1 on the local server
  const rel = (key, site) => spawnSync(process.execPath, [join(root, 'scripts/release.mjs'), '--base', join(PKG, `tree-${N}`), '--new', join(PKG, `tree-${N1}`),
    '--version', N1, '--from', N, '--setup', join(PKG, `setup-${N1}/PowerAnalyzer-${N1}-Windows-Setup.exe`), '--key', key, '--site', site, '--url', SITE_URL,
    '--notes', 'Update test.', '--pa-patch', join(REL, 'pa-patch.exe')], { encoding: 'utf8', windowsHide: true, timeout: 300000 });
  let r = rel(KEY, SITE);
  result('release files made', r.status === 0, (r.stdout + r.stderr).trim().split('\n').slice(-2).join(' / '));

  // 1. a bad latest.json signature: nothing is offered
  const sigFile = join(SITE, 'latest.json.sig'), goodSig = readFileSync(sigFile, 'utf8');
  writeFileSync(sigFile, (goodSig[0] === '0' ? '1' : '0') + goodSig.slice(1));
  let t = await autotest('badsig', false, /check ok=/);
  result('bad latest.json signature refused', /check ok=false/.test(t) && /signature/.test(t) && version() === `poweranalyzer ${N}`);
  writeFileSync(sigFile, goodSig);

  // 2. a patch signed by another key (latest.json itself good): refused at install, nothing changed
  const other = join(W, 'other.key'); rmSync(other, { force: true });
  spawnSync(join(REL, 'pa-patch.exe'), ['keygen', other], { windowsHide: true });
  const site2 = join(W, 'site-otherkey');
  r = rel(KEY, site2);
  const patchName = `PowerAnalyzer-${N1}-Windows-Patch.exe`;
  // swap in a patch made with the other key, and list it (size, sha256) in a latest.json signed by the release key
  spawnSync(join(REL, 'pa-patch.exe'), ['make', '--base', join(PKG, `tree-${N}`), '--new', join(PKG, `tree-${N1}`), '--version', N1, '--from', N, '--platform', 'windows-x64',
    '--commit', 'x', '--date', 'x', '--key', other, '--runner', join(REL, 'pa-patch.exe'), '--out', join(site2, N1, patchName)], { windowsHide: true });
  const L = JSON.parse(readFileSync(join(site2, 'latest.json'), 'utf8'));
  const { createHash } = await import('node:crypto');
  const pb = readFileSync(join(site2, N1, patchName));
  L.packages[0].size = pb.length; L.packages[0].sha256 = createHash('sha256').update(pb).digest('hex');
  writeFileSync(join(site2, 'latest.json'), JSON.stringify(L, null, 1));
  writeFileSync(join(site2, 'latest.json.sig'), spawnSync(join(REL, 'pa-patch.exe'), ['sign', '--key', KEY, join(site2, 'latest.json')], { encoding: 'utf8', windowsHide: true }).stdout.trim());
  const keep = join(W, 'site-good'); cpSync(SITE, keep, { recursive: true }); rmSync(SITE, { recursive: true }); cpSync(site2, SITE, { recursive: true });
  t = await autotest('otherkey', false, /failed|installed/);
  result('patch signed by another key refused, nothing changed', /failed .*signature/.test(t) && version() === `poweranalyzer ${N}` && webappVer() !== JSON.parse(readFileSync(join(PKG, `tree-${N1}/webapp/PA.VER`), 'utf8')).version);
  rmSync(SITE, { recursive: true }); cpSync(keep, SITE, { recursive: true });

  // 3. a patch cut halfway (the process dies after one file), put back at the next start of the app
  const cut = spawnSync(join(SITE, N1, patchName), ['--dir', INSTALL, '--yes'], { env: { ...process.env, PA_PATCH_TEST_EXIT_AT: '1' }, encoding: 'utf8', windowsHide: true, timeout: 60000 });
  result('patch cut halfway', cut.status === 99 && existsSync(join(INSTALL, '.pa-update/journal.json')), `exit ${cut.status}`);
  writeFileSync(sigFile, '00'); // no update offered in this run: only the start's recovery is tested
  t = await autotest('recover', false, /check ok=/);
  writeFileSync(sigFile, goodSig);
  result('the next start put everything back', /rolled_back=Some\("?0\.1\.1"?\)|rolled_back=Some/.test(t) && version() === `poweranalyzer ${N}` && !existsSync(join(INSTALL, '.pa-update/journal.json')), version());

  // 4. the real update: check, download, verify, apply, restart as N+1, web app onto the unit
  mock = spawn(process.execPath, [join(root, 'scripts/serve-sd.mjs'), '--card', 'D:/pio-build/PowerAnalyzer-app/card-sim', '--from', join(PKG, `tree-${N}/webapp`), '--fresh', '--port', '5322'],
    { windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'] });
  mock.stdout.on('data', d => process.stdout.write(`  mock: ${d}`));
  await new Promise(r => setTimeout(r, 800));
  t = await autotest('update', true, /webapp push|failed/);
  // wait a little more for the push line after the restart
  for (let i = 0; i < 40 && !/webapp push/.test(t); i++) { await new Promise(r => setTimeout(r, 500)); t = readFileSync(join(W, 'autotest-update.log'), 'utf8'); }
  result('check finds N+1', new RegExp(`check ok=true latest=${N1.replace(/\./g, '\\.')}`).test(t));
  result('downloaded, verified, patched', /installed .*Updated to/.test(t));
  result(`restarted as ${N1}`, new RegExp(`restarted as ${N1.replace(/\./g, '\\.')}`).test(t) && version() === `poweranalyzer ${N1}`, version());
  const wN1 = JSON.parse(readFileSync(join(PKG, `tree-${N1}/webapp/PA.VER`), 'utf8')).version;
  result('the install now holds the new web app', webappVer() === wN1, webappVer());
  const card = JSON.parse(readFileSync('D:/pio-build/PowerAnalyzer-app/card-sim/PA.VER', 'utf8')).version;
  result('the app put the new web app on the unit', /webapp pushed/.test(t) && card === wN1, `card ${card}`);
} catch (e) {
  result('test ran', false, String(e?.stack ?? e));
} finally {
  if (mock) { mock.kill(); }
  site.close();
  const un = join(INSTALL, 'uninstall.exe');
  if (existsSync(un)) {
    const u = spawnSync(un, ['/S'], { windowsHide: true, timeout: 120000 });
    console.log(`  uninstall: exit ${u.status}`);
    // Tauri's NSIS uninstaller keeps HKCU\Software\PowerAnalyzer\PowerAnalyzer (the install folder) and an empty
    // HKCU\Software\Classes\.pacap with its "_backup" value (seen 12-21). Listed here, then removed only when they
    // point at this test's install.
    const ps = c => spawnSync('powershell.exe', ['-NoProfile', '-NonInteractive', '-Command', c], { encoding: 'utf8', windowsHide: true, timeout: 20000 }).stdout.trim();
    const left = ps(`$o=@(); $k='HKCU:\\Software\\PowerAnalyzer\\PowerAnalyzer'; if (Test-Path $k) { $o += "$k = " + (Get-ItemProperty $k).'(default)' }; $e='HKCU:\\Software\\Classes\\.pacap'; if (Test-Path $e) { $o += "$e " + ((Get-ItemProperty $e).PSObject.Properties.Name -join ',') }; $o -join ' | '`);
    console.log(`  uninstall leaves: ${left || 'nothing'}`);
    ps(`$k='HKCU:\\Software\\PowerAnalyzer\\PowerAnalyzer'; if ((Test-Path $k) -and (Get-ItemProperty $k).'(default)' -eq '${INSTALL}') { Remove-Item $k -Confirm:$false; Remove-Item 'HKCU:\\Software\\PowerAnalyzer' -Confirm:$false }; $e='HKCU:\\Software\\Classes\\.pacap'; if ((Test-Path $e) -and -not (Get-ItemProperty $e).'(default)') { Remove-Item $e -Confirm:$false }`);
  }
}
console.log(fails ? `${fails} FAILED` : 'ALL PASS');
process.exit(fails ? 1 : 0);
