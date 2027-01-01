// A stop waits for a start that is still opening its file. Nothing in that start may wait for the stop: both would stand still for ever.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { built, state } from './app.mjs';
import { disk, wait } from './recdisk.mjs';

const need = { skip: !built && 'wasm pkg not built', timeout: 30_000 };
const unit = { id: 1, kind: 'device', where: 'x', onStream: () => () => {}, close() {}, async scpi() { return ''; } };
/** Done within 3 s, else it stands still. */
const ends = (p, what) => { let t; return Promise.race([p, new Promise((_, no) => { t = setTimeout(() => no(new Error(`${what} stands still`)), 3000); })]).finally(() => clearTimeout(t)); };
async function parts() {
  await state();
  const S = await import('../src/state/stream.ts'), R = await import('../src/state/record.ts'), U = await import('../src/state/unit.ts');
  S.link.value = unit; return { S, R, U };
}
/** A new recording starts, stops and leaves no file open. */
async function works(R, what) {
  const files = disk();
  await ends(R.startRecording(true), `${what}: the next start`); assert.ok(R.rec.value, `${what}: ${R.recError.value}`);
  await ends(R.stopRecording(), `${what}: the next stop`); await wait();
  assert.equal(R.rec.value, null, what); assert.ok(files.length && files.every(f => !f.open), what);
}

test('a start that failed: the stop after it ends, and the next recording works', need, async () => {
  const { R } = await parts();
  const real = URL.createObjectURL; URL.createObjectURL = () => 'blob:x';
  try {
    // the disk refuses at each step: the folder, the file, the writer
    for (const step of ['dir', 'file', 'writer']) {
      const no = async () => { await wait(); throw new Error('no space'); };
      const dir = { getDirectoryHandle: async () => dir, getFileHandle: step === 'file' ? no : async () => ({ createWritable: no, getFile: no }), async *values() {}, async *entries() {} };
      Object.defineProperty(globalThis.navigator, 'storage', { configurable: true, value: { getDirectory: step === 'dir' ? no : async () => dir, estimate: async () => ({}), persist: async () => true } });
      const a = R.startRecording(true); await new Promise(r => setTimeout(r, 2));
      await ends(Promise.all([a, R.stopRecording()]), step); await ends(R.stopRecording(), `${step}, stopped again`);
      assert.equal(R.rec.value, null, step);
      await works(R, step);
    }
  } finally { URL.createObjectURL = real; }
});
test('a disk that fails while the recording is being opened', need, async () => {
  const { R } = await parts(), files = disk(), dir = await navigator.storage.getDirectory(), get = dir.getFileHandle;
  dir.getFileHandle = async n => { const f = await get(n); return { ...f, async createWritable() { const w = await f.createWritable(); return { ...w, async write() { throw new Error('disk full'); } }; } }; };
  await ends(R.startRecording(true), 'start'); await ends(R.stopRecording(), 'stop'); await wait(); await wait();
  assert.equal(R.rec.value, null); assert.match(R.recError.value ?? '', /disk full/); assert.ok(files.every(f => !f.open));
  await works(R, 'after it');
});
test('a timed recording of 0 s ends by itself', need, async () => {
  const { R } = await parts(), files = disk(), was = [R.recMode.value, R.recLength.value];
  R.recMode.value = 'timed'; R.recLength.value = 0;
  try {
    await ends(R.startRecording(), 'start');
    await ends((async () => { while (R.rec.value || files.some(f => f.open)) await wait(); })(), 'its own stop');
    assert.equal(files.length, 1);
  } finally { [R.recMode.value, R.recLength.value] = was; }
  await works(R, 'after it');
});
test('a fault, a lost link or a stop from a listener in the middle of the opening', need, async () => {
  const { S, R, U } = await parts(), { effect } = await import('@preact/signals');
  for (const what of ['fault', 'link', 'listener']) {
    const files = disk(); S.link.value = unit;
    let asked = null;
    const off = effect(() => { if (R.rec.value && what === 'listener') asked ??= R.stopRecording(); });
    const a = R.startRecording(true); await new Promise(r => setTimeout(r, 5));
    if (what === 'fault') { U.unit.value = { ...U.unit.value, faults: '1,"over_current"', output: false }; assert.ok(U.faultList.value.length); asked = R.stopRecording(); }
    if (what === 'link') { S.disconnect(); asked = R.stopRecording(); }
    await ends(a, `${what}: start`); assert.ok(asked || what !== 'listener'); await ends(asked, `${what}: stop`); off(); await wait();
    assert.equal(R.rec.value, null, what); assert.ok(files.every(f => !f.open), what);
    U.unit.value = { ...U.unit.value, faults: '0' }; S.link.value = unit;
    await works(R, what);
  }
});
