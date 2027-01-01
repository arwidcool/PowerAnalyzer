// The guided calibration from the first page to the saved one, on the demo unit: typed and with a pretend meter.
import { after, test } from 'node:test';
import assert from 'node:assert/strict';
import { stillOff, ampText, mostAmps, FIRST_CHOICE, Guide, loadOf, NO_WIRES, parsePoint, parseStat, plan, reason, refusedText, startLine, stepsOf, troubleFor, valText, verdicts, wireTodo, wiresFor } from '../src/state/calguide.ts';
import { demoLink } from '../src/link/demo.ts';
import { demoDial, demoTrue } from '../src/link/democal.ts';
import { meterOn } from '../src/state/meter.ts';
import { FIRST, pickSet } from '../src/state/metersets.ts';
import { calText, crc32, parseCalFile, readCal, writeCal } from '../src/state/calfile.ts';
import { refuseText } from '../src/state/limits.ts';

// The runs look at the unit for ever.
after(() => { setTimeout(() => process.exit(), 50); });
/** The meter's seconds go by 60 times as fast, as the demo unit's do. */
const quick = () => performance.now() / 1000 * 60;
const wait = ms => new Promise(r => setTimeout(r, ms));
const rig = (q = '', choice = {}) => {
  const link = demoLink(`?calspeed=60${q}`), sent = [], g = new Guide(l => { if (!l.includes('?')) sent.push(l.replace('CAL:GUID:', '')); return link.scpi(l); }, 0.01);
  return { link, sent, g, c: { ...FIRST_CHOICE, ...choice } };
};
const until = async (f, what, ms = 8000) => { const t = Date.now(); while (!f()) { if (Date.now() - t > ms) throw new Error(`never: ${what}`); await wait(5); } };
/** A user who does as told and types what a perfect meter shows. */
async function user(g, { value = v => v, both = true } = {}) {
  while (g.phase.value === 'run') {
    const s = g.stat.value;
    if (s?.state === 'WIRE' && !g.refused.value) await g.wired();
    else if (s?.state === 'TEST' || s?.state === 'READ') { const t = demoTrue(), a = g.kind() === 'A'; await g.give(value(a ? t.a : t.v), 1e-9, a && both ? t.v : undefined); }
    else await wait(5);
  }
}
/** A meter on the demo unit that talks SCPI. */
const wire = (say = () => null, dial = null) => {
  let amps = false; const log = [];
  return { log, async ask(l, answer) {
    log.push(l); if (/^CONF:/.test(l)) { amps = l.includes('CURR'); dial?.(amps ? 'A' : 'V'); }
    if (!answer) return ''; await wait(1);
    const t = demoTrue(), v = (amps ? t.a : t.v) * (1 + 2e-6 * Math.sin(log.length));
    return say(amps, log) ?? `${v >= 0 ? '+' : ''}${v.toExponential(8)}\n`;
  }, async listen() { return []; }, async close() { } };
};

