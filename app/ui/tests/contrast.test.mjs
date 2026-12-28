// Text colours against the grounds they stand on, 4.5:1 in every theme, read from the style sheets.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';

const read = f => fs.readFileSync(new URL(`../src/styles/${f}`, import.meta.url), 'utf8').replace(/\/\*[\s\S]*?\*\//g, '');
// the token blocks, in the order the app loads them
const blocks = [...(read('tokens.css') + read('ux.css')).matchAll(/(:root[^{}]*)\{([^}]*)\}/g)].map(m => ({ sel: m[1].trim().replace(/:not\(\[data-traces="safe"\]\)/g, ''), body: m[2] })).filter(b => !b.sel.includes(' :is('));   // the usual trace colours; buttons keep theirs
const THEMES = { dark: 'dark', graphite: 'dark', slate: 'dark', gray: 'light', light: 'light' };
const hits = (sel, theme) => sel.split(',').some(part => !part.includes(':not(') && [...part.matchAll(/\[data-(ground|theme|accent|vcolor)="(\w+)"\]/g)].every(([, k, v]) => (k === 'ground' ? THEMES[theme] : k === 'theme' ? theme : null) === v));
function tokens(theme) {
  const t = {};
  // as CSS does: a more exact selector wins, else the later one
  const mine = blocks.filter(b => hits(b.sel, theme)).map((b, i) => ({ ...b, i, n: b.sel.split('[').length })).sort((a, b) => a.n - b.n || a.i - b.i);
  for (const b of mine) for (const [, k, v] of b.body.matchAll(/(--[\w-]+)\s*:\s*([^;]+);/g)) t[k] = v.trim();
  return t;
}
const rgb = h => [1, 3, 5].map(i => parseInt(h.slice(i, i + 2), 16));
const lum = c => { const f = x => (x /= 255) <= 0.03928 ? x / 12.92 : ((x + 0.055) / 1.055) ** 2.4; return 0.2126 * f(c[0]) + 0.7152 * f(c[1]) + 0.0722 * f(c[2]); };
const ratio = (a, b) => { const [x, y] = [lum(rgb(a)), lum(rgb(b))].sort((p, q) => q - p); return (x + 0.05) / (y + 0.05); };

/** Text colour and the grounds it is written on. */
const PAIRS = [
  ['--text', ['--ground', '--surface', '--raised']],
  ['--muted', ['--ground', '--surface']],
  ['--muted-on-raised', ['--raised']],
  ['--accent-text', ['--ground', '--surface']],
  ['--ok', ['--ground', '--surface']], ['--warn', ['--ground', '--surface']], ['--danger', ['--ground', '--surface']],
  ['--info-text', ['--ground', '--surface']],
  ['--tr1', ['--ground', '--surface']], ['--tr2', ['--ground', '--surface']], ['--tr3', ['--ground', '--surface']],
];
for (const theme of Object.keys(THEMES)) test(`${theme}: text reads at 4.5:1`, () => {
  const t = tokens(theme), val = k => (t[k]?.startsWith('var(') ? val(t[k].slice(4, -1)) : t[k]), low = [];
  for (const [fg, bgs] of PAIRS) for (const bg of bgs) { const r = ratio(val(fg), val(bg)); if (r < 4.5) low.push(`${fg} ${val(fg)} on ${bg} ${val(bg)}: ${r.toFixed(2)}`); }
  assert.deepEqual(low, []);
});
