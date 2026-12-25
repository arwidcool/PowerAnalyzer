import test from 'node:test';
import assert from 'node:assert/strict';
import { Joined } from '../src/state/joined.ts';

test('six to a line; a refused question goes alone and comes back once it is answered', async () => {
  const lines = [], no = new Set(['C?']), j = new Joined();
  const unit = async l => { lines.push(l); const a = l.split(';').filter(q => !no.has(q)).map(q => q[0].toLowerCase()); return a.length ? a.join(';') : null; };
  const qs = ['A?', 'B?', 'C?', 'D?', 'E?', 'F?', 'G?', 'H?'];
  assert.deepEqual(await j.ask(qs, unit), ['a', 'b', null, 'd', 'e', 'f', 'g', 'h']);
  lines.length = 0;
  assert.deepEqual(await j.ask(qs, unit), ['a', 'b', null, 'd', 'e', 'f', 'g', 'h']);
  assert.deepEqual(lines, ['A?;B?;D?;E?;F?;G?', 'H?', 'C?']);
  no.clear(); await j.ask(qs, unit); lines.length = 0;
  assert.deepEqual(await j.ask(qs, unit), ['a', 'b', 'c', 'd', 'e', 'f', 'g', 'h']);
  assert.deepEqual(lines, ['A?;B?;C?;D?;E?;F?', 'G?;H?']);
});
test('a lost link marks no question as refused', async () => {
  const j = new Joined(); let up = false; const lines = [];
  const unit = async l => { lines.push(l); return up ? l.split(';').map(() => '1').join(';') : null; };
  assert.deepEqual(await j.ask(['A?', 'B?'], unit), [null, null]);
  up = true; lines.length = 0;
  assert.deepEqual(await j.ask(['A?', 'B?'], unit), ['1', '1']); assert.deepEqual(lines, ['A?;B?']);
});
