import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { TOPICS } from '../src/state/guide.ts';
import { NEWS, toShow, upTo, readMem } from '../src/state/whatsnew.ts';
const L = ['0.3.0', '0.2.10', '0.2.9', '0.2.0'].map(version => ({ version, items: [] })), v = l => l.map(x => x.version);

test('after an update: every version since the last one, newest first', () => {
  assert.deepEqual(v(toShow('0.2.10', '0.2.0', false, L)), ['0.2.10', '0.2.9']);
  assert.deepEqual(v(toShow('0.3.0', '0.2.9', false, L)), ['0.3.0', '0.2.10']);
});
test('nothing: same version, older app, first start, no entry', () => {
  assert.deepEqual(toShow('0.2.10', '0.2.10', false, L), []); assert.deepEqual(toShow('0.2.0', '0.3.0', false, L), []);
  assert.deepEqual(toShow('0.3.0', null, true, L), []); assert.deepEqual(toShow('0.2.11', '0.2.10', false, L), []);
});
test('used before, but no version noted: this version only', () => assert.deepEqual(v(toShow('0.2.9', null, false, L)), ['0.2.9']));
test('an entry of a later version never shows', () => { assert.deepEqual(v(upTo('0.2.9', L)), ['0.2.9', '0.2.0']); assert.deepEqual(upTo('0.2.0-rc1', L), []); });
test('the choice as read back', () => {
  assert.deepEqual(readMem(null), { seen: null, show: true }); assert.deepEqual(readMem('{"seen":"0.1.0","show":false}'), { seen: '0.1.0', show: false });
  assert.deepEqual(readMem('{x'), { seen: null, show: true }); assert.deepEqual(readMem('null'), { seen: null, show: true });
});
test('the guide: eight topics, short, every control and command exists in the source', () => {
  assert.equal(TOPICS.length, 8);
  const dir = new URL('../src/shell/', import.meta.url), src = fs.readdirSync(dir).filter(f => f !== 'Guide.tsx').map(f => fs.readFileSync(new URL(f, dir), 'utf8')).join('\n');
  for (const t of TOPICS) {
    for (const p of t.text) assert.ok(p.length <= 140 && !/[;()]|e\.g\./.test(p), p);
    if (t.menu) assert.ok(src.includes(`'${t.menu.cmd}'`), t.menu.cmd);
    for (const s of t.sel) for (const c of s.match(/\.[a-z][\w-]*/g)) assert.ok(new RegExp(`[\\s"'\`]${c.slice(1)}[\\s"'\`$]`).test(src), c);
  }
  for (const n of NEWS) for (const i of n.items) assert.ok(i.title.length < 40 && i.line.length < 80);
});
