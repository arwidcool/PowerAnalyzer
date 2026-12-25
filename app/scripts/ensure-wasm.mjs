// Rebuilds the wasm engine when its Rust sources are newer than the built pkg (BetterSPICE ensure-wasm.mjs).
// Watches every crate the engine is built from, so a change in any of them triggers a rebuild.
import { statSync, readdirSync, existsSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { spawnSync } from 'node:child_process';

const root = join(dirname(fileURLToPath(import.meta.url)), '..');
const CRATES = ['pa-proto', 'pa-dsp', 'pa-wasm'];
const pkg = join(root, 'ui/src/engine/wasm/pkg/pa_wasm_bg.wasm');

function newest(dir) {
  let t = 0;
  for (const e of readdirSync(dir, { withFileTypes: true })) {
    const p = join(dir, e.name);
    t = Math.max(t, e.isDirectory() ? newest(p) : statSync(p).mtimeMs);
  }
  return t;
}

const src = Math.max(...CRATES.flatMap(c => [newest(join(root, 'crates', c, 'src')), statSync(join(root, 'crates', c, 'Cargo.toml')).mtimeMs]));
if (existsSync(pkg) && statSync(pkg).mtimeMs >= src) process.exit(0);

console.log('ensure-wasm: building the engine');
const r = spawnSync('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', join(root, 'scripts/build-wasm.ps1')],
  { stdio: 'inherit', windowsHide: true });
if (r.status !== 0) {
  console.error('ensure-wasm: engine build failed');
  process.exit(process.env.PA_ALLOW_STALE_WASM ? 0 : 1);
}
