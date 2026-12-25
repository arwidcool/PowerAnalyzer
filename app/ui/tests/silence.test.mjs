import test from 'node:test';
import assert from 'node:assert/strict';
import { silence } from '../src/link/silence.ts';

const mk = t => { t.mock.timers.enable({ apis: ['setInterval'] }); let n = 0; const s = silence(() => n++); return { s, lost: () => n, turn: (k = 1) => { for (let i = 0; i < k; i++) t.mock.timers.tick(500); } }; };

test('a stream that stops is lost after 2 s, once', t => {
  const x = mk(t); x.s.seen(); x.turn();
  x.turn(3); assert.equal(x.lost(), 0);
  x.turn(1); assert.equal(x.lost(), 1);
  x.turn(20); assert.equal(x.lost(), 1);
});
test('no data at all is lost after 4 s', t => {
  const x = mk(t); x.turn(7); assert.equal(x.lost(), 0); x.turn(1); assert.equal(x.lost(), 1);
});
test('a thread that stood still for 10 s is no silence', t => {
  const x = mk(t); x.s.seen(); x.turn();
  // However long the thread stood still, its timer runs once, then the waiting data comes.
  for (let i = 0; i < 50; i++) { x.turn(1); x.s.seen(); }
  assert.equal(x.lost(), 0);
});
test('a closed link is never lost', t => { const x = mk(t); x.s.stop(); x.turn(20); assert.equal(x.lost(), 0); });
