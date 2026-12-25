// Release files for the update server, BetterSPICE style: the signed patch (pa-patch in front, so it also runs by
// itself), the setup, and latest.json with its signature. Upload the folder <site> as it is to the server folder
// (pa-update `net::SITE`).
//   node scripts/release.mjs --base <tree-old> --new <tree-new> --version V --from V0 --setup <setup.exe>
//        --key <private key file> --site <folder> --url <server folder URL> [--notes "..."] [--pa-patch <exe>]
// Writes <site>/<V>/PowerAnalyzer-<V>-Windows-Patch.exe, <site>/<V>/PowerAnalyzer-<V>-Windows-Setup.exe,
// <site>/latest.json and <site>/latest.json.sig.
import { spawnSync } from 'node:child_process';
import { readFileSync, writeFileSync, mkdirSync, copyFileSync, statSync } from 'node:fs';
import { join } from 'node:path';
import { createHash } from 'node:crypto';

const argv = process.argv.slice(2);
const opt = (n, d) => { const i = argv.indexOf(n); return i >= 0 ? argv[i + 1] : d; };
const need = n => { const v = opt(n); if (!v) { console.error(`release: ${n} is missing`); process.exit(2); } return v; };
const [BASE, NEW, V, FROM, SETUP, KEY, SITE, URL] = ['--base', '--new', '--version', '--from', '--setup', '--key', '--site', '--url'].map(need);
const PAPATCH = opt('--pa-patch', 'D:/pio-build/PowerAnalyzer-app/target/release/pa-patch.exe');
const notes = opt('--notes', '');
const sha = p => createHash('sha256').update(readFileSync(p)).digest('hex');

function run(args) {
  const r = spawnSync(PAPATCH, args, { encoding: 'utf8', windowsHide: true, timeout: 300000, stdio: ['ignore', 'pipe', 'pipe'] });
  process.stdout.write(r.stdout); process.stderr.write(r.stderr);
  if (r.status !== 0) { console.error(`release: FAIL pa-patch ${args[0]}`); process.exit(1); }
  return r.stdout;
}

const dir = join(SITE, V);
mkdirSync(dir, { recursive: true });
const patchName = `PowerAnalyzer-${V}-Windows-Patch.exe`, setupName = `PowerAnalyzer-${V}-Windows-Setup.exe`;
const date = new Date().toISOString().slice(0, 10);
run(['make', '--base', BASE, '--new', NEW, '--version', V, '--from', FROM, '--platform', 'windows-x64', '--commit', 'local',
  '--date', date, '--notes', notes, '--key', KEY, '--runner', PAPATCH, '--out', join(dir, patchName)]);
copyFileSync(SETUP, join(dir, setupName));
const webapp = JSON.parse(readFileSync(join(NEW, 'webapp/PA.VER'), 'utf8')).version;
const pkg = (asset, kind, min_from) => ({ asset, platform: 'windows-x64', kind, min_from, size: statSync(join(dir, asset)).size, sha256: sha(join(dir, asset)) });
const latest = { format: 1, app: 'poweranalyzer', version: V, commit: 'local', date, notes, webapp,
  download_base: `${URL.replace(/\/$/, '')}/${V}`, packages: [pkg(patchName, 'patch', FROM), pkg(setupName, 'setup', '')] };
writeFileSync(join(SITE, 'latest.json'), JSON.stringify(latest, null, 1));
const sig = run(['sign', '--key', KEY, join(SITE, 'latest.json')]).trim();
writeFileSync(join(SITE, 'latest.json.sig'), sig);
console.log(`release: ${V} (web app ${webapp}) in ${SITE}`);
