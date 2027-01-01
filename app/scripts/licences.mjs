// LICENSES.TXT for the unit's card: the licence text of every package whose code is in the web app, of its fonts, and of the
// libraries in the firmware, which comes from the same card.
//   node scripts/licences.mjs <folder with node_modules> [out file]
// npm: the dependencies in ui/package.json and theirs. Rust: what pa-wasm is made of, without macros, they run in the build only.
// A package without a text stops the build.
import { existsSync, readdirSync, readFileSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { spawnSync } from 'node:child_process';

const root = join(dirname(fileURLToPath(import.meta.url)), '..');
const json = p => JSON.parse(readFileSync(p, 'utf8'));

/** The licence text in a package's folder: MIT where there is a choice. Null: none. */
export function textIn(dir) {
  if (!existsSync(dir)) return null;
  const l = readdirSync(dir).filter(n => /^(licen[cs]e|copying)/i.test(n)).sort();
  const n = l.find(x => /mit/i.test(x)) ?? l.find(x => /^licen[cs]e(\.(md|txt))?$/i.test(x)) ?? l[0];
  return n ? readFileSync(join(dir, n), 'utf8') : null;
}

/** npm packages in the app: [{ name, version, dir }]. */
export function npmPackages(modules, pkg = json(join(root, 'ui/package.json'))) {
  const out = new Map(), todo = Object.keys(pkg.dependencies ?? {});
  for (let n; (n = todo.pop());) {
    if (out.has(n)) continue;
    const dir = join(modules, n), p = json(join(dir, 'package.json'));
    out.set(n, { name: n, version: p.version, dir });
    todo.push(...Object.keys(p.dependencies ?? {}));
  }
  return [...out.values()];
}

/** Rust packages in the engine, from what `cargo metadata` says. */
export function rustPackages(meta, top = 'pa-wasm') {
  const by = new Map(meta.packages.map(p => [p.id, p])), node = new Map(meta.resolve.nodes.map(n => [n.id, n]));
  const own = new Set(meta.workspace_members), seen = new Set(), out = [];
  const go = id => {
    if (seen.has(id)) return;
    seen.add(id);
    const p = by.get(id);
    if (p.targets.some(t => t.kind.includes('proc-macro'))) return;
    if (!own.has(id)) out.push({ name: p.name, version: p.version, dir: dirname(p.manifest_path) });
    for (const d of node.get(id).deps) if (d.dep_kinds.some(k => k.kind === null)) go(d.pkg);
  };
  go(meta.packages.find(p => p.name === top && own.has(p.id)).id);
  return out;
}

function run(cmd, args) {
  const r = spawnSync(cmd, args, { cwd: root, encoding: 'utf8', windowsHide: true, maxBuffer: 1 << 28 });
  if (r.status !== 0) throw new Error(`licences: ${cmd} ${args[0]}: ${r.stderr || r.error}`);
  return r.stdout;
}

/** A line that says who owns it. The licences themselves have lines that begin with "Copyright Holder". */
const OWNER = /^\s*copyright\s+(\(c\)|©|\d{4})/i;

/** One file from [{ name, version, text }]: packages with the same words share one text, each keeps its copyright lines. */
export function build(list) {
  const groups = new Map();
  for (const p of list) {
    if (!p.text?.trim()) throw new Error(`licences: no licence text for ${p.name} ${p.version}`);
    const lines = p.text.replace(/\r/g, '').split('\n').map(l => l.trimEnd());
    if (p.whole) { groups.set(p, { words: lines.join('\n').trim(), of: [`${p.name} ${p.version}`.trim()] }); continue; }
    const mine = lines.filter(l => OWNER.test(l)).map(l => l.trim());
    const words = lines.filter(l => !OWNER.test(l) && !/^\s*(the )?mit license( \(mit\))?\s*$/i.test(l)).join('\n').trim();
    const key = words.replace(/\s+/g, ' ');
    if (!groups.has(key)) groups.set(key, { words, of: [] });
    groups.get(key).of.push([`${p.name} ${p.version}`.trim(), ...mine.map(l => `  ${l}`)].join('\n'));
  }
  const rule = '-'.repeat(72);
  return `PowerAnalyzer is under the MIT License. Its web app and firmware hold these parts of others.\n\n` +
    [...groups.values()].map(g => `${rule}\n${g.of.sort().join('\n')}\n\n${g.words}\n`).join('\n');
}

/** newlib's licence file without the sections that name other processors only. */
export function newlibFor(text, cpu = 'riscv') {
  const l = text.replace(/\r/g, '').split('\n'), out = [];
  let keep = true;
  for (const [i, x] of l.entries()) {
    if (/^\(\d+\)/.test(x)) {
      // a heading can go on in the next line
      const h = `${x} ${/\)\s*$/.test(x) ? '' : l[i + 1]}`, only = /\(([^()]*(?:targets?|i960)[^()]*(?:\([^()]*\))?[^()]*)\)/i.exec(h.replace(/^\(\d+\)/, ''))?.[1];
      keep = !only || only.includes(cpu) || /libc\/posix/.test(only);
    }
    if (keep) out.push(x);
  }
  return out.join('\n');
}

/** Every part of the web app and the firmware: packages, the Rust library, the fonts, the C and chip libraries. `modules`: its node_modules. */
export function parts(modules) {
  const meta = JSON.parse(run('cargo', ['metadata', '--format-version', '1', '--locked', '--filter-platform', 'wasm32-unknown-unknown']));
  const fonts = join(root, 'ui/src/assets/fonts'), fw = n => readFileSync(join(root, '../firmware/main-h417/licenses', n), 'utf8');
  const sys = run('rustc', ['--print', 'sysroot']).trim(), mit = join(sys, 'share/doc/rust/licenses/MIT.txt');
  return [
    ...[...npmPackages(modules), ...rustPackages(meta)].map(p => ({ ...p, text: textIn(p.dir) })),
    { name: 'Rust standard library', version: run('rustc', ['--version']).split(' ')[1], text: existsSync(mit) ? `Copyright (c) The Rust Project Contributors\n${readFileSync(mit, 'utf8').replace(/^copyright.*$/gim, '')}` : null },
    ...readdirSync(fonts).filter(n => /^LICENSE-/.test(n)).map(n => ({ name: n.replace(/^LICENSE-|\.txt$/g, ''), version: '', text: readFileSync(join(fonts, n), 'utf8') })),
    { name: 'WCH chip library, in the firmware', version: '', text: fw('LICENSE-WCH.txt'), whole: true },
    { name: 'newlib, in the firmware', version: '', text: newlibFor(fw('COPYING.NEWLIB.txt')), whole: true },
  ];
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const [, , base, out] = process.argv;
  if (!base) { console.error('node scripts/licences.mjs <folder with node_modules> [out file]'); process.exit(1); }
  const list = parts(join(base, 'node_modules')), text = build(list);
  if (out) writeFileSync(out, text); else process.stdout.write(text);
  console.error(`${list.length} parts, ${Buffer.byteLength(text)} bytes`);
}
