// Desktop build: the UI, then the release exe with the UI embedded (feature custom-protocol), then a check that
// the exe really holds the UI. Without the feature the exe is a dev build: it opens the dev server address or a
// folder listing instead of the app (12-21).
// Usage: node scripts/desktop.mjs
import { spawnSync } from 'node:child_process';
import { readFileSync, readdirSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = join(dirname(fileURLToPath(import.meta.url)), '..');
// PA_UI_BUILD: another UI mirror (a parallel agent); the exe then embeds that mirror's dist (TAURI_CONFIG).
const UI = process.env.PA_UI_BUILD || 'D:/pio-build/PowerAnalyzer-app/ui';
const DIST = `${UI}/dist`;
// The exe just built: where cargo puts it, CARGO_TARGET_DIR (from src-tauri) or the folder of .cargo/config.toml.
const EXE = join(resolve(root, 'src-tauri', process.env.CARGO_TARGET_DIR || 'D:/pio-build/PowerAnalyzer-app/target'), 'release/poweranalyzer.exe');

function run(cmd, args, cwd, env = {}) {
  const r = spawnSync(cmd, args, { cwd, stdio: 'inherit', shell: true, windowsHide: true, env: { ...process.env, ...env } });
  if (r.status !== 0) { console.error(`desktop: ${cmd} failed`); process.exit(1); }
}

run('node', ['scripts/ui.mjs', 'build'], root);
const cfg = process.env.PA_UI_BUILD ? { TAURI_CONFIG: JSON.stringify({ build: { frontendDist: '\\\\?\\' + DIST.replace(/\//g, '\\') } }), PA_UI_DIST: DIST } : {};
run('cargo', ['build', '--release', '--features', 'custom-protocol', '-j', '4'], join(root, 'src-tauri'), cfg);

const js = readdirSync(join(DIST, 'assets')).find(f => /^index-.*\.js$/.test(f));
const exe = readFileSync(EXE).toString('latin1');
if (!js || !exe.includes(js)) {
  console.error(`desktop: FAIL, the exe does not hold the UI (${js ?? 'no index js'} not inside). Not a release build.`);
  process.exit(1);
}
console.log(`desktop: PASS, UI embedded (${js}), ${EXE}`);
