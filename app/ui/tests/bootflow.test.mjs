// The course of Repeat start-up against the demo unit and the real engine, and against a unit that stops in the middle.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { ROW } from '../src/engine/row.ts';
import { demoLink } from '../src/link/demo.ts';
import { runCommands } from '../src/state/seqmath.ts';
import { newFlow, runBoot } from '../src/state/bootflow.ts';
import { SPS } from '../src/state/bootmath.ts';

const pkg = fileURLToPath(new URL('../src/engine/wasm/pkg/', import.meta.url));
const skip = !existsSync(pkg + 'pa_wasm.js') && 'wasm pkg not built';
async function engine() {
  const m = await import(new URL('../src/engine/wasm/pkg/pa_wasm.js', import.meta.url).href);
  m.initSync({ module: readFileSync(pkg + 'pa_wasm_bg.wasm') });
  return m;
}

/** The demo unit as `Io`. `sent` collects the commands, `hook` may end it. */
async function rig(hook = () => null) {
  const m = await engine(), l = demoLink(''), sent = [];
  const send = async c => { sent.push(c); try { await l.scpi(c); return true; } catch { return false; } };
  let un = null;
  const io = {
    why: () => hook(),
    read: async () => ({ setV: +await l.scpi('VOLT?'), limit: +await l.scpi('CURR?'), output: await l.scpi('OUTP?') === '1', discharge: await l.scpi('OUTP:DISC?') === '1' }),
    arm: async (v, i, hold) => { for (const c of runCommands([{ shape: 'Hold', v, i, ramp: 0, hold, rec: false, stopA: null }], 1).slice(0, -1)) if (!await send(c)) return false; return true; },
    on: () => send('OUTP ON'),
    off: async () => { const ok = await send('OUTP OFF'); await send('SOUR:SEQ:STAT OFF'); return ok; },
    isOff: async () => await l.scpi('OUTP?') === '0',
    discharge: on => send(`OUTP:DISC ${on ? 'ON' : 'OFF'}`),
    tap: f => { un?.(); un = f ? l.onStream(f) : null; },
    engine: async () => new m.Processor(SPS, 1, 10, 0),
    sleep: ms => new Promise(r => setTimeout(r, ms)),
    now: () => performance.now(),
  };
  return { l, io, sent, m };
}
const SET = { runs: 3, on: 0.05, off: 0.1, discharge: true };

test('three runs: the output as set, off at the end, nothing of the settings written', { skip }, async () => {
  const { l, io, sent, m } = await rig(), runs = [];
  try {
    const note = await runBoot(io, newFlow(io), SET, { run: (r, raw) => runs.push({ r, raw }), at: () => {} });
    assert.equal(note, '');
    assert.equal(runs.length, 3);
    assert.equal(await l.scpi('OUTP?'), '0');
    assert.equal(await l.scpi('OUTP:DISC?'), '0');
    assert.equal(await l.scpi('VOLT?'), '3.300000');
    assert.equal(await l.scpi('CURR?'), '0.500000');
    assert.ok(!sent.some(c => /^(VOLT|CURR)/.test(c)), 'no setting written');
    assert.equal(sent.filter(c => c === 'OUTP ON').length, 3);
    for (const { r, raw } of runs) {
      assert.ok(r.peak > 1e-6 && r.charge > 0 && r.energy > 0);
      assert.ok(r.missing < 1e-3, `${r.missing}`);
      // the raw bytes alone give the same peak and charge
      const p = new m.Processor(SPS, 1, 10, 0), rows = new Float64Array(ROW * 4096);
      let peak = -Infinity, q = 0;
      for (const c of raw.chunks) {
        p.feed(c);
        for (let n; (n = p.takeLive(rows)) > 0;) for (let j = 0; j < n; j++) {
          const o = j * ROW, at = rows[o] - r.onset;
          if (at >= 0 && at < SET.on * SPS && rows[o + 12] > 0) { if (rows[o + 3] > peak) peak = rows[o + 3]; q += rows[o + 1] * rows[o + 12] + rows[o + 16]; }
        }
      }
      assert.equal(peak, r.peak);
      assert.ok(Math.abs(q / SPS - r.charge) < 1e-12);
    }
  } finally { l.close(); }
});
test('Stop in the middle: what is there stays, the output goes off', { skip }, async () => {
  const { l, io } = await rig(), runs = [], flow = newFlow(io);
  try {
    const note = await runBoot(io, flow, { ...SET, runs: 10, on: 0.2 }, { run: r => runs.push(r), at: (k, part) => { if (k === 2 && part === 'on') setTimeout(() => flow.stop('Stopped.'), 120); } });
    assert.equal(note, 'Stopped.');
    assert.equal(runs.length, 2);
    assert.equal(await l.scpi('OUTP?'), '0');
  } finally { l.close(); }
});
test('a fault during a run: that run is not kept, the output goes off', { skip }, async () => {
  let bad = null;
  const { l, io } = await rig(() => bad), runs = [];
  try {
    const note = await runBoot(io, newFlow(io), { ...SET, on: 0.2 }, { run: r => runs.push(r), at: (k, part) => { if (k === 1 && part === 'on') setTimeout(() => (bad = 'Stopped by a fault.'), 200); } });
    assert.equal(note, 'Stopped by a fault.');
    assert.equal(runs.length, 1);
    assert.equal(await l.scpi('OUTP?'), '0');
  } finally { l.close(); }
});
test('the output turned off by hand, a voltage changed, no voltage, no data, a refusal', { skip }, async () => {
  for (const [spoil, want] of [
    [io => { const on = io.on; io.on = async () => { await on(); setTimeout(() => void io.off(), 30); return true; }; }, 'The output was turned off.'],
    [(io, l) => { const off = io.off; let n = 0; io.off = async () => { const r = await off(); if (++n === 1) await l.scpi('VOLT 1'); return r; }; }, 'The voltage or the limit was changed.'],
    [io => { io.on = async () => true; }, 'The voltage did not rise.'],
    [io => { io.tap = () => {}; }, 'No data from the unit.'],
    [io => { io.arm = async () => false; }, 'Refused by the unit.'],
  ]) {
    const { l, io, sent } = await rig();
    try {
      await l.scpi('OUTP OFF');
      spoil(io, l);
      assert.equal(await runBoot(io, newFlow(io), { ...SET, on: 0.2 }, { run: () => {}, at: () => {} }), want);
      assert.ok(sent.includes('OUTP OFF') || want === 'No data from the unit.' || want === 'Refused by the unit.', `${want}: ${sent}`);
      assert.equal(await l.scpi('OUTP?'), '0');
    } finally { l.close(); }
  }
});
