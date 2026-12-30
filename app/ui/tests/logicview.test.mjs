// What the logic lines and the decoder say: groups of lines, the pulse under the pointer to the sample, messages as rows.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import * as V from '../src/state/logicview.ts';
import { DEC_DEF, K } from '../src/state/logicmath.ts';
import { messages } from '../src/state/busmsg.ts';

const uart = (tx, rx) => ({ ...DEC_DEF, uart: { ...DEC_DEF.uart, tx, rx } });
test('lines read for the pins chosen', () => {
  assert.equal(V.groupFor(DEC_DEF), 'UART'); assert.equal(V.groupFor({ ...DEC_DEF, proto: 'SPI' }), 'SPI');
  assert.equal(V.groupFor(uart(2, 3)), 'SPI'); assert.equal(V.groupFor(uart(-1, 4)), 'I2C');
  assert.equal(V.groupFor(uart(3, 6)), null);
  assert.equal(V.readAs(uart(2, 3), 'SPI'), 'UART'); assert.equal(V.readAs(DEC_DEF, 'SPI'), 'SPI'); assert.equal(V.readAs(DEC_DEF, 'UART'), 'UART');
  assert.deepEqual([0, 3, 4, 5, 6, 7].map(V.groupOf), ['SPI', 'SPI', 'I2C', 'I2C', 'UART', 'UART']);
  assert.deepEqual(V.wires(uart(-1, 7)), [{ pin: 7, to: 'TX' }]);
});

test('the port is 2 x 5 as on the unit', () => {
  assert.deepEqual(V.PORT.map(p => p.pin), [1, 2, 3, 4, 5, 6, 7, 8, 9, 10]);
  for (const p of V.PORT) assert.equal(p.row, p.pin % 2 ? 'lower' : 'upper');
  // The manual's drawing and table: the two rows read from the left.
  const row = r => V.PORT.filter(p => p.row === r).sort((a, b) => V.pinAt(a).x - V.pinAt(b).x).map(p => V.sigName(p.sig));
  assert.deepEqual(row('upper'), ['D7', 'D1', 'D3', 'D5', 'VCC_EXT']);
  assert.deepEqual(row('lower'), ['D6', 'D0', 'D2', 'D4', 'GND']);
});
test('the drawing places the pins as the table has them', () => {
  const at = V.PORT.map(V.pinAt);
  assert.equal(new Set(at.map(q => `${q.x},${q.y}`)).size, 10);
  V.PORT.forEach((p, i) => { assert.equal(at[i].x, at[0].x + p.col * V.PORT_AT.dx); assert.ok(p.row === 'upper' ? at[i].y < at[0].y : at[i].y === at[0].y); });
  assert.ok(at[0].x === Math.min(...at.map(q => q.x)), 'pin 1 at the left');
});
test('each bus lights its pins and names where they go', () => {
  const lit = d => V.portPins(V.wires(d)).filter(p => p.to).map(p => `${p.pin} ${p.name} ${p.to}`);
  const power = ['9 GND GND', '10 VCC_EXT supply'];
  assert.deepEqual(lit(DEC_DEF), ['1 D6 RX', '2 D7 TX', ...power]);
  assert.deepEqual(lit({ ...DEC_DEF, proto: 'I2C' }), ['7 D4 SDA', '8 D5 SCL', ...power]);
  assert.deepEqual(lit({ ...DEC_DEF, proto: 'SPI' }), ['3 D0 CS', '4 D1 SCK', '5 D2 MISO', '6 D3 MOSI', ...power]);
  assert.deepEqual(lit(uart(-1, 3)), ['6 D3 TX', ...power]);
  assert.deepEqual(lit(uart(2, 2)), ['5 D2 RX/TX', ...power]);
});
test('the Send view names the same pins', () => {
  assert.deepEqual(V.sendWires('UART'), [{ pin: 6, to: 'RX' }, { pin: 7, to: 'TX' }]);
  assert.deepEqual(V.sendWires('I2C'), [{ pin: 4, to: 'SDA' }, { pin: 5, to: 'SCL' }]);
  assert.deepEqual(V.sendWires('SPI').map(x => x.to), ['CS', 'SCK', 'MISO', 'MOSI']);
});

