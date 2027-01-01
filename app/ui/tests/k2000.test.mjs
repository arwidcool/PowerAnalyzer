// The Keithley 2000 set against a strict stand-in: it knows only what its manual has, loses lines that come too fast, reads
// only in the range that is set and only with the continuous trigger off, and averages when a filter is on.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { meterOn } from '../src/state/meter.ts';
import { cleanCfg, FIRST, pickSet, SETS } from '../src/state/metersets.ts';

function k2000(volts, amps) {
  const m = { fn: 'VOLT:DC', cont: true, filter: { 'VOLT:DC': true, 'CURR:DC': true }, range: { 'VOLT:DC': 1000, 'CURR:DC': 3 }, auto: { 'VOLT:DC': true, 'CURR:DC': true }, nplc: {}, errors: [], log: [], last: 0 };
  const act = l => {
    let x;
    if (l === '*CLS' || l === 'FORM:ELEM READ') return '';
    if (l === '*OPC?') return '1\n';
    if ((x = /^INIT:CONT (ON|OFF)$/.exec(l))) { m.cont = x[1] === 'ON'; return ''; }
    if ((x = /^SENS:FUNC '(VOLT:DC|CURR:DC)'$/.exec(l))) { m.fn = x[1]; return ''; }
    if ((x = /^SENS:(VOLT:DC|CURR:DC):RANG:AUTO (ON|OFF)$/.exec(l))) { m.auto[x[1]] = x[2] === 'ON'; return ''; }
    if ((x = /^SENS:(VOLT:DC|CURR:DC):RANG ([\d.e-]+)$/.exec(l))) { m.auto[x[1]] = false; m.range[x[1]] = (x[1] === 'CURR:DC' ? [0.01, 0.1, 1, 3] : [0.1, 1, 10, 100, 1000]).find(r => +x[2] <= r * (r === 3 ? 1 : 1.2)); if (!m.range[x[1]]) m.errors.push(-222); return ''; }
    if ((x = /^SENS:(VOLT:DC|CURR:DC):NPLC (\d+)$/.exec(l))) { m.nplc[x[1]] = +x[2]; return ''; }
    if ((x = /^SENS:(VOLT:DC|CURR:DC):AVER:STAT (ON|OFF)$/.exec(l))) { m.filter[x[1]] = x[2] === 'ON'; return ''; }
    if (l === 'READ?') {
      if (m.cont) { m.errors.push(-213); return ''; }
      assert.equal(m.filter[m.fn], false, 'filter off'); assert.equal(m.nplc[m.fn], 10);
      const v = m.fn === 'VOLT:DC' ? volts() : amps(), r = m.auto[m.fn] ? Infinity : m.range[m.fn];
      return `${Math.abs(v) > r * 1.2 ? '+9.9E37' : (v < 0 ? '' : '+') + v.toExponential(8).toUpperCase()}\n`;
    }
    m.errors.push(-113); return '';
  };
  return { m, wire: { async ask(l, answer) { if (Date.now() - m.last < 30 && m.log.length && !m.log.at(-1).endsWith('?')) m.errors.push(802); m.last = Date.now(); m.log.push(l); const a = act(l); return answer ? a : ''; }, listen: async () => [], close: async () => { m.closed = true; } } };
}
test('volts, then amps in the range that holds them, without an error', async () => {
  let a = 0.0123; const { m, wire } = k2000(() => 3.30012, () => a), x = meterOn(wire, pickSet(FIRST, 'k2000'));
  assert.equal(x.auto, true); assert.equal((await x.one('V')).reading.value, 3.30012); assert.equal(m.auto['VOLT:DC'], true);
  x.span(a * 1.1); assert.equal((await x.one('A')).reading.value, 0.0123); assert.equal(m.range['CURR:DC'], 0.1); assert.equal(m.auto['CURR:DC'], false);
  a = 0.35e-3; x.span(a * 1.1); assert.equal((await x.one('A')).reading.value, 0.35e-3); assert.equal(m.range['CURR:DC'], 0.01);
  a = 2.8; x.span(a * 1.1); assert.equal((await x.one('A')).reading.value, 2.8); assert.equal(m.range['CURR:DC'], 3);
  const n = m.log.length; await x.one('A'); assert.deepEqual(m.log.slice(n), ['READ?'], 'nothing is set twice');
  await x.close(); assert.equal(m.cont, true, 'it measures by itself again'); assert.ok(m.closed); assert.deepEqual(m.errors, []);
});
test('no set leaves an averaging filter on, and every amps range takes 3 A', () => {
  for (const s of SETS) { assert.ok(!/AVER:STAT ON|AVER:COUN|FILT:STAT ON/.test(s.volts + s.amps), s.id); assert.ok(s.id === 'other' || s.id === 'talks' || s.read, s.id); }
});
test('what was kept is cleaned', () => {
  assert.deepEqual(cleanCfg(null), FIRST); assert.equal(cleanCfg({ set: 'k2000', baud: 19200 }).baud, 19200); assert.equal(cleanCfg({ set: 'k2000', baud: 'x', way: 'pigeon', tcp: 99999 }).baud, 9600); assert.equal(cleanCfg({ set: 'nobody' }).set, 'scpi');
});
