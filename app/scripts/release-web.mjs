// A release on GitHub: the web app, the unit's firmware, or both. The page offers it to every unit (ui/src/update/release.ts).
//   node scripts/release-web.mjs <built card folder or -> <git repo> <notes file> [--fw <file.pafw>] [--version x.y.z] [--dry <folder>]
//   -          no web app in this release
//   --fw       the update file made by firmware/main-h417/tools/fw_file.py: main board, front panel, loader, or some of them
//   --version  the release's version. Default: the web app's. Needed without one
//   --dry      only write what would be published into this folder. No git, no GitHub
// The page on the unit may not read files attached to a release, so the built files go into the repository as one commit of
// their own, tagged `webapp-v<version>`: the web app's files with PA.VER, FW.PAF, and RELEASE.VER, the list of both with
// versions, sizes and SHA-256. Then the release v<version>, with the same files as a zip. A page before 12-26 reads PA.VER only
// and wants the release's version in it: give a release with a web app the web app's version.
import { execFileSync } from 'node:child_process';
import { mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { createHash } from 'node:crypto';
import { join, resolve } from 'node:path';
import { tmpdir } from 'node:os';
import { partOf, readPafw } from '../ui/src/update/pafw.ts';
import { parseManifest } from '../ui/src/update/manifest.ts';

const argv = process.argv.slice(2), opt = n => { const i = argv.indexOf(n); return i < 0 ? null : argv.splice(i, 2)[1]; };
const fwPath = opt('--fw'), wanted = opt('--version'), dry = opt('--dry');
const [dirArg, repoArg, notes] = argv, dir = dirArg === '-' ? null : resolve(dirArg), repo = resolve(repoArg);
const NAME = 'arwidcool/PowerAnalyzer', sha = b => createHash('sha256').update(b).digest('hex'), item = (version, b) => ({ version, bytes: b.length, sha256: sha(b) });
const files = new Map();
const man = { app: 'PowerAnalyzerRelease', format: 1, version: '' };
let built = '';
if (dir) {
  const text = readFileSync(join(dir, 'PA.VER')), ver = JSON.parse(text.toString('utf8'));
  const names = readdirSync(dir).sort(), want = ['PA.VER', ...ver.files.map(f => f.file)].sort();
  if (JSON.stringify(names) !== JSON.stringify(want)) throw new Error('The folder and PA.VER do not name the same files.');
  for (const n of names) files.set(n, readFileSync(join(dir, n)));
  for (const f of ver.files) if (sha(files.get(f.file)) !== f.sha256) throw new Error(`${f.file} does not match PA.VER.`);
  man.page = item(ver.version, text); man.version = ver.version; built = ver.built ?? '';
}
if (fwPath) {
  const b = readFileSync(fwPath), f = await readPafw(b.buffer.slice(b.byteOffset, b.byteOffset + b.length));
  man.firmware = { ...item(f.version, b), board: 'SMU-MAIN-V1', file: 'FW.PAF' };
  for (const k of ['main', 'panel', 'loader']) {
    const p = partOf(f, k); if (!p) continue;
    if (/dirty|nogit|unknown/.test(p.version)) throw new Error(`${k} ${p.version}: build it from a commit with nothing changed.`);
    man.firmware[k] = item(p.version, b.subarray(p.off, p.off + p.bytes));
  }
  files.set('FW.PAF', b);
}
if (wanted) man.version = wanted;
if (!files.size) throw new Error('Nothing to release.');
if (!/^\d+\.\d+\.\d+$/.test(man.version)) throw new Error('--version x.y.z needed.');
if (man.page && man.page.version !== man.version) throw new Error(`The web app is ${man.page.version}: pages before 12-26 would refuse the release ${man.version}.`);
files.set('RELEASE.VER', Buffer.from(`${JSON.stringify(parseManifest(man), null, 1)}\n`));
const tag = `v${man.version}`, web = `webapp-${tag}`;
if (dry) {
  mkdirSync(join(dry, web), { recursive: true });
  for (const [n, b] of files) writeFileSync(join(dry, web, n), b);
  writeFileSync(join(dry, 'latest.json'), JSON.stringify({ tag_name: tag, body: readFileSync(notes, 'utf8') }));
  console.log(`${files.size} files in ${join(dry, web)}. Nothing published.`);
  process.exit(0);
}
const index = join(tmpdir(), `pa-web-index-${process.pid}`);
const run = (cmd, args, env = {}, input) => execFileSync(cmd, args, { cwd: repo, input, env: { ...process.env, ...env }, windowsHide: true, encoding: 'utf8', stdio: ['pipe', 'pipe', 'inherit'] }).trim();
const git = (...a) => run('git', a, { GIT_INDEX_FILE: index });
if (run('git', ['tag', '-l', tag, web])) throw new Error(`${tag} is there already. Raise the version.`);
const work = join(tmpdir(), `pa-web-files-${process.pid}`); mkdirSync(work);
try {
  for (const [n, b] of files) { writeFileSync(join(work, n), b); git('update-index', '--add', '--cacheinfo', `100644,${git('hash-object', '-w', '--no-filters', join(work, n))},${n}`); }
  const c = git('commit-tree', git('write-tree'), '-m', [man.page && `Web app ${man.page.version}, built ${built}`, man.firmware && `Firmware ${man.firmware.version}`].filter(Boolean).join('. '));
  run('git', ['tag', web, c]); run('git', ['tag', tag, 'HEAD']);
} finally { rmSync(index, { force: true }); rmSync(work, { recursive: true, force: true }); }
run('git', ['push', 'origin', `refs/tags/${web}`, `refs/tags/${tag}`]);
const zip = join(tmpdir(), `PowerAnalyzer-${man.version}.zip`); rmSync(zip, { force: true });
run('git', ['archive', '--format=zip', '-o', zip, web]);
console.log(run('gh', ['release', 'create', tag, zip, '-R', NAME, '--title', `PowerAnalyzer ${man.version}`, '--notes-file', resolve(notes), '--verify-tag']));
rmSync(zip, { force: true });
// The page reads this file instead of asking GitHub, which allows 60 questions an hour. Last, so it names only what is there.
writeFileSync(join(repo, 'app/latest.json'), `${JSON.stringify({ tag_name: tag, body: readFileSync(notes, 'utf8') }, null, 1)}\n`);
run('git', ['add', 'app/latest.json']);
run('git', ['commit', '-q', '-m', `Newest release: ${tag}`, '--', 'app/latest.json']);
run('git', ['push', 'origin', 'HEAD:main']);
