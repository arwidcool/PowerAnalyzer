// A release of the web app on GitHub: node scripts/release-web.mjs <built card folder> <git repo> <notes file>
// The page on the unit may not read files attached to a release, so the built files go into the repository as one commit of
// their own, tagged `webapp-v<version>` (ui/src/update/github.ts). Then the release v<version>, with the same files as a zip.
import { execFileSync } from 'node:child_process';
import { readFileSync, readdirSync, rmSync } from 'node:fs';
import { createHash } from 'node:crypto';
import { join, resolve } from 'node:path';
import { tmpdir } from 'node:os';

const [dir, repo, notes] = process.argv.slice(2).map(p => resolve(p));
const NAME = 'arwidcool/PowerAnalyzer', ver = JSON.parse(readFileSync(join(dir, 'PA.VER'), 'utf8')), tag = `v${ver.version}`, web = `webapp-${tag}`;
const names = readdirSync(dir).sort(), want = ['PA.VER', ...ver.files.map(f => f.file)].sort();
if (JSON.stringify(names) !== JSON.stringify(want)) throw new Error('The folder and PA.VER do not name the same files.');
for (const f of ver.files) if (createHash('sha256').update(readFileSync(join(dir, f.file))).digest('hex') !== f.sha256) throw new Error(`${f.file} does not match PA.VER.`);
const index = join(tmpdir(), `pa-web-index-${process.pid}`);
const run = (cmd, args, env = {}, input) => execFileSync(cmd, args, { cwd: repo, input, env: { ...process.env, ...env }, windowsHide: true, encoding: 'utf8', stdio: ['pipe', 'pipe', 'inherit'] }).trim();
const git = (...a) => run('git', a, { GIT_INDEX_FILE: index });
if (run('git', ['tag', '-l', tag, web])) throw new Error(`${tag} is there already. Raise the version in ui/package.json.`);
try {
  for (const n of names) git('update-index', '--add', '--cacheinfo', `100644,${git('hash-object', '-w', '--no-filters', join(dir, n))},${n}`);
  const c = git('commit-tree', git('write-tree'), '-m', `Web app ${ver.version}, built ${ver.built}`);
  run('git', ['tag', web, c]); run('git', ['tag', tag, 'HEAD']);
} finally { rmSync(index, { force: true }); }
run('git', ['push', 'origin', `refs/tags/${web}`, `refs/tags/${tag}`]);
const zip = join(tmpdir(), `PowerAnalyzer-webapp-${ver.version}.zip`); rmSync(zip, { force: true });
run('git', ['archive', '--format=zip', '-o', zip, web]);
console.log(run('gh', ['release', 'create', tag, zip, '-R', NAME, '--title', `PowerAnalyzer ${ver.version}`, '--notes-file', notes, '--verify-tag']));
rmSync(zip, { force: true });