/** An engine over a list of changes [sample, levels], as Track::columns gives them. */
function engine(ch, end) {
  const at = s => { let v = -1; for (const [t, l] of ch) if (t <= s) v = l; return v; };
  return (from, per, n) => {
    const o = { from, per, high: new Uint8Array(n), low: new Uint8Array(n), flag: new Uint8Array(n) };
    for (let c = 0; c < n; c++) for (let s = Math.ceil(from + c * per); s < from + (c + 1) * per; s++) { const v = s < 0 || s >= end ? -1 : at(s); if (v < 0) o.flag[c] = 2; else { o.high[c] |= v; o.low[c] |= ~v; } }
    return o;
  };
}
test('the pulse under the pointer is measured to the sample', async () => {
  // D7 high from 1003 to 1211, again at 1420. D6 stays low.
  const cols = engine([[0, 0], [1003, 128], [1211, 0], [1420, 128]], 4000), get = async (from, n) => cols(from, 1, n);
  for (const per of [1, 7.3, 50, 90]) {
    const v = cols(0, per, Math.floor(4000 / per));
    assert.deepEqual(await V.pulseAt(v, 7, 1100, get), { pin: 7, high: true, a: 1003, b: 1211, c: 1420 }, `${per} a column`);
    assert.deepEqual(await V.pulseAt(v, 7, 1300, get), { pin: 7, high: false, a: 1211, b: 1420, c: null }, `${per} a column`);
    // right at the edges
    assert.equal((await V.pulseAt(v, 7, 1003, get)).a, 1003); assert.equal((await V.pulseAt(v, 7, 1002, get)).b, 1003);
  }
  assert.deepEqual(await V.pulseAt(cols(0, 50, 80), 6, 1100, get), { pin: 6, high: false, a: null, b: null, c: null });
  assert.equal(await V.pulseAt(cols(3900, 10, 20), 7, 4050, get), null);   // no samples there
  assert.equal(await V.pulseAt(cols(0, 90, 44), 7, 1010, async () => null), null);   // the engine is gone, the column holds both levels
});
test('pulse in words', () => {
  assert.equal(V.pulseText({ pin: 7, high: true, a: 1000, b: 1021, c: 1042 }), 'High 52.5 µs, period 105 µs, 9.52 kHz');
  assert.equal(V.pulseText({ pin: 7, high: false, a: 0, b: 417, c: null }), 'Low 1.0425 ms');
  assert.equal(V.pulseText({ pin: 7, high: false, a: null, b: 417, c: null }), 'Low');
  assert.equal(V.gapText(0), '0 µs'); assert.equal(V.gapText(1e-5), '10 µs'); assert.equal(V.gapText(2), '2 s');
});
test('columns between two samples hold the level before', () => {
  // Four columns a sample: levels 1, 1, 0, 1. A change leaves both levels in its column.
  const v = { per: 0.25, high: new Uint8Array(16), low: new Uint8Array(16), flag: new Uint8Array(16) };
  const put = (c, h, l) => { v.high[c] = h; v.low[c] = l; };
  put(0, 1, 254); put(4, 1, 254); put(8, 1, 255); put(12, 1, 255);
  V.holdCols(v);
  assert.deepEqual([...Array(16).keys()].map(c => V.colLevel(v, 0, c)), [1, 1, 1, 1, 1, 1, 1, 1, 2, 0, 0, 0, 2, 1, 1, 1]);
  assert.equal(V.colLevel(v, 0, 16), -1);
});
test('nothing changes', () => {
  const c = engine([[0, 0xc0], [500, 0x40]], 1000);
  assert.equal(V.still(c(0, 10, 100), 0xc0), false); assert.equal(V.still(c(0, 10, 100), 0x40), true); assert.equal(V.still(c(600, 10, 40), 0xc0), true);
  assert.equal(V.still(c(900, 10, 100), 0xc0), false);   // most of it has no samples
});
test('messages as rows', () => {
  const row = (t, s, lane = 1, err = 0) => [...s].flatMap((x, i) => [t + i * 10, t + i * 10 + 9, K.Data, lane, x.charCodeAt(0), err]);
  const u = V.msgRows(messages('UART', Float64Array.from([...row(0, 'hi\r\n'), ...row(100, 'x', 0, 2)]), 1e6, false));
  assert.deepEqual(u.map(r => [r.lane, r.main, r.side, r.err]), [[1, 'hi', '68 69 0D 0A', ''], [0, 'x', '78', 'Parity']]);
  const i2c = [0, 1, K.Start, 0, 0, 0, 1, 9, K.AddrW, 0, 0x50, 0, ...row(10, 'log', 0), 40, 41, K.Stop, 0, 0, 0];
  assert.deepEqual(V.msgRows(messages('I2C', Float64Array.from(i2c), 1e6, false)).map(r => [r.main, r.side]), [['50 write 6C 6F 67', 'log']]);
  const spi = [0, 8, K.Data, 0, 0x9f, 128, 0, 8, K.Data, 1, 0xff, 128];
  assert.deepEqual(V.msgRows(messages('SPI', Float64Array.from(spi), 1e6, false)).map(r => [r.lane, r.main, r.side]), [[0, '9F', ''], [1, 'FF', '']]);
  assert.equal(V.errCount(row(0, 'ab', 1, 1)), 2); assert.equal(V.errCount(Float64Array.from([0, 1, 0, 0, 0, 128])), 0);
});
test('settings in short', () => {
  assert.equal(V.shortSet(DEC_DEF), '8N1'); assert.equal(V.shortSet({ ...DEC_DEF, proto: 'SPI' }), 'Mode 0, MSB'); assert.equal(V.shortSet({ ...DEC_DEF, proto: 'I2C' }), '');
});
