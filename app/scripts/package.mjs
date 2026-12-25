// One release package of the desktop app with the web app for the SD card inside (install folder `webapp/`):
// the UI, the card image, the release exe and the NSIS setup. Never touches target/release (the owner's window may
// run that exe): it builds in its own target folder.
//   node scripts/package.mjs [--version V] [--sd <card image>] [--out <folder>]
//     --version  default: the workspace version (Cargo.toml). Another value builds that version (update test N+1)
//     --sd       a ready card image; default: built now (`ui.mjs device`) into <out>/sd-<V>
//     --out      default D:/pio-build/PowerAnalyzer-app/pkg
//     --dist     a desktop UI built before, instead of building it now
// Env: PA_UI_BUILD (UI mirror, default ui-upd so a parallel UI agent's mirror is not raced).
// Output in <out>: setup-<V>/PowerAnalyzer-<V>-Windows-Setup.exe and tree-<V>/ (the installed files, for patches).
import { spawnSync } from 'node:child_process';
import { readFileSync, writeFileSync, mkdirSync, rmSync, cpSync, readdirSync, existsSync, copyFileSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = join(dirname(fileURLToPath(import.meta.url)), '..');
const argv = process.argv.slice(2);
const opt = (n, d) => { const i = argv.indexOf(n); return i >= 0 ? argv[i + 1] : d; };
const wsVersion = readFileSync(join(root, 'Cargo.toml'), 'utf8').match(/\[workspace\.package\][^[]*?version\s*=\s*"([^"]+)"/)[1];
const V = opt('--version', wsVersion);
const OUT = opt('--out', 'D:/pio-build/PowerAnalyzer-app/pkg');
const UI = process.env.PA_UI_BUILD || 'D:/pio-build/PowerAnalyzer-app/ui-upd';
const TARGET = 'D:/pio-build/PowerAnalyzer-app/target-pkg';
mkdirSync(OUT, { recursive: true });

const say = s => console.log(`package: ${s}`);
function run(cmd, args, cwd, env = {}) {
  say(`${cmd} ${args.join(' ')}`);
  const r = spawnSync(cmd, args, { cwd, stdio: 'inherit', windowsHide: true, env: { ...process.env, ...env } });
  if (r.status !== 0) { console.error(`package: FAIL ${cmd} exit ${r.status}`); process.exit(1); }
}

// 1. UI for the desktop, in our mirror; --dist <folder>: a UI built before (copied, so it stays as it is)
let DIST;
if (opt('--dist')) {
  DIST = join(OUT, `dist-${V}`).replace(/\\/g, '/');
  rmSync(DIST, { recursive: true, force: true });
  cpSync(opt('--dist'), DIST, { recursive: true });
} else {
  run(process.execPath, [join(root, 'scripts/ui.mjs'), 'build'], root, { PA_UI_BUILD: UI });
  DIST = join(UI, 'dist').replace(/\\/g, '/');
}

// 2. the card image
let SD = opt('--sd');
if (!SD) {
  SD = join(OUT, `sd-${V}`).replace(/\\/g, '/');
  run(process.execPath, [join(root, 'scripts/ui.mjs'), 'device'], root, { PA_UI_BUILD: UI, PA_SD_OUT: SD });
}
if (!existsSync(join(SD, 'PA.VER'))) { console.error(`package: FAIL no PA.VER in ${SD}`); process.exit(1); }

// 3. release exe + NSIS, with our UI, version and card image
// tauri-codegen embeds nothing, silently, from a `D:/...` frontendDist (12-21, the exe had no asset); the verbatim
// `\\?\D:\...` form works (as tauri.conf.json has it).
const verbatim = p => '\\\\?\\' + p.replace(/\//g, '\\');
const overlay = {
  version: V,
  build: { frontendDist: verbatim(DIST), beforeBuildCommand: '' },
  bundle: { resources: { [`${SD.replace(/\/?$/, '/')}`]: 'webapp/', [join(root, 'clients').replace(/\\/g, '/') + '/']: 'clients/' } },
};
const ov = join(OUT, `tauri.pkg-${V}.json`);
writeFileSync(ov, JSON.stringify(overlay, null, 1));
const cli = join(UI, 'node_modules/@tauri-apps/cli/tauri.js');
// The exe is built by cargo with the feature and the overlay in TAURI_CONFIG (as desktop.mjs), then `tauri bundle`.
const env = { CARGO_TARGET_DIR: TARGET, CARGO_BUILD_JOBS: '4', PA_BUILD_VERSION: V, PA_UI_DIST: DIST };
run('cargo', ['build', '--release', '-p', 'poweranalyzer', '--features', 'custom-protocol', '-j', '4'], join(root, 'src-tauri'),
  { ...env, TAURI_CONFIG: JSON.stringify({ version: V, build: { frontendDist: verbatim(DIST) } }) });
run(process.execPath, [cli, 'bundle', '--bundles', 'nsis', '--config', ov, '--ci'], root, env);

// 4. the UI really is inside, and the exe says its version
const exe = join(TARGET, 'release/poweranalyzer.exe');
const js = readdirSync(join(DIST, 'assets')).find(f => /^index-.*\.js$/.test(f));
if (!js || !readFileSync(exe).toString('latin1').includes(js)) { console.error(`package: FAIL the exe does not hold the UI (${js})`); process.exit(1); }
const said = spawnSync(exe, ['--version'], { encoding: 'utf8', windowsHide: true, timeout: 15000 }).stdout.trim();
if (said !== `poweranalyzer ${V}`) { console.error(`package: FAIL the exe says "${said}", not ${V}`); process.exit(1); }

// 5. outputs
const nsis = join(TARGET, 'release/bundle/nsis');
const setup = readdirSync(nsis).find(f => f.includes(`_${V}_`) && f.endsWith('-setup.exe'));
if (!setup) { console.error(`package: FAIL no setup for ${V} in ${nsis}`); process.exit(1); }
const sdir = join(OUT, `setup-${V}`); rmSync(sdir, { recursive: true, force: true }); mkdirSync(sdir, { recursive: true });
copyFileSync(join(nsis, setup), join(sdir, `PowerAnalyzer-${V}-Windows-Setup.exe`));
const tree = join(OUT, `tree-${V}`); rmSync(tree, { recursive: true, force: true }); mkdirSync(tree, { recursive: true });
copyFileSync(exe, join(tree, 'poweranalyzer.exe'));
cpSync(SD, join(tree, 'webapp'), { recursive: true });
cpSync(join(root, 'clients'), join(tree, 'clients'), { recursive: true });
say(`PASS ${V}: UI embedded (${js}), ${sdir}, ${tree}`);
