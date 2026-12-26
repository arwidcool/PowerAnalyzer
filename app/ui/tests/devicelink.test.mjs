import test from 'node:test';
import assert from 'node:assert/strict';

let socks = [], caps = 'BATT,SEQ';
const turn = () => new Promise(r => setImmediate(r)), stream = async () => { for (let i = 0; i < 20 && !socks[1]; i++) await turn(); return socks[1]; };
class Fake {
  static OPEN = 1;
  readyState = 0; closed = false;
  constructor(url) { this.url = url; socks.push(this); }
  open() { this.readyState = 1; this.onopen?.(); }
  /** The word list, asked before the stream opens. `caps` null: firmware without it. */
  send(line) { if (/^SYST:CAP\?;\*STB\?$/.test(line)) setImmediate(() => this.onmessage({ data: caps === null ? '4' : `${caps};0` })); else if (line === 'SYST:ERR?') setImmediate(() => this.onmessage({ data: '-113,"Undefined header"' })); }
  close() { this.closed = true; this.readyState = 3; }
}
globalThis.WebSocket = Fake;
const { deviceLink } = await import('../src/link/device.ts');
const settled = async p => { let s = 'waiting'; p.then(() => (s = 'open'), e => (s = e.message)); await new Promise(r => setImmediate(r)); return () => s; };

test('no link until the stream is open too, and a slow one keeps its place', async t => {
  t.mock.timers.enable({ apis: ['setTimeout'] });
  socks = [];
  const s = await settled(deviceLink('u'));
  socks[0].open();
  await stream();
  t.mock.timers.tick(7000);
  await new Promise(r => setImmediate(r));
  assert.equal(s(), 'waiting');
  assert.ok(socks.every(x => !x.closed));
  socks[1].open();
  await turn(); await turn();
  assert.equal(s(), 'open');
});

test('a stream that never opens is an error, both sockets closed', async t => {
  t.mock.timers.enable({ apis: ['setTimeout'] });
  socks = [];
  const s = await settled(deviceLink('u'));
  socks[0].open();
  await stream();
  t.mock.timers.tick(12001);
  await turn(); await turn();
  assert.equal(s(), 'No live stream from the unit.');
  assert.ok(socks.every(x => x.closed));
});

test('a stream the unit refuses is in use by another page, a try can be short', async t => {
  t.mock.timers.enable({ apis: ['setTimeout'] });
  socks = []; let s = await settled(deviceLink('u')); socks[0].open(); (await stream()).onerror(); await turn(); await turn();
  assert.equal(s(), 'The unit is open in another page.'); assert.ok(socks.every(x => x.closed));
  socks = []; s = await settled(deviceLink('u', undefined, 2000)); t.mock.timers.tick(2001); await turn(); await turn();
  assert.equal(s(), 'No link to the unit.');
});

test('a stream the unit closes is lost once, one we close is not', async () => {
  for (const ours of [false, true]) {
    socks = [];
    const p = deviceLink('u'); socks[0].open(); (await stream()).open();
    const l = await p; let n = 0; l.onLost(() => n++);
    const theirs = socks[1].onclose;
    if (ours) { l.close(); assert.equal(socks[1].onclose, null); } else { theirs(); l.close(); }
    assert.equal(n, ours ? 0 : 1);
  }
});

test('up to 5 frames a message when the unit has it, one a message when not or when it does not answer', async t => {
  for (const [list, path] of [['BATT,WSGROUP,UNZERO', 'stream5'], ['BATT,WSGROUPS', 'stream'], [null, 'stream']]) {
    socks = []; caps = list; const p = deviceLink('u'); socks[0].open(); (await stream()).open(); (await p).close();
    assert.equal(socks[1].url, `ws://u/ws/${path}`, String(list));
  }
  caps = 'BATT,SEQ'; t.mock.timers.enable({ apis: ['setTimeout'] }); socks = [];
  const p = deviceLink('u'); socks[0].send = () => {}; socks[0].open(); await turn(); assert.equal(socks.length, 1);
  t.mock.timers.tick(3001); (await stream()).open(); (await p).close(); assert.equal(socks[1].url, 'ws://u/ws/stream');
});

