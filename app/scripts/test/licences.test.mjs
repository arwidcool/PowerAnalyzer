// The licence file of the web app names every package and stops at one without a text.
//   PA_UI_BUILD=<folder with node_modules> node --test scripts/test/licences.test.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { build, newlibFor, npmPackages, parts, rustPackages } from '../licences.mjs';

const root = join(dirname(fileURLToPath(import.meta.url)), '../..');
const MIT = (who, words = 'Permission is hereby granted') => `MIT License\n\nCopyright (c) 2020 ${who}\n\n${words}\n`;

test('one text for all with the same words, each keeps its owner', () => {
  const t = build([{ name: 'a', version: '1', text: MIT('Ann') }, { name: 'b', version: '2', text: MIT('Bob').replace(/\n/g, '\r\n') }]);
  assert.equal(t.split('Permission is hereby granted').length, 2);
  for (const x of ['a 1', 'b 2', 'Ann', 'Bob']) assert.ok(t.includes(x), x);
});
test('a line of the licence that begins with Copyright Holder stays', () => {
  assert.ok(build([{ name: 'f', version: '', text: 'Copyright 2017 F\n\nThe\nCopyright Holder(s) may not\n' }]).includes('\nCopyright Holder(s) may not'));
});
test('a package without a text stops the build', () => {
  for (const text of [null, '', ' \n']) assert.throws(() => build([{ name: 'bare', version: '3', text }]), /no licence text for bare 3/);
});
test('macros and what only the build needs are left out', () => {
  const p = (name, kind = 'lib') => ({ id: name, name, version: '1', manifest_path: `/${name}/Cargo.toml`, targets: [{ kind: [kind] }] });
  const d = (pkg, kind = null) => ({ pkg, dep_kinds: [{ kind }] });
  const meta = { workspace_members: ['top', 'own'], packages: [p('top'), p('own'), p('used'), p('deep'), p('mac', 'proc-macro'), p('inmac'), p('tool')],
    resolve: { nodes: [{ id: 'top', deps: [d('own'), d('mac'), d('tool', 'build')] }, { id: 'own', deps: [d('used')] }, { id: 'used', deps: [d('deep')] }, { id: 'deep', deps: [] }, { id: 'mac', deps: [d('inmac')] }, { id: 'inmac', deps: [] }, { id: 'tool', deps: [] }] } };
  assert.deepEqual(rustPackages(meta, 'top').map(x => x.name).sort(), ['deep', 'used']);
});
test('newlib: sections of other processors go, the rest stays word for word', () => {
  const all = readFileSync(join(root, '../firmware/main-h417/licenses/COPYING.NEWLIB.txt'), 'utf8').replace(/\r/g, ''), t = newlibFor(all);
  const heads = s => [...s.matchAll(/^\((\d+)\).*$/gm)].map(m => +m[1]);
  const gone = heads(all).filter(n => !heads(t).includes(n));
  assert.deepEqual(gone, [10, 21, 22, 23, 24, 25, 29, 34, 36, 37, 38, 39, 40, 42, 43, 44, 50, 51, 52, 53, 54, 55]);
  for (const x of ['Red Hat, Inc', 'University of California, Berkeley', 'SiFive', 'Michael R. Neilly']) assert.ok(t.includes(x), x);
  for (const line of t.split('\n')) assert.ok(all.includes(line));
});
const base = process.env.PA_UI_BUILD;
test('the real app: every dependency and both fonts are in it', { skip: !base && 'PA_UI_BUILD is not set' }, () => {
  const t = build(parts(join(base, 'node_modules')));
  const pkg = JSON.parse(readFileSync(join(root, 'ui/package.json'), 'utf8'));
  for (const n of [...Object.keys(pkg.dependencies), ...npmPackages(join(base, 'node_modules')).map(p => p.name), 'wasm-bindgen', 'js-sys', 'Rust standard library', 'Barlow', 'JetBrainsMono', 'WCH chip library, in the firmware', 'newlib, in the firmware']) assert.match(t, new RegExp(`^${n.replace('/', '\\/')}( \\d|$)`, 'm'), n);
});
