// Lets a node test read the app's own modules that are not pure: "@/" paths, files without their ending, Vite's globs, workers and
// enums. Import it first, then import the module with `await import`. The built engine is the one of the app.
import { after } from 'node:test';
import { createRequire, registerHooks, stripTypeScriptTypes } from 'node:module';
import { existsSync, readFileSync, statSync } from 'node:fs';
import { fileURLToPath, pathToFileURL } from 'node:url';

const src = new URL('../src/', import.meta.url), pkg = fileURLToPath(new URL('engine/wasm/pkg/', src));
export const built = existsSync(pkg + 'pa_wasm.js');
const require = createRequire(import.meta.url);
const isFile = p => existsSync(p) && statSync(p).isFile();
registerHooks({
  resolve(s, ctx, next) {
    if (/\?worker/.test(s)) return { url: 'app:worker', shortCircuit: true };
    if (/\?(raw|url|inline)$/.test(s)) return { url: 'app:text', shortCircuit: true };
    if (/\.tsx\?real$/.test(s)) return { url: new URL(s, ctx.parentURL).href, shortCircuit: true };
    const base = s.startsWith('@/') ? new URL(s.slice(2), src) : /^\.\.?\//.test(s) && ctx.parentURL?.startsWith(src.href) ? new URL(s, ctx.parentURL) : null;
    if (!base) return next(s, ctx);
    const p = fileURLToPath(base), f = [p, p + '.ts', p + '.tsx', p + '/index.ts'].find(isFile);
    const real = f?.endsWith('.tsx') && ctx.parentURL?.endsWith('?real') ? '?real' : ''; // what it draws with too
    return f ? { url: pathToFileURL(f).href + real, shortCircuit: true } : next(s, ctx);
  },
  load(url, ctx, next) {
    if (url === 'app:worker') return { format: 'module', source: 'export default class { constructor() { if (globalThis.TestWorker) return new globalThis.TestWorker(); throw new Error("No worker here."); } }', shortCircuit: true };
    if (url === 'app:text') return { format: 'module', source: "export default '';", shortCircuit: true };
    if (!url.startsWith(src.href) || !/\.tsx?(\?real)?$/.test(url)) return next(url, ctx);
    if (/\.tsx\?real$/.test(url)) { // one that is asked for as it is
      const x = readFileSync(fileURLToPath(url.slice(0, -5)), 'utf8').replace(/^import '[^']+\.css';$/gm, '').replaceAll('__PA_VERSION__', '"test"').replaceAll('__PA_DEVICE__', 'false');
      return { format: 'module', source: require('rolldown/utils').transformSync('x.tsx', x, { jsx: { runtime: 'automatic', importSource: 'preact' } }).code, shortCircuit: true };
    }
    if (/\.tsx$/.test(url)) { // what draws: its names, and what it loads in the same order
      const x = readFileSync(fileURLToPath(url), 'utf8');
      const loads = [...x.matchAll(/^import (?!type\b)[^;]*?'([^']+)'/gm)].map(m => m[1]).filter(s => /^(@\/|\.)/.test(s) && !/\.css$/.test(s)).map(s => `import '${s}';`);
      const names = [...x.matchAll(/^export (?:async )?(?:const|let|function|class) (\w+)/gm)].map(m => `export const ${m[1]} = () => null;`);
      return { format: 'module', source: [...loads, ...names].join('\n'), shortCircuit: true };
    }
    let t = readFileSync(fileURLToPath(url), 'utf8').replace(/import\.meta\.glob\('\.\/wasm\/pkg\/\*\.js'\)/, "({ './wasm/pkg/pa_wasm.js': () => import('./wasm/pkg/pa_wasm.js') })").replace(/import\.meta\.glob\(/g, '(() => ({}))(');
    t = t.replaceAll('__PA_VERSION__', '"test"').replaceAll('__PA_DEVICE__', 'false');
    return { format: 'module', source: stripTypeScriptTypes(t, { mode: 'transform' }), shortCircuit: true };
  },
});
// The app's timers go on for ever.
after(() => { setTimeout(() => process.exit(), 50); });
// What the modules look for when they load.
const keep = new Map();
Object.defineProperty(globalThis, 'localStorage', { configurable: true, value: { getItem: k => keep.get(k) ?? null, setItem: (k, v) => void keep.set(k, String(v)), removeItem: k => void keep.delete(k), key: i => [...keep.keys()][i] ?? null, get length() { return keep.size; } } });
const any = () => new Proxy(function () {}, { get: (_, k) => (k === Symbol.toPrimitive ? () => '' : k === 'then' ? undefined : any()), set: () => true, apply: () => any(), construct: () => any() });
globalThis.location ??= { search: '', host: 'localhost', href: 'http://localhost/', protocol: 'http:' };
globalThis.document ??= { baseURI: 'http://localhost/', hidden: false, addEventListener() {}, getElementById: () => null, documentElement: any(), createElement: any, body: any(), querySelector: () => null, querySelectorAll: () => [] };
globalThis.window ??= globalThis;
globalThis.innerWidth ??= 1600;
globalThis.innerHeight ??= 900;
globalThis.addEventListener ??= () => {};
globalThis.removeEventListener ??= () => {};
globalThis.matchMedia ??= () => ({ matches: false, addEventListener() {} });
globalThis.requestAnimationFrame ??= f => setTimeout(() => f(performance.now()), 16);
if (built) { const m = await import(pathToFileURL(pkg + 'pa_wasm.js').href); m.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') }); }
/** The app's state, loaded in the order the app loads it, with the live core in this thread. */
export const state = async () => { const say = console.error; console.error = () => {}; try { await import('../src/shell/App.tsx'); } finally { console.error = say; } };
