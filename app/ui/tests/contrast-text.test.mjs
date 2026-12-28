// Grey text of the dark theme against the grounds it sits on: 4.5:1 or more.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

const read = f => readFileSync(new URL(`../src/styles/${f}`, import.meta.url), 'utf8');
const tokens = read('tokens.css'), volt = read('volt.css');
const ground = name => new RegExp(`--${name}: (#[0-9A-Fa-f]{6})`).exec(tokens)[1];
const set = /:root\[data-theme="dark"\], :root:not[^{]*\{ --faint: (#\w{6}); --muted: (#\w{6}); --muted-on-raised: (#\w{6}); \}/.exec(volt);
const lum = hex => { const c = [1, 3, 5].map(i => parseInt(hex.slice(i, i + 2), 16) / 255).map(v => (v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4)); return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]; };
const ratio = (a, b) => (Math.max(lum(a), lum(b)) + 0.05) / (Math.min(lum(a), lum(b)) + 0.05);

test('grey text on every ground', () => {
  assert.ok(set, 'the dark theme sets the greys');
  for (const fg of set.slice(1)) for (const bg of ['ground', 'surface', 'raised']) assert.ok(ratio(fg, ground(bg)) >= 4.5, `${fg} on ${bg}: ${ratio(fg, ground(bg)).toFixed(2)}`);
});
