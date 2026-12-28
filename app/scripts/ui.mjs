// Runs the UI toolchain on D:, not on the cloud-synced G: drive (owner rule; G: takes no junctions and would sync
// tens of thousands of node_modules files). ui/ on G: is the source; it is mirrored to D: and npm and Vite run there.
//   node scripts/ui.mjs dev            mirror, keep mirroring changes, Vite dev server on :5340 (PA_UI_PORT, 5330 is the live page)
//   node scripts/ui.mjs build          desktop build (dist/ on D:)
//   node scripts/ui.mjs device         web app for the SD card, packed to D:/pio-build/PowerAnalyzer-app/dist-sd
//   node scripts/ui.mjs typecheck|test
// Env: PA_UNIT=<address> dev server passes /ws on to that unit, open ?unit=localhost:<port>.
// Env: PA_UI_BUILD another mirror folder (parallel agents), PA_SD_OUT another card image folder (device).
import { spawnSync, spawn } from 'node:child_process';
import { readFileSync, existsSync, writeFileSync, watch, mkdirSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createHash } from 'node:crypto';

const root = join(dirname(fileURLToPath(import.meta.url)), '..');
const SRC = join(root, 'ui');
export const BUILD = process.env.PA_UI_BUILD || 'D:/pio-build/PowerAnalyzer-app/ui';
const what = process.argv[2] || 'build';
// npm and npx are .cmd files on Windows and need a shell; their arguments here hold no paths. node runs direct,
// so paths with spaces ("Other computers") stay one argument.
const run = (cmd, args, cwd) => {
  const node = cmd === 'node';
  const r = node ? spawnSync(process.execPath, args, { cwd, stdio: 'inherit', windowsHide: true })
    : spawnSync([cmd, ...args].join(' '), { cwd, stdio: 'inherit', windowsHide: true, shell: true });
  if (r.status !== 0) process.exit(r.status ?? 1);
};

function mirror() {
  mkdirSync(BUILD, { recursive: true });
  // robocopy exit codes below 8 are success.
  const r = spawnSync('robocopy', [SRC, BUILD, '/MIR', '/XD', 'node_modules', 'dist', 'dist-device', '/NFL', '/NDL', '/NJH', '/NJS', '/NP'],
    { stdio: 'inherit', windowsHide: true });
  if ((r.status ?? 16) >= 8) { console.error('ui: mirror failed'); process.exit(1); }
}

function deps() {
  const h = createHash('sha256').update(readFileSync(join(SRC, 'package.json'))).digest('hex');
  const stamp = join(BUILD, 'node_modules/.pa-stamp');
  if (existsSync(stamp) && readFileSync(stamp, 'utf8') === h) return;
  run('npm', ['install', '--no-audit', '--no-fund'], BUILD);
  writeFileSync(stamp, h);
}

run('node', [join(root, 'scripts/ensure-wasm.mjs')], root);
// The guide in the app is made from manual/. A test run and the card image stop when it is older than its text.
if (what === 'test' || what === 'device') run('node', [join(root, 'manual/build.mjs'), 'check'], root);
mirror();
deps();

if (what === 'dev') {
  let t = null;
  watch(SRC, { recursive: true }, (_e, f) => {
    if (!f || f.startsWith('node_modules') || f.startsWith('dist')) return;
    clearTimeout(t);
    t = setTimeout(mirror, 150);
  });
  spawn(`npx vite --port ${process.env.PA_UI_PORT || 5340} --strictPort`, { cwd: BUILD, stdio: 'inherit', windowsHide: true, shell: true });
} else if (what === 'build') {
  run('npm', ['run', 'build'], BUILD);
} else if (what === 'device') {
  run('npm', ['run', 'build:device'], BUILD);
  // PA_SD_OUT: a card image of its own (the update tests), default D:/pio-build/PowerAnalyzer-app/dist-sd
  run('node', [join(root, 'scripts/pack-device.mjs'), join(BUILD, 'dist-device'), ...(process.env.PA_SD_OUT ? [process.env.PA_SD_OUT] : [])], root);
} else {
  run('npm', ['run', what], BUILD);
}
