// The lists of the manual against the program and the firmware beside it: node --test manual/manual.test.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync, readdirSync, existsSync } from 'node:fs';
import path from 'node:path';
import { here, root, imgDir, sizeOf } from './lib.mjs';
import { SCPI, FAULTS, commands, DOES, short } from './gen.mjs';
import { ANSWER } from './scpidoc.mjs';
import { faultName, faultWords } from '../ui/src/state/faultwords.ts';

const fw = path.join(root, '../firmware/main-h417'), has = existsSync(fw);
test('every SCPI command of the firmware is in the manual, and no other', { skip: !has }, () => {
  const s = readFileSync(path.join(fw, 'src/net/Scpi.cpp'), 'utf8'), a = s.indexOf('kList'), list = [...s.slice(a, s.indexOf('};', a)).matchAll(/\{"([^"]+)", [^}]*?(k(?:Set|Qry)[^}]*)\}/g)].map(m => [m[1], (m[2].includes('kSet') ? '!' : '') + (m[2].includes('kQry') ? '?' : '')]);
  const d = readFileSync(path.join(fw, 'src/net/ScpiDig.cpp'), 'utf8'), b = d.indexOf('kCmds[kIds]'); // the buses of the logic port have a table of their own
  list.push(...[...d.slice(b, d.indexOf('};', b)).matchAll(/\{"([^"]+)", ([^}]*)\}/g)].map(m => ['DIGital:' + m[1], (m[2].includes('kSet') ? '!' : '') + (m[2].includes('kQry') ? '?' : '')]));
  assert.ok(list.length > 140, String(list.length));
  const mine = Object.values(SCPI).flat().map(r => [r[0], r[1]]).sort(), theirs = list.sort();
  assert.deepEqual(mine, theirs);
});
test('every fault code of the firmware is in the manual, under the name the app gives it', { skip: !has }, () => {
  const s = readFileSync(path.join(fw, 'include/board_faults.h'), 'utf8'), codes = [...s.matchAll(/FAULT_\w+\s*=\s*(\d+)/g)].map(m => +m[1]).filter(c => c >= 32).sort();
  assert.deepEqual(FAULTS.map(f => f[0]).sort(), codes);
  for (const [c, name] of FAULTS) if ([56, 58, 59].includes(c)) assert.equal(faultName(c, 'x'), name);
  const src = readFileSync(path.join(root, 'ui/src/state/faultwords.ts'), 'utf8'); for (const [c, name] of FAULTS) if (![56, 58, 59, 39].includes(c)) assert.ok(src.includes(`'${name}'`), name);
  void faultWords;
});
test('a drawing comes in the same whatever line ends the checkout has', () => {
  const svg = readdirSync(imgDir).filter(f => f.endsWith('.svg')).map(f => f.slice(0, -4)); assert.ok(svg.length > 5);
  for (const n of svg) assert.ok(!/\r/.test(sizeOf(n)?.vec ?? ''), n);
});
test('every command of the app has a line', () => { for (const c of commands) assert.ok(DOES[c.id] ?? DOES[c.id.split('.').slice(0, 2).join('.')], c.id); });
test('every question of the programming manual has an answer, and every command its texts use is one', () => {
  const all = Object.values(SCPI).flat(), known = new Map(all.map(r => [short(r[0]), r[1]]));
  for (const [s, m] of known) assert.equal(s in ANSWER, m.includes('?'), s);
  for (const s of Object.keys(ANSWER)) assert.ok(known.has(s), s);
  const files = [...readdirSync(path.join(here, 'content-prog')).map(f => 'content-prog/' + f), 'content/80-control.md'];
  const guided = readFileSync(path.join(here, '../ui/src/state/scpi.ts'), 'utf8');
  let n = 0;
  for (const f of files) for (const [, c, q] of readFileSync(path.join(here, f), 'utf8').matchAll(/(?<![\w:*])(\*[A-Z]{3}|(?:VOLT|CURR|OUTP|MEAS|READ|APER|ACQ|POW|BATT|SEQ|TRIG|DIG|SYST|MMEM|STAT|CAL)(?::[A-Z0-9]+)*)(\??)(?![\w:])/g)) {
    if (/^(READ|STAT|SEQ|CAL)$/.test(c) && !q) continue; // words of a path
    if (c === 'DIG:I2C') continue; // the group
    // The guided calibration has a parser of its own in the firmware: the app's list knows its commands.
    if (c.startsWith('CAL:GUID:')) { assert.ok(guided.includes(`'${c}'`), `${f}: ${c}`); continue; }
    assert.ok(known.has(c), `${f}: ${c}`); if (q) assert.ok(known.get(c).includes('?'), `${f}: ${c}?`); n++;
  }
  assert.ok(n > 150, String(n));
});
