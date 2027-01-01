import { test } from 'node:test';
import assert from 'node:assert/strict';
import { ClockLink, clockDigits, clockFull, clockText, clockTicks, firstWall, startedOf, when } from '../src/state/clocktext.ts';

// Local times, so the tests hold in any time zone.
const at = (h, m, s, ms = 0) => +new Date(2026, 11, 23, h, m, s, ms);
/** A stream whose clock runs `ppm` fast, arriving 3 ms late plus up to `jit` ms. */
function run(ppm, secs, jit, seed = 7) {
  const c = new ClockLink(), wall0 = at(12, 0, 0);
  let r = seed; const rnd = () => (r = (r * 16807) % 2147483647) / 2147483647;
  for (let w = 0; w <= secs; w += 0.016) c.add(w * (1 + ppm * 1e-6), 5000 + w * 1000 + 3 + rnd() * jit, wall0 + w * 1000 + 3 + rnd() * 0);
  return { c, truth: t => wall0 + t / (1 + ppm * 1e-6) * 1000 };
}
test('clock link: right to some ms, for an hour, with a unit clock that is off', () => {
  for (const ppm of [0, 80, -80]) {
    const c = new ClockLink(), wall0 = at(12, 0, 0); let r = 7; const rnd = () => (r = (r * 16807) % 2147483647) / 2147483647;
    for (let w = 0; w <= 3600; w += 0.016) { const late = 3 + rnd() * 30; c.add(w * (1 + ppm * 1e-6), 5000 + w * 1000 + late, wall0 + w * 1000 + late); }
    for (const t of [0.5, 12, 1000.25, 3000, 3599]) {
      const e = c.at(t) - (wall0 + t / (1 + ppm * 1e-6) * 1000);
      assert.ok(e >= 2.5 && e < 9, `${ppm} ppm at ${t} s: ${e} ms`);   // the least delay, 3 ms, stays
    }
  }
});
test('clock link: a stall does not move what came before it, and nothing before the first sample', () => {
  const { c, truth } = run(0, 30, 5), before = c.at(20);
  assert.ok(Math.abs(before - truth(20) - 3) < 5);
  c.add(30.1, 5000 + 34000, at(12, 0, 34));   // 4 s late
  assert.equal(c.at(20), before);
  assert.ok(Math.abs(c.at(30.1) - truth(30.1)) < 20, String(c.at(30.1) - truth(30.1)));
  assert.ok(Number.isNaN(new ClockLink().at(1)));
  c.reset(); assert.ok(Number.isNaN(c.at(1)));
});
test('clock text: cut, never rounded up; µs kept apart from the date', () => {
  assert.equal(clockText(at(9, 5, 7, 42)), '09:05:07.042');
  assert.equal(clockText(at(23, 59, 59, 999), 2), '23:59:59.99');
  assert.equal(clockText(at(9, 5, 7), -1), '09:05');
  assert.equal(clockText(at(9, 5, 7, 42), 7, 2.5e-6), '09:05:07.0420025');
  assert.equal(clockText(at(9, 5, 59, 999), 3, 0.001), '09:06:00.000');
  assert.equal(clockFull(at(23, 59, 59, 999), 3, 0.002), '2026-12-24 00:00:00.001');
  assert.equal(clockText(NaN), '-'); assert.equal(clockFull(NaN), '');
  // every sample of a second gives its own time, in order
  const seen = new Set(); for (let i = 0; i < 400000; i += 1) seen.add(clockText(at(9, 5, 7, 42), 7, i / 400000));
  assert.equal(seen.size, 400000);
});
test('digits: ms at least, more when zoomed', () => {
  assert.deepEqual([1, 0.01, 1e-3, 1e-4, 2.5e-6, 1e-9].map(clockDigits), [3, 3, 3, 4, 6, 7]);
});
test('ticks: round times of day, in place', () => {
  const w = at(14, 3, 7, 250);
  let k = clockTicks(100, 110, 10, w);
  assert.equal(k.labels[0], '14:03:08'); assert.ok(Math.abs(k.t[0] - 100.75) < 1e-9); assert.equal(k.labels.length, 10);
  k = clockTicks(0, 60, 5, w); // 15 s steps
  assert.deepEqual(k.labels, ['14:03:15', '14:03:30', '14:03:45', '14:04:00']);
  k = clockTicks(0, 1800, 6, w); // 5 min
  assert.deepEqual(k.labels.slice(0, 2), ['14:05', '14:10']); assert.ok(Math.abs(k.t[0] - 112.75) < 1e-9);
  k = clockTicks(5, 5.0002, 8, w);
  assert.equal(k.labels[1], '14:03:07.25005'); assert.ok(Math.abs(k.t[1] - 5.00005) < 1e-10);
  k = clockTicks(0, 0.3, 6, at(23, 59, 59, 900)); // over midnight
  assert.ok(k.labels.includes('00:00:00.00') || k.labels.includes('00:00:00.0'), k.labels.join());
});
test('first sample of a file', () => {
  const h = { app: 'PowerAnalyzer', version: '0', unit: 'x', started: '2026-12-22T10:00:00.000Z', setV: null, limitA: null };
  const T = Date.parse(h.started);
  assert.equal(firstWall(h, 'capture-20261222-100000'), T);
  assert.equal(firstWall({ ...h, firstAt: '2026-12-22T10:00:01.500Z' }, 'trig-1'), T + 1500);
  assert.ok(Number.isNaN(firstWall(h, 'trig-100000')) && Number.isNaN(firstWall(h, 'kept-100000')), 'the time it was made is not its start');
  assert.equal(firstWall({ ...h, from: { name: 'capture-1', t0: 2, t1: 3 } }, 'x-crop'), T + 2000);
  assert.ok(Number.isNaN(firstWall({ ...h, from: { name: 'trig-1', t0: 2, t1: 3 } }, 'x-crop')));
  assert.ok(Number.isNaN(firstWall({ ...h, started: undefined }, 'a')) && Number.isNaN(firstWall(null, 'a')));
  assert.equal(startedOf({ ...h, firstAt: 'z' }), 'z'); assert.equal(startedOf(h), h.started);
});
test('date and time are written one way', () => {
  assert.equal(when(at(9, 5, 7, 900)), '2026-12-23 09:05:07');
  assert.equal(when(new Date(at(23, 59, 59)).toISOString()), '2026-12-23 23:59:59');
  assert.equal(when(undefined), '-'); assert.equal(when('no date'), '-');
});
