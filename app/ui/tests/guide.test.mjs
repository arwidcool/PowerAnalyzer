import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { inflateRawSync } from 'node:zlib';
import { makeLib, resolveId, search, cmdHelp, helpFor, plain } from '../src/shell/guide/lib.ts';

const at = f => new URL(`../src/${f}`, import.meta.url), dir = 'assets/guide/';
const raw = JSON.parse(inflateRawSync(fs.readFileSync(at(dir + 'guide.txt'))).toString('utf8')), lib = makeLib(raw);
const shell = fs.readdirSync(at('shell/')).filter(f => /\.tsx?$/.test(f)).map(f => fs.readFileSync(at('shell/' + f), 'utf8')).join('\n');

test('every link in the text leads to a place in the text', () => {
  let n = 0;
  for (const u of lib.units) for (const m of u.html.matchAll(/href="#([^"]+)"/g)) { n++; assert.ok(lib.unitOfId.has(m[1]), `${u.key}: #${m[1]}`); }
  assert.ok(n > 300, String(n));
});
test('every place F1 can lead to is there, with its own section or row', () => {
  const to = [...raw.rules.map(r => r[1]).filter(t => t[0] !== '@'), ...Object.values(raw.cmd), ...raw.cmdPrefix.map(p => p[1]), ...Object.values(raw.plot), ...Object.values(raw.text).flatMap(Object.values)];
  for (const t of to) { assert.ok(t.includes('#') ? raw.anchors[t.toLowerCase()] : lib.byKey.has(t), t); assert.ok(lib.unitOfId.has(resolveId(lib, t)), t); }
  for (const id of Object.values(raw.anchors)) assert.ok(lib.unitOfId.has(id), id);
});
test('every command of the app has its place, none the first page', () => {
  const ids = [...shell.matchAll(/\bid: '((?:file|rec|app|proj|edit|mark|view|theme|palette|plot|unit|relay|range|settings|cap|trig|ana|tools|help|esc|menu)(?:\.[\w.]+)?)'/g)].map(m => m[1]);
  assert.ok(new Set(ids).size > 90, String(new Set(ids).size));
  for (const id of ids) { const t = cmdHelp(lib, id); assert.ok(t, `no guide section for the command ${id}: manual/helpmap.mjs`); assert.ok(!['start', 'quick', 'toc'].includes(t), id); }
});
test('rules that name a class name one the app has', () => {
  const all = shell + fs.readdirSync(at('styles/')).map(f => fs.readFileSync(at('styles/' + f), 'utf8')).join('\n') + fs.readFileSync(at('shell/guide/Host.tsx'), 'utf8');
  for (const [sel] of raw.rules) for (const c of (sel.match(/\.[a-z][\w-]*/g) ?? []).filter(c => !c.startsWith('.pop-'))) assert.ok(new RegExp(`[\\s"'\`.]${c.slice(1)}(?![\\w-])`).test(all), `${c} in "${sel}"`);
});
test('the pictures: packs hold them whole, and each is a WebP', () => {
  const used = new Set(lib.units.flatMap(u => [...u.html.matchAll(/data-pic="([^"]+)"/g)].map(m => m[1])));
  assert.deepEqual([...used].sort(), Object.keys(raw.pics).sort());
  for (const [n, [p, a, len]] of Object.entries(raw.pics)) { const b = fs.readFileSync(at(`${dir}gdpic${p}.txt`)); assert.ok(a + len <= b.length, n); assert.equal(b.toString('latin1', a, a + 4) + b.toString('latin1', a + 8, a + 12), 'RIFFWEBP', n); }
});
test('the guide is no part of the start: only its addresses are in the program', () => {
  const g = fs.readFileSync(at('shell/guide/data.ts'), 'utf8');
  for (const m of g.matchAll(/from '(@\/assets\/guide\/[^']+)'/g)) assert.match(m[1], /\.txt\?url$/);
  assert.ok(!/guide\.txt|gdpic/.test(shell)); assert.ok(!/fetch\(/.test(shell.match(/helpCommand[^\n]*/)?.[0] ?? ''));
});
test('the unit can serve every file: known types, few of them', () => {
  const f = fs.readdirSync(at(dir)); assert.ok(f.length <= 6, f.join()); for (const x of f) assert.match(x, /^[a-z]{1,7}\d?\.txt$/);
});
test('F1 opens the guide, ? the shortcuts', () => {
  assert.match(shell, /id: 'help\.guide'[^\n]*hotkey: 'F1'[^\n]*priority: true[^\n]*keepFocus: true/); assert.match(shell, /id: 'help\.keys'[^\n]*hotkey: '\?'/);
});
test('search: every word must be there, titles first', () => {
  const h = search(lib, 'zero current'); assert.ok(h.length > 3); assert.match(h[0].s.title, /zero/i);
  assert.equal(search(lib, 'xyzzy').length, 0); assert.equal(search(lib, '  ').length, 0); assert.equal(plain('<b>a</b> &amp; &#181;'), 'a & µ');
});

/** A small page: enough of an element for the look-up. */
class E {
  constructor(cls, attr = {}, text = '', kids = []) { this.cls = cls.split(' '); this.attr = attr; this.own = text; this.kids = kids; this.parentElement = null; for (const k of kids) k.parentElement = this; }
  get textContent() { return this.own + this.kids.map(k => k.textContent).join(''); }
  getAttribute(n) { return this.attr[n] ?? null; }
  matches(s) { return s.split(',').some(x => { const m = /^(?:\.([\w-]+))?(?:\[([\w-]+)(?:="([^"]*)")?\])?$/.exec(x.trim()); return !!m && !!(m[1] || m[2]) && (!m[1] || this.cls.includes(m[1])) && (!m[2] || (m[3] === undefined ? m[2] in this.attr : this.attr[m[2]] === m[3])); }); }
  querySelector(s) { for (const k of this.kids) { const f = k.matches(s) ? k : k.querySelector(s); if (f) return f; } return null; }
  closest() { return null; }
}
test('F1 on a control opens its own row, else its section, and nothing is no answer', () => {
  const b = new E('btn', { title: 'Zero current (Z)' }, 'Zero'); new E('zerob', {}, '', [b]);
  assert.equal(helpFor(lib, b).to, 'bar#zero and calibrate|zero current');
  const x = new E('btn', {}, 'Something new'); new E('zerob', {}, '', [x]); assert.equal(helpFor(lib, x).to, 'bar#Zero and calibrate');
  assert.equal(helpFor(lib, new E('it', { 'data-cmd': 'file.export' })).to, 'dialogs#Export'); assert.equal(helpFor(lib, new E('nowhere')), null);
  assert.equal(resolveId(lib, 'bar#Range|not a row'), raw.anchors['bar#range']);
});