/** A unit that answers as the firmware does. `drives` false: a second page, whose lines may only ask. */
async function talk(drives) {
  socks = [];
  const p = deviceLink('u'); socks[0].open(); (await stream()).open();
  const l = await p, w = socks[0]; let err = '0,"No error"', volt = '3.300000';
  w.send = line => {
    const out = [], c = line.split(';');
    if (!drives && c.some(x => !x.includes('?'))) { err = '-203,"another page drives the unit"'; return; }
    for (const x of c) {
      if (x === 'SYST:ERR?') { out.push(err); err = '0,"No error"'; }
      else if (x === '*STB?') out.push(err[0] === '0' ? '0' : '4'); else if (x === '*OPC?') out.push('1'); else if (x === 'VOLT?') out.push(volt);
      else if (x.startsWith('VOLT ')) volt = Number(x.slice(5)).toFixed(6); else err = '-113,"Undefined header"';
    }
    if (out.length) setImmediate(() => w.onmessage({ data: out.join(';') }));
  };
  return l;
}
test('a line of settings and questions the unit drops whole does not shift the answers after it', async () => {
  const l = await talk(false);
  const [a, b, c] = await Promise.allSettled([l.scpi('VOLT 1;VOLT?'), l.scpi('VOLT?'), l.scpi('NONE?;*OPC?;SYST:ERR?')]);
  assert.equal(a.reason?.message, 'another page drives the unit.'); assert.equal(b.value, '3.300000'); assert.equal(c.value, '1;-113,"Undefined header"');
  await assert.rejects(l.scpi('VOLT 1'), { message: 'another page drives the unit.' }); assert.equal(await l.scpi('VOLT?'), '3.300000');
});
test('a refused question never makes the setting sent behind it look refused', async () => {
  const l = await talk(true);
  const [a, b, c, d] = await Promise.allSettled([l.scpi('NONE?'), l.scpi('VOLT 2'), l.scpi('VOLT?'), l.scpi('NONE 1')]);
  assert.equal(a.reason?.message, 'Undefined header.'); assert.equal(b.status, 'fulfilled'); assert.equal(c.value, '2.000000');
  assert.equal(d.reason?.message, 'Undefined header.');
  const late = l.scpi('NONE?').catch(e => e.message); await null;
  assert.equal(await l.scpi('VOLT 3'), ''); assert.equal(await late, 'Undefined header.');
});
test('settings and questions in one line where the page drives', async () => {
  const l = await talk(true);
  const [a, b] = await Promise.all([l.scpi('VOLT 1;VOLT?'), l.scpi('VOLT?')]);
  assert.equal(a, '1.000000'); assert.equal(b, '1.000000');
});
test('a question that is answered is one line, no error queue', async () => {
  const l = await talk(true), sent = [], w = socks[0], send = w.send;
  w.send = x => { sent.push(x); send(x); };
  assert.equal(await l.scpi('VOLT?;VOLT?'), '3.300000;3.300000');
  assert.deepEqual(sent, ['VOLT?;VOLT?;*STB?']);
  await assert.rejects(l.scpi('NONE?'), { message: 'Undefined header.' });
  assert.deepEqual(sent.slice(1), ['NONE?;*STB?', 'SYST:ERR?']);
});
test('questions side by side, one refused, settings between: each gets its own answer', async () => {
  const l = await talk(true);
  const r = await Promise.allSettled([l.scpi('VOLT?'), l.scpi('NONE?'), l.scpi('VOLT?'), l.scpi('VOLT 5'), l.scpi('VOLT?'), l.scpi('NONE?'), l.scpi('NONE 2'), l.scpi('VOLT?')]);
  assert.deepEqual(r.map(x => x.value ?? x.reason?.message), ['3.300000', 'Undefined header.', '3.300000', '', '5.000000', 'Undefined header.', 'Undefined header.', '5.000000']);
});

test('a changed setting is told, and never taken for an answer', async () => {
  socks = []; caps = 'BATT,NOTIFY'; const sent = [], was = Fake.prototype.send;
  Fake.prototype.send = function (l) { sent.push(l); if (l !== 'NOTIFY' && !l.startsWith('VOLT?')) was.call(this, l); };
  try {
    const p = deviceLink('u'); await turn(); socks[0].open(); (await stream()).open(); const l = await p;
    assert.ok(sent.includes('NOTIFY'));
    let told = 0; l.onChange(() => told++);
    const a = l.scpi('VOLT?'); await turn();
    socks[0].onmessage({ data: '!' }); socks[0].onmessage({ data: '5.000000;0' });
    assert.equal(await a, '5.000000'); assert.equal(told, 1); l.close();
  } finally { Fake.prototype.send = was; caps = 'BATT,SEQ'; }
});
