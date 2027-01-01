// The firmware file and its way to the unit (src/update/pafw.ts, firmware.ts), against files made here.
import test from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { crcWords, readPafw } from '../src/update/pafw.ts';
import { follow, fwRun, goBack, install, LOST_MS } from '../src/update/firmware.ts';

function make(kinds = [1, 2, 5, 4, 3], version = '0.1.130+abc1234') {
  const parts = kinds.map((k, i) => ({ k, d: Buffer.alloc(700 + 4 * i, k), v: k === 4 ? '3' : k === 5 ? '' : version }));
  const head = Buffer.alloc(512);
  let off = 512;
  head.write('PAFW', 0); head.writeUInt32LE(1, 4); head.writeUInt32LE(parts.length, 12); head.write('SMU-MAIN-V1', 16); head.write(version, 32);
  const body = parts.map(({ k, d, v }, i) => {
    const at = 72 + 72 * i;
    head.writeUInt32LE(k, at); head.writeUInt32LE(off, at + 4); head.writeUInt32LE(d.length, at + 8); createHash('sha256').update(d).digest().copy(head, at + 16); head.write(v, at + 48);
    const p = Buffer.concat([d, Buffer.alloc((512 - d.length % 512) % 512)]);
    off += p.length; return p;
  });
  head.writeUInt32LE(off, 8);
  return seal(Buffer.concat([head, ...body]));
}
const ab = b => b.buffer.slice(b.byteOffset, b.byteOffset + b.length);
const seal = b => { b.writeUInt32LE(crcWords(new DataView(ab(b)), 508), 508); return b; };
const bad = async (b, why) => assert.rejects(readPafw(ab(b)), new RegExp(why));

test('a good file', async () => {
  const f = await readPafw(ab(make()));
  assert.equal(f.version, '0.1.130+abc1234');
  assert.deepEqual(f.parts.map(p => p.kind), ['display', 'main', 'pictures', 'loader', 'panel']);
  assert.equal(f.parts[3].version, '3');
});
test('the check value, as tools/image_pack.py makes it', () => assert.equal(crcWords(new DataView(new Uint8Array([0x31, 0x32, 0x33, 0x34]).buffer), 4), 3255374888));
test('damaged, cut and foreign files are refused', async () => {
  const g = make();
  await bad(Buffer.from('hello'), 'Not a firmware'); await bad(g.subarray(0, 600), 'cut short');
  for (let i = 0; i < 300; i++) { const b = Buffer.from(g), at = (i * 7919) % 512; b[at] ^= 1 << (i % 8); await assert.rejects(readPafw(ab(b))); }
  for (const at of [512, 1600, 2600]) { const b = Buffer.from(g); b[at] ^= 1; await bad(b, 'damaged'); }
  const o = Buffer.from(g); o.write('OTHER\0', 16); await bad(seal(o), 'another board');
  const n = Buffer.from(g); n.writeUInt32LE(2, 4); await bad(seal(n), 'too new');
  await bad(make([2, 5]), 'damaged'); await bad(make([1, 2]), 'damaged'); await bad(make([3, 3]), 'damaged');
  const many = Buffer.from(g); many.writeUInt32LE(4e9, 12); await bad(seal(many), 'damaged');
});

