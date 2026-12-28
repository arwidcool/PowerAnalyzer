// Columns kept from frame to frame: the same as columns read anew, whatever way the view moves.
import test from 'node:test';
import assert from 'node:assert/strict';
import { Roll } from '../src/state/roll.ts';
import { ViewPts } from '../src/state/viewpts.ts';
const SPS = 400000; let seed = 7; const rnd = () => (seed = seed * 16807 % 2147483647) / 2147483647;

test('a view that moves by whole columns keeps them, another one starts anew', () => {
  let x; const r = new Roll(c => [[x = new Float64Array(c).fill(NaN), NaN]]);
  assert.equal(r.place(1000, 10, 20, 0), 'new'); x[r.at] = 5; x[r.at + 19] = 6;
  assert.equal(r.place(1030, 10, 20, 0), 'kept'); assert.equal(x[r.at - 3], 5);
  assert.equal(r.place(970, 10, 20, 0), 'kept'); assert.equal(x[r.at + 3], 5);
  let how = 'kept', a = 1030; while (how === 'kept') how = r.place(a += 10, 10, 20, 0);
  assert.equal(how, 'moved'); assert.equal(Math.round((a - r.o) / 10), r.at); assert.ok(x.subarray(r.at + 19).every(v => v !== v), 'new columns are empty');
  assert.equal(r.place(a + 4, 10, 20, 0), 'new', 'off the edges'); assert.equal(r.place(a + 4, 10, 21, 0), 'new'); assert.equal(r.place(a + 4, 10, 21, 1), 'new'); assert.equal(r.place(a + 4e6, 10, 21, 1), 'new');
});

for (const [rate, win, n] of [[100_000, 3, 200], [100_000, 0.2, 300], [10_000, 8.5, 300], [10_000, 2, 100], [100, 600, 150]]) test(`points at ${rate} per second, ${win} s: following, panning and zooming give the columns of a first look`, () => {
  const p = new ViewPts(), step = win / n, A = () => ({ mn: new Float64Array(n), mx: new Float64Array(n) });
  let i = 0; const upTo = t => { for (; i / rate < t; i++) { const v = i % 97 === 5 ? NaN : rnd(), w = rnd(); p.add(i * SPS / rate, v, v, w, w, v * w, v * w); } };
  const look = (q, t0) => { const c = [A(), A(), A()]; q.draw(t0, t0 + win, n, c[0], c[1], c[2], false, SPS / rate); return c; };
  // a second set that never drew before
  const fresh = () => { const q = new ViewPts(); q.t = p.t; q.y = p.y; q.head = p.head; q.count = p.count; q.total = p.total; q.from = p.from; q.bins = p.bins; return q; };
  const same = (t0, why) => { const x = look(p, t0), y = look(fresh(), t0); for (let s = 0; s < 3; s++) for (const k of ['mn', 'mx']) for (let c = 1; c < n; c++) assert.ok(Object.is(x[s][k][c], y[s][k][c]), `${why}, trace ${s} ${k} column ${c}: ${x[s][k][c]}, anew ${y[s][k][c]}`); };
  // No point meets an edge of a column: there the last bit of a number would decide.
  let k = Math.ceil(0.4 * n); upTo(k * step);
  for (let f = 0; f < 400; f++) { k += 1 + (f % 3); upTo(k * step - (f % 5) * step * 0.7 + 1e-9); same((k - n + 0.1371) * step, `frame ${f}`); }
  for (const d of [-3, -20, 7, -60, 90, -250, 2]) { k += d; same((k - n + 0.1371) * step, `pan ${d}`); }
});