test('the order: each check right behind its part', () => {
  assert.deepEqual(plan(FIRST_CHOICE).map(j => `${j.part} ${j.set}`), ['VOLT FEW', 'FINE FEW', 'VOLT CHEC', 'ZERO FEW', 'LOW FEW', 'LOW CHEC', 'MID FEW', 'MID CHEC', 'HIGH FEW', 'HIGH CHEC', 'LIM FEW']);
  assert.equal(plan({ ...FIRST_CHOICE, way: 'meter' })[0].set, 'MANY');
  assert.deepEqual(stepsOf({ ...FIRST_CHOICE, load: 'none' }), ['VOLT', 'ZERO']);
  assert.deepEqual(plan({ ...FIRST_CHOICE, steps: ['MID'] }).map(j => j.part), ['MID', 'MID']);
});
test('what the unit is told about the load', () => {
  const j = plan(FIRST_CHOICE), e = { ...FIRST_CHOICE, load: 'eload', midLoad: true, loadWatt: 40 };
  assert.equal(startLine(FIRST_CHOICE, j[0]), 'CAL:GUID:STAR VOLT,FEW'); assert.equal(startLine(FIRST_CHOICE, j[4]), 'CAL:GUID:STAR LOW,FEW,10000,0.25');
  assert.deepEqual([loadOf(e, 'LOW').ohm, loadOf(e, 'MID').ohm, loadOf(e, 'HIGH').ohm, loadOf(e, 'LIM').ohm], [10000, 0, 0, 10]); assert.equal(loadOf({ ...e, midLoad: false }, 'MID').ohm, 100);
});
test('the wires: only what changes is asked for', () => {
  const j = plan(FIRST_CHOICE), at = (i, note) => wiresFor(FIRST_CHOICE, j[i], note), v = at(0, 'OFF'), low = at(4, 'ON'), mid = at(6, 'ON'), high = at(8, 'ON');
  assert.deepEqual(wireTodo(NO_WIRES, v), ['Black lead: from COM on the meter to the black post.', 'Red lead: from V on the meter to the red post.']);
  assert.deepEqual(wireTodo(v, at(3, 'OFF')), ['Take everything off both posts.']);
  assert.deepEqual(wireTodo(v, low), ['Resistor, 10 kΩ: one end to the red post.', "Other end to the meter's mA socket."]);
  assert.deepEqual(wireTodo(low, mid), ['Swap the 10 kΩ resistor for the 100 Ω resistor.']);
  assert.deepEqual(wireTodo(mid, high), ['Swap the 100 Ω resistor for the 10 Ω resistor.', 'Move that lead from mA to 10 A.']);
  assert.deepEqual(wireTodo(high, at(10, 'ON')), []);
});
test('answers', () => {
  const s = parseStat('READ,VOLT,1,10,0,0.1,0,0.1003,0.0000000,0,2,0,NONE'); assert.equal(s.state, 'READ'); assert.equal(s.volts, 0.1003); assert.equal(s.still, 2); assert.equal(s.unsaved, false); assert.equal(s.note, 'NONE');
  for (const a of [null, '', 'READ,VOLT', 'WHAT,VOLT,1,10,0,0.1,0,0.1,0,0,2,0,NONE', 'READ,VOLT,x,10,0,0.1,0,0.1,0,0,2,0,NONE']) assert.equal(parseStat(a), null);
  assert.deepEqual(parsePoint('1,5,0,4.99872,0,5.00021,4.99871'), { state: 1, setV: 5, setA: 0, meter: 4.99872, meterV: 0, before: 5.00021, after: 4.99871 }); assert.equal(parsePoint('1,2'), null);
  assert.equal(reason(new Error('Settings conflict;too far off.')), 'too far off'); assert.equal(reason(new Error('sure?.')), 'sure?'); assert.match(refusedText('something new'), /^Something new\.$/);
  assert.equal(valText(3.3001, 1e-4), '3.3001'); assert.equal(valText(0.00032871, 1e-8), '0.00032871'); assert.equal(valText(12, 1), '12');
});
test('every note and refusal of the wiring test has a page', () => {
  for (const n of ['SHORT', 'LOADON', 'NOLOAD', 'STRONG', 'WEAK', 'negative', 'nothing measured']) for (const k of ['V', 'A']) { const t = troubleFor(n, k, { ohm: 100, watt: 1 }, 'mA'); assert.ok(t.title && t.todo.length, n); }
});
test('what flows through a socket', () => {
  assert.equal(ampText(mostAmps(FIRST_CHOICE, 'HIGH')), '1 A'); assert.equal(ampText(mostAmps(FIRST_CHOICE, 'MID')), '40 mA'); assert.equal(ampText(mostAmps(FIRST_CHOICE, 'LOW')), '400 µA');
  assert.equal(mostAmps({ ...FIRST_CHOICE, load: 'eload' }, 'HIGH'), 3); for (const s of ['LOW', 'MID']) assert.equal(wiresFor(FIRST_CHOICE, { part: s, step: s, set: 'FEW' }, 'ON').socket, 'mA');
  for (const s of ['HIGH', 'LIM']) assert.equal(wiresFor(FIRST_CHOICE, { part: s, step: s, set: 'FEW' }, 'ON').socket, '10A');
});
test('a whole run, typed, and saved', async () => {
  const { g, sent, c, link } = rig(); await g.probe(); assert.equal(g.phase.value, 'setup');
  await g.begin(c, null); await user(g); assert.equal(g.phase.value, 'result');
  assert.equal(g.rows.value.length, 10 + 5 + 3 * 3); assert.ok(g.rows.value.every(r => r.state === 1));
  const v = verdicts(g.rows.value); assert.deepEqual(v.map(x => x.step), ['VOLT', 'LOW', 'MID', 'HIGH']); assert.ok(v.every(x => !x.worse && x.checked && x.after < x.before / 5), JSON.stringify(v));
  assert.equal(sent.filter(l => l === 'APPL').length, 11); assert.ok(!sent.includes('SAVE'));
  await g.save(); await until(() => g.phase.value === 'saved', 'saved'); assert.equal(sent.at(-1), 'SAVE'); link.close();
});
test('a whole run with a connected meter', async () => {
  let dial = null; const at = [], { g, link, sent, c } = rig('', { way: 'meter' }), w = wire(undefined, d => { dial = d; }), push = sent.push.bind(sent); sent.push = x => { at.push(dial); return push(x); };
  const m = meterOn(w, pickSet(FIRST, 'scpi'), quick);
  await g.begin(c, m);
  while (g.phase.value === 'run') { if (g.held.value || g.refused.value) throw new Error(g.held.value ?? g.refused.value); if (g.stat.value?.state === 'WIRE') await g.wired(); await wait(5); }
  assert.equal(g.phase.value, 'result'); assert.equal(g.rows.value.length, 25 + 5 + 3 * 5);
  for (const r of g.rows.value) { assert.ok(r.count >= 5 && r.all.length >= 5, 'several readings'); assert.ok(r.span >= 0 && r.waited > 0); }
  assert.ok(g.rows.value.filter(r => r.kind === 'A').every(r => r.meterV > 0), 'volts and amps of one point'); assert.ok(sent.filter(l => l === 'TAKE').length >= 45);
  const low = sent.indexOf('STAR LOW,MANY,10000,0.25'); assert.equal(at[sent.indexOf('NEXT', low)], 'A', 'on amps before its own current is measured');
  assert.ok(w.log.includes('CONF:CURR:DC') && w.log.includes('CONF:VOLT:DC')); link.close();
});
test('what the wiring test finds stops the run until it is put right', async () => {
  const { g, c, link } = rig('&calfault=SHORTV,LOADON,NOLOAD,STRONG', { steps: ['VOLT', 'MID'] }); await g.begin(c, null);
  const seen = [];
  while (g.phase.value === 'run') {
    if (g.trouble.value) { seen.push(g.trouble.value.title); assert.equal(g.stat.value.state, 'WIRE'); assert.equal(await link.scpi('OUTP?'), '0', 'output off'); await g.wired(); } else if (g.stat.value?.state === 'WIRE') await g.wired();
    else if (/TEST|READ/.test(g.stat.value?.state)) { const t = demoTrue(); await g.give(g.kind() === 'A' ? t.a : t.v, 1e-9); } else await wait(5);
  }
  assert.deepEqual(seen, ['The posts are shorted', 'Something draws current', 'No current flows', 'Too much current']); link.close();
});
test('wrong values are refused with the reason and change nothing', async () => {
  const { g, c, link } = rig('', { steps: ['VOLT'] }); await g.begin(c, null); await g.wired(); await until(() => g.stat.value.state === 'READ', 'READ');
  g.confirm(); // the first points are not asked about here
  const v = demoTrue().v, n = g.stat.value.point;
  assert.equal(await g.give(-v - 0.2, 1e-5), false); assert.match(g.said.value, /Too far/);
  assert.equal(await g.give(v * 1000, 1e-5), false); assert.match(g.said.value, /thousand/); assert.equal(g.stat.value.point, n);
  await g.give(v, 1e-7); await until(() => g.stat.value.state === 'READ' && g.stat.value.point === n + 1, 'next'); const w = demoTrue().v;
  assert.equal(await g.give(-w, 1e-7), false); assert.equal(g.trouble.value.show, 'swap');
  assert.equal(await g.give(w + 0.03, 1e-7), false); assert.match(g.said.value, /once more/); assert.equal(await g.give(w + 0.03, 1e-7), true, 'the same once more');
  await g.stop(); link.close();
});
test('an electronic load goes to 0 A before every wiring test', async () => {
  const { g, c, sent, link } = rig('', { steps: ['HIGH'], load: 'eload' }); await g.begin(c, null); await wait(40); assert.ok(!sent.includes('NEXT')); let pages = 0;
  while (g.phase.value === 'run') { if (g.stat.value?.state === 'WIRE') { pages++; await g.wired(); } else if (/TEST|READ/.test(g.stat.value?.state)) await g.give(demoTrue().a, 1e-9); else await wait(5); }
  assert.equal(pages, 2, 'the part and its check'); assert.match(troubleFor('LOADON', 'A', { ohm: 0, watt: 30 }, '10A').todo[0], /0 A/); link.close();
});
test('a start that is refused gives the unit back and says why', async () => {
  const sent = [], ask = async l => { if (!l.includes('?')) sent.push(l); if (l.includes('STAR HIGH')) throw new Error('Settings conflict;limits too low.'); return 'IDLE,NONE,0,0,0,0,0,0,0,0,0,0,NONE'; };
  const g = new Guide(ask, 0.005); await g.begin({ ...FIRST_CHOICE, steps: ['HIGH'] }, null); assert.match(g.refused.value, /limits are too low/); assert.deepEqual(sent, ['CAL:GUID:STAR HIGH,FEW,10,10', 'CAL:GUID:ABOR']);
  await wait(40); assert.equal(g.phase.value, 'run', 'the reason stays'); await g.stop();
});
test('the first voltages: far from the unit is asked about, later ones are not', async () => {
  const typed = rig('', { steps: ['VOLT'] }); await typed.g.begin(typed.c, null); await typed.g.wired(); await until(() => typed.g.stat.value.state === 'READ', 'READ');
  const v = demoTrue().v + 0.03; assert.equal(await typed.g.give(v, 1e-5), false); assert.match(typed.g.said.value, /3[01] mV|2\d mV/); assert.ok(!typed.sent.some(l => l.startsWith('VAL')), 'not sent'); await typed.g.give(v, 1e-5); assert.ok(typed.sent.some(l => l.startsWith('VAL'))); await typed.g.stop(); typed.link.close();
  const con = rig('', { way: 'meter', steps: ['VOLT'] }); await con.g.begin(con.c, meterOn(wire(amps => `${(demoTrue().v + 0.03).toFixed(6)}\n`), pickSet(FIRST, 'scpi'), quick)); await con.g.wired();
  await until(() => con.g.held.value, 'held'); assert.equal(con.g.asks.value, true); assert.ok(!con.sent.some(l => l.startsWith('VAL'))); con.g.confirm(); await until(() => con.sent.some(l => l.startsWith('VAL')), 'sent'); await con.g.stop(); con.link.close();
});
test('zero alone: nothing counts as connected or free before the user said so', async () => {
  const { g, c, sent, link } = rig('', { steps: ['ZERO'] }); await g.begin(c, null); await wait(60); assert.equal(g.stat.value.state, 'WIRE'); assert.ok(!sent.includes('NEXT')); await g.wired(); assert.ok(sent.includes('NEXT')); await g.stop(); link.close();
});
test('the button and a look at the unit at the same moment send one NEXT', async () => {
  const { link, sent, c } = rig('', { steps: ['VOLT'] });
  const g = new Guide(async l => { await wait(8); if (!l.includes('?')) sent.push(l.replace('CAL:GUID:', '')); return link.scpi(l); }, 0.001);
  await g.begin(c, null); const a = g.tick(), b = g.wired(), d = g.tick(); await Promise.all([a, b, d]); await wait(60);
  assert.equal(sent.filter(l => l === 'NEXT').length, 1); assert.equal(g.said.value, null); await until(() => g.stat.value.state === 'READ', 'READ'); await g.stop(); link.close();
});
test('a meter that opens its amps path: amps only from then on', async () => {
  const { g, c, link, sent } = rig('&calfault=OPEN', { way: 'meter', steps: ['MID'] }); await g.begin(c, meterOn(wire(undefined, demoDial), pickSet(FIRST, 'scpi'), quick));
  while (g.phase.value === 'run') { if (g.held.value) throw new Error(g.held.value); if (g.stat.value?.state === 'WIRE') await g.wired(); await wait(5); }
  assert.equal(g.both.value, false); assert.ok(sent.filter(l => l.startsWith('VAL')).every(l => !l.includes(','))); assert.ok(g.rows.value.every(r => r.meterV === 0)); demoDial(null); link.close();
});
test('a meter that says nonsense holds the run, and goes on when asked', async () => {
  let bad = true; const { g, c, link } = rig('', { way: 'meter', steps: ['VOLT'] }); await g.begin(c, meterOn(wire(() => (bad ? 'OVLD\n' : null)), pickSet(FIRST, 'scpi'), quick)); await g.wired();
  await until(() => g.held.value, 'held'); assert.match(g.held.value, /Over range/); assert.equal(g.rows.value.length, 0); bad = false; g.again();
  await until(() => g.stat.value.point > 2, 'goes on'); await g.stop(); link.close();
});
test('the output turned off, a lost session: the run ends and says why', async () => {
  const { g, c, link } = rig('&calfault=TURNEDOFF', { steps: ['VOLT'] }); await g.begin(c, null); await g.wired(); await until(() => g.phase.value === 'ended', 'ended'); assert.equal(g.ended.value, 'TURNEDOFF'); link.close();
});
test('skip, back, skip a step, stop', async () => {
  const { g, c, sent, link } = rig('', { steps: ['VOLT', 'ZERO', 'MID'] }); await g.begin(c, null); await g.wired();
  await until(() => g.stat.value.state === 'READ', 'READ'); await g.skipPoint(); await until(() => g.stat.value.state === 'READ' && g.stat.value.point === 2, 'second'); await g.give(demoTrue().v, 1e-7);
  await until(() => g.stat.value.state === 'READ', 'third'); await g.back(); await until(() => g.stat.value.state === 'READ' && g.stat.value.point === 2, 'second again');
  await g.skipStep(); assert.equal(g.job().part, 'ZERO'); assert.deepEqual(g.skipped.value, ['VOLT']); await g.stop(); assert.equal(sent.at(-1), 'ABOR'); link.close();
});
test('an old firmware is told apart, a run left behind is ended', async () => {
  const a = rig('&fw=old'); await a.g.probe(); assert.equal(a.g.phase.value, 'old'); a.link.close();
  const b = rig(); await b.link.scpi('CAL:GUID:STAR VOLT,FEW'); await b.g.probe(); assert.equal(b.g.phase.value, 'setup'); assert.equal(b.g.broken.value, true); assert.equal(b.sent.at(-1), 'ABOR'); assert.equal(parseStat(await b.link.scpi('CAL:GUID:STAT?')).state, 'IDLE'); b.link.close();
  const c = rig(); await c.g.probe(); assert.equal(c.g.broken.value, false); assert.deepEqual(c.sent, []); c.link.close();
});
test('the calibration as a file, out and back', async () => {
  assert.equal(crc32('313233343536373839'), 'CBF43926');
  const { link } = rig(), ask = l => link.scpi(l), text = await readCal(ask), f = parseCalFile(text); assert.equal(f.blocks.length, 7); assert.equal(f.bytes, 1663);
  await writeCal(ask, text); assert.equal(parseStat(await ask('CAL:GUID:STAT?')).state, 'SAVE');
  const l = text.split('\n'); assert.match(parseCalFile('hello'), /not a calibration/); assert.match(parseCalFile(l.slice(0, 4).join('\n')), /not complete/);
  assert.match(parseCalFile(calText(l[0], [l[1].replace(/^./, c => (c === '0' ? '1' : '0')), ...l.slice(2, 8)])), /damaged/); link.close();
});
test('worse than before is said', () => {
  const r = (after, o = {}) => ({ state: 1, step: 'VOLT', part: 'VOLT', check: true, kind: 'V', meter: 5, before: 5.001, after, step1: 1e-5, ...o });
  assert.equal(verdicts([r(5.003)])[0].worse, true); assert.equal(verdicts([r(5.0001)])[0].worse, false); assert.equal(verdicts([r(5.00105)])[0].worse, false, 'less than the meter tells apart'); assert.equal(verdicts([r(9, { state: 2 })]).length, 0);
  const fit = verdicts([r(5.00001, { check: false }), r(5, { state: 2 })])[0]; assert.equal(fit.checked, false, 'its own points are no check'); assert.ok(Number.isNaN(fit.after)); assert.equal(verdicts([r(5.00001, { check: false }), r(5.0004)])[0].after.toFixed(5), '0.00040');
});
test('a calibrated point that stays off is shown beside the result', () => {
  const r = (meter, after, check) => ({ state: 1, step: 'VOLT', part: 'VOLT', check, kind: 'V', meter, before: meter + 0.0025, after, step1: 1e-5 });
  const rows = [r(0.0976, 0.09985, false), r(5, 5.00002, false), r(3.5, 3.50001, true)]; assert.deepEqual(stillOff(rows), [rows[0]]); assert.deepEqual(stillOff(rows.slice(1)), []);
});
test('a device limit does not let it start', async () => {
  const { addProfile, editProfile, removeProfile } = await import('../src/state/limits.ts'); const p = addProfile('x'); editProfile({ maxV: 3.6 });
  assert.ok(refuseText('CAL:GUID:STAR VOLT,FEW')); assert.equal(refuseText('CAL:GUID:STAT?'), null); assert.equal(refuseText('CAL:GUID:ABOR'), null); removeProfile(p.id);
});
