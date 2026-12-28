// The lists of the manual against the program and the firmware beside it: node --test manual/manual.test.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync, existsSync } from 'node:fs';
import path from 'node:path';
import { root } from './lib.mjs';
import { SCPI, FAULTS, commands, DOES } from './gen.mjs';
import { faultName, faultWords } from '../ui/src/state/faultwords.ts';

const fw = path.join(root, '../firmware/main-h417'), has = existsSync(fw);
test('every SCPI command of the firmware is in the manual, and no other', { skip: !has }, () => {
  const s = readFileSync(path.join(fw, 'src/net/Scpi.cpp'), 'utf8'), a = s.indexOf('kList'), list = [...s.slice(a, s.indexOf('};', a)).matchAll(/\{"([^"]+)", [^}]*?(k(?:Set|Qry)[^}]*)\}/g)].map(m => [m[1], (m[2].includes('kSet') ? '!' : '') + (m[2].includes('kQry') ? '?' : '')]);
  assert.ok(list.length > 100, String(list.length));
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
test('every command of the app has a line', () => { for (const c of commands) assert.ok(DOES[c.id] ?? DOES[c.id.split('.').slice(0, 2).join('.')], c.id); });
