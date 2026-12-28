// The unit's own transfers as bytes with times: the answers of the unit, and where every byte lies.
import test from 'node:test';
import assert from 'node:assert/strict';
const B = await import('../src/state/busownmath.ts'), M = await import('../src/state/busmsg.ts'), L = await import('../src/state/logicmath.ts');
const set = L.SEND_DEF, rows = a => Array.from({ length: a.length / 6 }, (_, i) => a.slice(i * 6, i * 6 + 6)), txt = (bus, a, hex = true) => M.messages(bus, Float64Array.from(a), Infinity, hex);
test('answers of the unit', () => {
  const t = B.readTimes('7,3,3000,0,0,0,2000,0,0,0'); assert.deepEqual(t, { run: 7, n: 3, at: [[3000, 0, 0, 0], [2000, 0, 0, 0]] });
  assert.deepEqual(B.newTimes(t, 1), [[2000, 0, 0, 0], [3000, 0, 0, 0]]); assert.deepEqual(B.newTimes(t, 0)[0], null); assert.deepEqual(B.newTimes(t, 3), []);
  assert.equal(B.newTimes(t, 9).length, 3);   // the unit started again
  assert.equal(B.readTimes('7,1,5'), null); assert.equal(B.readTimes('x'), null);
  assert.deepEqual(B.readTimed('0,1,7,2,2,500,1,900,414243'), { lost: 0, bad: 1, run: 7, pieces: [{ n: 2, at: 500 }, { n: 1, at: 900 }], bytes: [65, 66, 67] });
  assert.deepEqual(B.readTimed('0,0,7,0,').bytes, []); assert.throws(() => B.readTimed('0,0,7,1,2,ZZ'));
});
test('UART: 10 bits a byte at 115200, sent and received', () => {
  const len = 10 * 400000 / 115200, a = B.sentItems('UART', [1000, NaN, NaN, NaN], 115200, set, [72, 105], null), r = rows(a);
  assert.equal(r[0][0], 1000); assert.ok(Math.abs(r[1][1] - (1000 + 2 * len)) < 1e-6);
  assert.equal(txt('UART', a, false)[0].text, 'Hi');
  const g = rows(B.gotItems([72, 105, 33], [{ n: 2, at: 2000 }, { n: 1, at: 2010 }], len));
  assert.ok(Math.abs(g[1][1] - 2000) < 1e-6); assert.equal(g[0][3], 1);
  assert.ok(g[2][0] >= g[1][1] - 1e-6 && g[2][1] >= g[2][0]);   // never over the one in front
});
test('SPI: both lanes, a message for each transfer', () => {
  const a = B.sentItems('SPI', [100, NaN, NaN, NaN], 1e6, set, [0x9f, 0], [0xff, 0xef]), m = txt('SPI', a);
  assert.equal(m.length, 1); assert.equal(m[0].text, 'MOSI 9F 00  MISO FF EF'); assert.ok(Math.abs(rows(a)[3][1] - (100 + 16 * 0.4)) < 1e-9);
});
test('I2C: write then read, only an address without an answer', () => {
  const a = B.sentItems('I2C', [1000, 1050, 1200, 1300], 100000, set, [0x10], [1, 2], 0x50), m = txt('I2C', a);
  assert.equal(m.length, 1); assert.equal(m[0].text, '50 write 10, 50 read 01 02'); assert.equal(m[0].t0, 1000);
  const r = rows(a); for (let i = 1; i < r.length; i++) assert.ok(r[i][0] >= r[i - 1][0], `item ${i}`);
  const n = txt('I2C', B.sentItems('I2C', [1000, NaN, NaN, NaN], 100000, set, [0], null, 0x3c, true)); assert.equal(n[0].err, 'No answer'); assert.equal(n[0].text, '3C write');
  assert.equal(txt('I2C', B.sentItems('I2C', [1000, NaN, NaN, 1100], 100000, set, [], [7], 0x48))[0].text, '48 read 07');
});
