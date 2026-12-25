// Loads the pa-wasm engine. Same loader as BetterSPICE ui/src/engine/wasm.ts: the glob returns {} when the pkg
// folder is not built, so the build never breaks; scripts/ensure-wasm.mjs builds it before dev and build.
import type { EngineModule } from './types';

const PKG = import.meta.glob('./wasm/pkg/*.js');
const entryKey = () => Object.keys(PKG).find(k => !k.endsWith('_bg.js') && !k.endsWith('.d.js'));
let modPromise: Promise<EngineModule> | null = null;

export function wasmAvailable(): boolean { return !!entryKey(); }

/** `url`: the .wasm file, for the worker, which has no address of its own. */
export function loadEngine(url?: string): Promise<EngineModule> {
  if (!modPromise) {
    const key = entryKey();
    if (!key) return Promise.reject(new Error('Engine not built. Run scripts/build-wasm.ps1.'));
    modPromise = (async () => {
      const m: any = await PKG[key]();
      if (typeof m.default === 'function') await m.default(url ? { module_or_path: url } : undefined);
      if (typeof m.Processor !== 'function') throw new Error('Engine has no Processor.');
      return m as EngineModule;
    })();
  }
  return modPromise;
}