const st = (stage, o = {}) => ({ stage, what: 'main', pct: 50, err: '', fw: '0.1.124+old', panel: '0.1', loader: 2, back: '', hold: '', flash: 960, ...o });
/** A unit that answers what the list says, one entry a question; null = no answer. */
function unit(list, bytes) {
  const calls = [];
  let i = 0;
  return { calls, call: async (path, method) => { if (method === 'POST') { calls.push(path); return st('ready'); } const s = list[Math.min(i++, list.length - 1)]; if (!s) throw new Error('gone'); return s; },
    put: async (b, on) => { on(100); return { size: b.byteLength, sha256: createHash('sha256').update(Buffer.from(b)).digest('hex') }; } };
}
const fast = async () => {};
test('a whole update over the restart', async () => {
  const b = ab(make()), f = await readPafw(b), v = f.version;
  const steps = new Set(), last = {}, un = fwRun.subscribe(r => { if (r.step) { steps.add(r.step); last[r.step] = r.pct; } });
  const u = unit([st('check'), st('ready'), st('copy'), st('restart'), null, null, null, st('trial', { fw: v }), st('panel', { fw: v, what: 'panel' }), st('restart', { fw: v, what: 'panel' }), st('trial', { fw: v, what: 'panel' }), st('done', { fw: v, what: 'panel' })]);
  await install(u, b, f, 3, fast); un();
  assert.deepEqual(u.calls, ['/check', '/start/3']);
  assert.equal(fwRun.peek().done, `Firmware ${v} runs.`);
  assert.deepEqual([...steps], ['Sending', 'Checking', 'Copying', 'Installing, see the unit', 'Checking the new firmware', 'Front panel: copying', 'Front panel: restarting', 'Front panel: checking']);
  for (const k of ['Sending', 'Checking', 'Copying', 'Checking the new firmware']) assert.equal(last[k], 100, `${k} left at ${last[k]} %`);
});
const ends = async (list, want, now) => { fwRun.value = { busy: true, step: 'Copying', pct: 0, done: '', err: '' }; await follow(unit(list), want, fast, now); return fwRun.peek(); };
test('gone in the middle of the copy: never 100 %', async () => {
  const seen = [], un = fwRun.subscribe(r => seen.push(`${r.step} ${r.pct}`));
  fwRun.value = { busy: true, step: 'Copying', pct: 0, done: '', err: '' };
  await follow(unit([st('copy', { pct: 47 }), null, st('idle')]), '9.9.9', fast); un();
  assert.ok(seen.includes('Copying 47') && !seen.includes('Copying 100'), seen.join(', '));
  assert.match(fwRun.peek().err, /restarted before the end/);
});
test('a front panel update cut by a power loss is no success', async () => {
  const r = await ends([st('copy', { what: 'panel', panel: '0.2' }), null, null, st('idle', { panel: '0.2' })], '');
  assert.equal(r.done, ''); assert.match(r.err, /restarted before the end/);
  // Another page has read the end already: the new version tells.
  assert.match((await ends([st('trial', { what: 'panel', panel: '0.2' }), st('idle', { panel: '0.3' })], '')).done, /Front panel/);
});
test('how it ends when it goes wrong', async () => {
  assert.equal((await ends([st('failed', { err: 'New firmware did not start. The old one is back.' })], 'x')).err, 'New firmware did not start. The old one is back.');
  assert.equal((await ends([st('failed', { what: 'panel', err: 'New firmware did not start. The old one is back.' })], '')).err, 'Front panel: New firmware did not start. The old one is back.');
  assert.equal((await ends([null, st('done')], '0.1.130+abc')).err, 'The unit runs 0.1.124+old, not 0.1.130+abc.');
  let t = 0;
  assert.match((await ends([null], 'x', () => (t += LOST_MS / 4))).err, /does not answer/);
  assert.equal(fwRun.peek().busy, false);
});
test('a refusal of the unit is told', async () => {
  const b = ab(make()), f = await readPafw(b), u = unit([st('ready')]);
  u.call = async (p, m) => { if (p.startsWith('/start')) throw new Error('Output is on.'); return st('ready'); };
  fwRun.value = { busy: false, step: '', pct: null, done: '', err: '' };
  await install(u, b, f, 1, fast);
  assert.equal(fwRun.peek().err, 'Output is on.');
});

test('going back: the unit restarts before its answer is out, that is no error; a refusal is one', async () => {
  const gone = Object.assign(new Error('signal is aborted without reason'), { name: 'AbortError' });
  let n = 0;
  const way = { call: async (path) => {
    if (path === '/back') throw gone;
    if (++n < 3) throw new TypeError('Failed to fetch');
    return { ok: true, stage: 'done', what: 'main', pct: 0, err: '', fw: '0.1.1', panel: '0.1', loader: 3, back: '', hold: '' };
  } };
  await goBack(way, '0.1.1');
  assert.equal(fwRun.peek().err, ''); assert.match(fwRun.peek().done, /0\.1\.1/);
  await goBack({ call: async () => { throw new Error('Output is on.'); } }, '0.1.1');
  assert.equal(fwRun.peek().err, 'Output is on.');
});
