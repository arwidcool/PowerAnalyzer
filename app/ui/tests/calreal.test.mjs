// The whole calibration against the firmware's own code: PA_CALUNIT names the program built from firmware/main-h417/test/calunit_serve.cpp.
// Without it the test is skipped.
import { after, test } from 'node:test';
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { createInterface } from 'node:readline';
import { FIRST_CHOICE, Guide, verdicts, wiresFor } from '../src/state/calguide.ts';
import { meterOn } from '../src/state/meter.ts';
import { FIRST, pickSet } from '../src/state/metersets.ts';
import { readCal, writeCal } from '../src/state/calfile.ts';

after(() => { setTimeout(() => process.exit(), 50); });
const exe = process.env.PA_CALUNIT, sleep = ms => new Promise(r => setTimeout(r, ms)), REAL = { 10000: 10050, 100: 99.6, 10: 10.02 };
// What is really there is not quite what is printed on it. ZERO is not in the model.
const steps = ['VOLT', 'LOW', 'MID', 'HIGH', 'LIM'];
for (const [name, way, load] of [['typed, resistors', 'type', 'res'], ['connected meter, resistors', 'meter', 'res'], ['typed, electronic load', 'type', 'eload']]) test(name, { skip: !exe, timeout: 120000 }, async () => {
  const p = spawn(exe, [], { windowsHide: true }), q = []; createInterface({ input: p.stdout }).on('line', l => q.shift()?.(l));
  let chain = Promise.resolve(), ms = 0; const say = l => (chain = chain.then(() => new Promise(r => { q.push(r); p.stdin.write(l + '\n'); })));
  const run = async n => { await say(`ms ${n}`); ms += n; }, truth = async () => { const [v, a] = (await say('true')).split(' ').map(Number); return { v, a }; };
  const ask = async l => { if (l.endsWith('STAT?')) await run(250); const a = await say(`scpi ${l}`); if (a[0] === '!') throw new Error(`${/"([^"]*)"?/.exec(a)[1]}.`); return a.trim(); };
  const user = [await ask('VOLT?'), await ask('CURR:LIM?')], old = await readCal(ask); let amps = false;
  const wire = { async ask(l, answer) { if (/^CONF:/.test(l)) { amps = l.includes('CURR'); await say(`meter ${amps ? 0 : 1e7}`); } if (!answer) return ''; await run(200); const t = await truth(); return `${(amps ? t.a : t.v).toExponential(8)}\n`; }, async listen() { return []; }, async close() { } };
  const c = { ...FIRST_CHOICE, way, load, steps }, g = new Guide(ask, 0.001); await g.probe(); await g.begin(c, way === 'meter' ? meterOn(wire, pickSet(FIRST, 'scpi'), () => ms / 1000) : null);
  let set = null;
  while (g.phase.value === 'run') {
    const s = g.stat.value, j = g.job(); assert.equal(g.refused.value, null); assert.equal(g.held.value, null); assert.equal(g.trouble.value, null);
    if (s?.state === 'WIRE') { const w = wiresFor(c, j, s.note); await say(`wires ${!w.load ? 'off' : w.load.ohm ? `ohm ${REAL[w.load.ohm]}` : 'amps 0'}`); await say(`meter ${!w.meter || g.kind() === 'A' ? 0 : 1e7}`); await run(300); await g.wired(); set = null; }
    else if (s?.state === 'SET' && set !== s.setA) await say(`wires amps ${set = s.setA}`);
    else if (way === 'type' && /READ|TEST/.test(s?.state) && s.still >= 3) {
      const a = g.kind() === 'A'; let volts;
      if (a && s.state === 'READ') { await say('meter 1e7'); await run(1500); volts = (await truth()).v; await say('meter 0'); await run(3000); }
      const t = await truth(); assert.ok(await g.give(a ? t.a : t.v, a ? 1e-9 : 1e-5, volts), g.said.value ?? '');
    } else await sleep(2);
  }
  assert.equal(g.phase.value, 'result', g.ended.value); const v = Object.fromEntries(verdicts(g.rows.value).map(x => [x.step, x]));
  for (const k of ['VOLT', 'LOW', 'MID', 'HIGH']) assert.ok(v[k].checked && !v[k].worse && v[k].after < v[k].before / 5, `${k} ${v[k].before} ${v[k].after}`);
  assert.ok(v.VOLT.after < 60e-6 && v.LOW.after < 60e-9 && v.MID.after < 1e-6 && v.HIGH.after < 60e-6, JSON.stringify(v));
  await g.save(); while (g.phase.value === 'saving') await sleep(5); assert.equal(g.phase.value, 'saved'); await run(500);
  assert.deepEqual([await ask('VOLT?'), await ask('CURR:LIM?'), await ask('OUTP?')], [...user, '0'], 'the user\'s values are back'); await writeCal(ask, old); p.stdin.end();
});
