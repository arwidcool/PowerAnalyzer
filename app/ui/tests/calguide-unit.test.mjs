// The app's guided calibration against the firmware's own code (firmware/main-h417/test/calunit_serve.cpp): typed and with a connected
// meter, on a unit that is right, one that drifted and one that never was calibrated. Only with PA_CALUNIT = that program.
import { after, test } from 'node:test';
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { FIRST_CHOICE, Guide, loadOf, verdicts } from '../src/state/calguide.ts';
import { meterOn } from '../src/state/meter.ts';
import { FIRST, pickSet } from '../src/state/metersets.ts';
import { readCal, writeCal } from '../src/state/calfile.ts';

const exe = process.env.PA_CALUNIT, skip = exe ? false : 'PA_CALUNIT is not set', SPEED = 100;
after(() => { setTimeout(() => process.exit(), 50); });
const wait = ms => new Promise(r => setTimeout(r, ms));
const quick = () => performance.now() / 1000 * SPEED;

/** The program, its time SPEED times as fast as the clock. */
function unit(...args) {
  const p = spawn(exe, args, { windowsHide: true }), due = []; let rest = '', last = performance.now();
  p.stdout.on('data', d => { rest += d; let i; while ((i = rest.indexOf('\n')) >= 0) { due.shift()?.(rest.slice(0, i).replace(/\r$/, '')); rest = rest.slice(i + 1); } });
  const say = l => new Promise(r => { due.push(r); p.stdin.write(`${l}\n`); });
  const go = async () => { const n = performance.now(), ms = Math.min(2000, Math.round((n - last) * SPEED)); if (ms > 0) { last = n; await say(`ms ${ms}`); } };
  return {
    say, close: () => p.stdin.end(), truth: async () => { await go(); const [v, a] = (await say('true')).split(' ').map(Number); return { v, a }; },
    async scpi(l) { await go(); const a = await say(`scpi ${l}`); if (a.startsWith('! ')) throw new Error(`Settings conflict; ${/"(.*)"/.exec(a)?.[1] || a}`); return a; },
  };
}
const round = (x, counts) => { let top = 0.0002; while (Math.abs(x) > top) top *= 10; const s = top / counts; return { value: Math.round(x / s) * s, step: s }; };
/** Puts on the posts what the window asks for. */
async function wire(u, g) {
  const j = g.job(), on = g.stat.value.note === 'ON', l = on ? loadOf(g.choice, j.step) : null;
  await u.say(!l ? 'wires off' : l.ohm ? `wires ohm ${l.ohm * 1.01}` : 'wires amps 0'); await g.wired();
}
async function play(u, g, counts) {
  const t0 = Date.now();
  while (g.phase.value === 'run') {
    const s = g.stat.value, j = g.job();
    if (g.refused.value || g.held.value || g.trouble.value) throw new Error(JSON.stringify([g.refused.value, g.held.value, g.trouble.value, s]));
    if (Date.now() - t0 > 90000) throw new Error(`stands still: ${JSON.stringify(s)}`);
    if (s?.state === 'WIRE') await wire(u, g);
    else if (s?.state === 'SET') await u.say(`wires amps ${s.setA}`);
    else if (counts && (s?.state === 'TEST' || s?.state === 'READ') && s.still >= 3) {
      const t = await u.truth(), a = g.kind() === 'A', m = round(a ? t.a : t.v, counts);
      if (!await g.give(m.value, m.step, a ? round(t.v, counts).value : undefined) && !/once more|not still|moment/i.test(g.said.value ?? '')) throw new Error(`${g.said.value} ${JSON.stringify([j, s, m])}`);
    }
    await wait(5);
  }
}
const scpiMeter = u => {
  let amps = false, n = 0;
  return { async ask(l, answer) { if (/^CONF:/.test(l)) amps = l.includes('CURR'); if (!answer) return ''; const t = await u.truth(), v = (amps ? t.a : t.v) * (1 + 1e-6 * Math.sin(n++)); return `${v >= 0 ? '+' : ''}${v.toExponential(8)}\n`; }, async listen() { return []; }, async close() { } };
};
const judge = (g, limits) => {
  const v = verdicts(g.rows.value), by = Object.fromEntries(v.map(x => [x.step, x]));
  console.log(v.map(x => `${x.step} ${x.before.toPrecision(3)} -> ${x.after.toPrecision(3)}`).join(', '));
  for (const [s, most] of Object.entries(limits)) { assert.ok(by[s], s); assert.ok(by[s].after <= most && !by[s].worse, `${s}: ${by[s].after}`); }
  assert.ok(g.rows.value.every(r => r.state === 1), 'every point taken');
};

for (const kind of ['drifted', 'new']) {
  test(`typed, 4.5 digits, a unit that is ${kind}`, { skip, timeout: 120000 }, async () => {
    const u = unit(kind), g = new Guide(l => u.scpi(l), 0.01), was = Number(await u.say('worth')), old = await readCal(l => u.scpi(l));
    await g.probe(); await g.begin({ ...FIRST_CHOICE }, null); await play(u, g, 20000); assert.equal(g.phase.value, 'result', g.ended.value);
    judge(g, {}); const is = Number(await u.say('worth')); console.log(`OUT+ ${was} -> ${is} mV at the most`); assert.ok(is < was && is < 2, `${is} mV`);
    await g.save(); for (let i = 0; g.phase.value !== 'saved' && i < 400; i++) await wait(5); assert.equal(g.phase.value, 'saved', g.ended.value);
    assert.equal(await u.scpi('VOLT?'), '3.600000'); assert.notEqual(await readCal(l => u.scpi(l)), old);
    await writeCal(l => u.scpi(l), old); await wait(60); assert.equal(await readCal(l => u.scpi(l)), old, 'the file brings the old one back'); u.close();
  });
  test(`a connected meter, a unit that is ${kind}`, { skip, timeout: 120000 }, async () => {
    const u = unit(kind), g = new Guide(l => u.scpi(l), 0.01), was = Number(await u.say('worth'));
    await g.begin({ ...FIRST_CHOICE, way: 'meter' }, meterOn(scpiMeter(u), pickSet(FIRST, 'scpi'), quick)); await play(u, g, 0); assert.equal(g.phase.value, 'result', g.ended.value);
    judge(g, {}); const is = Number(await u.say('worth')); console.log(`OUT+ ${was} -> ${is} mV at the most`); assert.ok(is < was && is < 0.4, `${is} mV`);
    await g.stop(); await u.say('ms 2000'); assert.equal(Number(await u.say('worth')), was, 'given up: the old one'); u.close();
  });
}
test('an electronic load', { skip, timeout: 120000 }, async () => {
  const u = unit('drifted'), g = new Guide(l => u.scpi(l), 0.01); await g.begin({ ...FIRST_CHOICE, load: 'eload', loadWatt: 40, midLoad: true, steps: ['LOW', 'MID', 'HIGH'] }, null);
  await play(u, g, 20000); assert.equal(g.phase.value, 'result', g.ended.value); judge(g, {}); await g.stop(); u.close();
});
