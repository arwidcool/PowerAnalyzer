// The guided calibration: which parts, in which order, what has to be connected, and the run itself. The unit knows the
// points, the limits and the checks (CAL:GUID). This passes the meter's values and asks for the wires.
import { signal } from '@preact/signals';
import { doubt, stillLimit, type Doubt, type Kind, type Still } from './meterread.ts';
import { MeterTrouble, type Meter } from './meter.ts';

export type Part = 'VOLT' | 'FINE' | 'ZERO' | 'LOW' | 'MID' | 'HIGH' | 'LIM';
/** What the user sees as one step. */
export type Step = 'VOLT' | 'ZERO' | 'LOW' | 'MID' | 'HIGH' | 'LIM';
export type Range = 'LOW' | 'MID' | 'HIGH';
export type SetName = 'FEW' | 'MANY' | 'CHEC';
export interface Job { part: Part; set: SetName; step: Step }
export interface Res { ohm: number; watt: number }
export interface Choice { way: 'type' | 'meter'; load: 'res' | 'eload' | 'none'; res: Record<Range, Res>; loadWatt: number; midLoad: boolean; steps: Step[] }

export const STEPS: { id: Step; name: string }[] = [
  { id: 'VOLT', name: 'Voltage' }, { id: 'ZERO', name: 'Zero current' }, { id: 'LOW', name: 'Low current' }, { id: 'MID', name: 'Mid current' },
  { id: 'HIGH', name: 'High current' }, { id: 'LIM', name: 'Current limit' },
];
export const isRange = (s: Step | Part): s is Range => s === 'LOW' || s === 'MID' || s === 'HIGH';
export const needsLoad = (s: Step) => isRange(s) || s === 'LIM';
/** Resistors that fit: common values. */
export const RES: Record<Range, Res> = { LOW: { ohm: 10000, watt: 0.25 }, MID: { ohm: 100, watt: 0.25 }, HIGH: { ohm: 10, watt: 10 } };
export const FIRST_CHOICE: Choice = { way: 'type', load: 'res', res: RES, loadWatt: 30, midLoad: true, steps: STEPS.map(s => s.id) };

export const stepsOf = (c: Choice): Step[] => STEPS.map(s => s.id).filter(s => c.steps.includes(s) && (c.load !== 'none' || !needsLoad(s)));
/** Each check right behind its part: the wires stay. */
export function plan(c: Choice): Job[] {
  const set: SetName = c.way === 'meter' ? 'MANY' : 'FEW', jobs: Job[] = [];
  for (const step of stepsOf(c)) {
    if (step === 'VOLT') jobs.push({ part: 'VOLT', set, step }, { part: 'FINE', set, step }, { part: 'VOLT', set: 'CHEC', step });
    else if (isRange(step)) jobs.push({ part: step, set, step }, { part: step, set: 'CHEC', step });
    else jobs.push({ part: step, set, step });
  }
  return jobs;
}
/** The load of a range: a resistor, or the electronic load with what it may take. */
export const loadOf = (c: Choice, s: Step): Res => {
  const r: Range = s === 'LIM' ? 'HIGH' : s as Range;
  // The unit tests its limit on a resistor only.
  return c.load === 'eload' && s !== 'LIM' && (r === 'HIGH' || (r === 'MID' && c.midLoad)) ? { ohm: 0, watt: c.loadWatt } : c.res[r];
};
export const startLine = (c: Choice, j: Job) => { const l = needsLoad(j.step) ? loadOf(c, j.step) : null; return `CAL:GUID:STAR ${j.part},${j.set}${l ? `,${l.ohm},${l.watt}` : ''}`; };

/* ---------- Wires ---------- */
export type Socket = 'mA' | '10A';
/** What is connected: the meter's V and COM on the posts, and the load between the red post and an amps socket. */
export interface Wires { meter: boolean; load: Res | null; socket: Socket | null }
export const NO_WIRES: Wires = { meter: false, load: null, socket: null };
export function wiresFor(c: Choice, j: Job, note: string): Wires {
  if (j.part === 'ZERO') return NO_WIRES;
  const l = needsLoad(j.step) ? loadOf(c, j.step) : null;
  if (!l || note === 'OFF' || (note === 'LOADON' && l.ohm)) return { meter: true, load: null, socket: null };
  return { meter: true, load: l, socket: j.step === 'HIGH' || j.step === 'LIM' ? '10A' : 'mA' };
}
/** The wiring test wants an electronic load at 0 A: it still draws what the last point asked for. */
export const loadToZero = (w: Wires, note: string) => w.load?.ohm === 0 && note === 'ON';
/** LOW begins with the meter's own current. Its V socket draws some with the dial on volts and none on amps, and the
 *  points are read on amps: so the dial stands on amps for this already. */
export const ownCurrent = (j: Job, note: string) => j.part === 'LOW' && note === 'OFF';
export const sameWires = (a: Wires, b: Wires) => a.meter === b.meter && a.socket === b.socket && a.load?.ohm === b.load?.ohm && a.load?.watt === b.load?.watt;
export const ohmText = (o: number) => (o >= 1e6 ? `${+(o / 1e6).toPrecision(4)} MΩ` : o >= 1000 ? `${+(o / 1000).toPrecision(4)} kΩ` : `${+o.toPrecision(4)} Ω`);
export const loadName = (l: Res) => (l.ohm ? `${ohmText(l.ohm)} resistor` : 'electronic load');
/** The most that flows through the amps socket in a step: the end of the range, or what the resistor lets through. */
export function mostAmps(c: Choice, s: Step): number {
  const l = loadOf(c, s), top = s === 'LOW' ? 0.4e-3 : s === 'MID' ? 0.04 : 3;
  return l.ohm ? Math.min(top, Math.sqrt(l.watt / l.ohm), 15 / l.ohm) : top;
}
export const ampText = (a: number) => (a >= 1 ? `${+a.toPrecision(2)} A` : a >= 1e-3 ? `${+(a * 1e3).toPrecision(2)} mA` : `${+(a * 1e6).toPrecision(2)} µA`);
/** What to do with the wires, one action a line. */
export function wireTodo(was: Wires, to: Wires): string[] {
  const t: string[] = [];
  if (!to.meter && !to.load) return ['Take everything off both posts.'];
  if (was.load && !to.load) t.push(`Take the ${loadName(was.load)} off the red post.`);
  if (!was.meter) t.push('Black lead: from COM on the meter to the black post.', 'Red lead: from V on the meter to the red post.');
  if (to.load) {
    const sock = to.socket === '10A' ? '10 A' : 'mA';
    if (!was.load) t.push(...(to.load.ohm ? [`Resistor, ${ohmText(to.load.ohm)}: one end to the red post.`, `Other end to the meter's ${sock} socket.`] : ['Electronic load: plus to the red post.', `Its minus to the meter's ${sock} socket.`]));
    else {
      if (was.load.ohm !== to.load.ohm || was.load.watt !== to.load.watt) t.push(`Swap the ${loadName(was.load)} for the ${loadName(to.load)}${to.load.ohm ? '' : ', plus to the red post'}.`);
      if (was.socket !== to.socket) t.push(`Move that lead from ${was.socket === '10A' ? '10 A' : was.socket} to ${sock}.`);
    }
  }
  return t;
}

/* ---------- Answers ---------- */
export type State = 'IDLE' | 'WIRE' | 'MOVE' | 'SET' | 'TEST' | 'READ' | 'RUN' | 'DONE' | 'SAVE';
export interface Stat { state: State; part: string; point: number; points: number; left: number; setV: number; setA: number; volts: number; amps: number; seconds: number; still: number; unsaved: boolean; note: string }
const STATES: State[] = ['IDLE', 'WIRE', 'MOVE', 'SET', 'TEST', 'READ', 'RUN', 'DONE', 'SAVE'];
export function parseStat(a: string | null | undefined): Stat | null {
  const v = (a ?? '').trim().split(','), n = v.slice(2, 12).map(Number);
  if (v.length < 13 || !STATES.includes(v[0] as State) || n.some(x => !isFinite(x))) return null;
  return { state: v[0] as State, part: v[1], point: n[0], points: n[1], left: n[2], setV: n[3], setA: n[4], volts: n[5], amps: n[6], seconds: n[7], still: n[8], unsaved: n[9] === 1, note: v[12].replace(/"/g, '') };
}
/** `state`: 1 taken, 2 skipped, 3 and more left out. */
export interface Point { state: number; setV: number; setA: number; meter: number; meterV: number; before: number; after: number }
export function parsePoint(a: string): Point | null {
  const v = a.split(',').map(Number);
  return v.length < 7 || v.some(x => !isFinite(x)) ? null : { state: v[0], setV: v[1], setA: v[2], meter: v[3], meterV: v[4], before: v[5], after: v[6] };
}
/** Why a point was left out. */
export const LEFT = ['', '', 'Skipped', 'Over your voltage limit', 'Over your current limit', 'Over the resistor\'s power', 'Too much heat in the unit'];
/** The reason in "Settings conflict;too far off." or "too far off." */
export const reason = (e: unknown) => ((e as Error)?.message ?? '').split(';').pop()!.replace(/["\s.]+$/g, '').trim();
/** With as many decimals as the meter shows. */
export const valText = (v: number, step: number) => v.toFixed(Math.min(12, Math.max(0, isFinite(step) && step > 0 ? Math.ceil(-Math.log10(step) - 1e-9) : 9)));

/** What the unit or the meter found, as a page: title, what to do. `show` picks the drawing. */
export interface Trouble { title: string; todo: string[]; show: 'short' | 'free' | 'loadon' | 'noload' | 'load' | 'swap' | 'dialV' | 'dialA' | 'none'; change?: boolean }
export function troubleFor(note: string, kind: Kind, l: Res | null, socket: Socket | null): Trouble | null {
  const sock = socket === '10A' ? '10 A' : 'mA';
  if (l?.ohm === 0 && (note === 'LOADON' || note === 'SHORT')) return { title: 'The load already draws current', show: 'load', todo: ['Set the electronic load to 0 A.', ...(note === 'SHORT' ? ['Red lead in an amps socket? Move it to V.'] : [])] };
  switch (note) {
    case 'SHORT': return { title: 'The posts are shorted', show: 'short', todo: ['Red lead in an amps socket? Move it to V.', l ? 'Still shorted? The load is a short.' : 'Still shorted? The leads touch.'] };
    case 'NOTFREE': return { title: 'Something draws current', show: 'free', todo: ['Take everything off both posts, the meter too.'] };
    case 'LOADON': return { title: 'Something draws current', show: 'loadon', todo: ['Take the load off the red post.', 'Leave only the meter on both posts.'] };
    case 'NOLOAD': case 'nothing measured':
      if (kind === 'V') return { title: 'The meter shows no voltage', show: 'dialV', todo: ['Turn the dial to DC volts.', 'Black lead in COM, red lead in V.'] };
      return { title: 'No current flows', show: 'noload', todo: ['Turn the dial to DC amps.', `Load lead in the ${sock} socket.`, 'Load connected at both ends.', 'All right so far? The fuse in the meter is blown.'] };
    case 'STRONG': return { title: 'Too much current', show: 'load', change: !!l?.ohm, todo: l?.ohm ? [`Is it really ${ohmText(l.ohm)}?`, 'Correct the value, or use another resistor.'] : ['Turn the electronic load down.', 'Set it to constant current.'] };
    case 'WEAK': return { title: 'Too little current', show: 'load', change: true, todo: l?.ohm ? ['Use a smaller resistor.'] : ['The electronic load cannot do this step.', 'Use a resistor.'] };
    case 'negative': return { title: 'Plus and minus are swapped', show: 'swap', todo: kind === 'V' ? ['Swap the two leads at the posts.'] : ['Swap the load lead and the COM lead at the meter.'] };
    default: return null;
  }
}
export const REFUSED: Record<string, string> = {
  'a thousand times off': 'A thousand times off. Check the unit: V or mV, A or mA.', 'too far off': 'Too far off. Check the dial, the range and the socket.', 'volts too far off': 'The volts are too far off.',
  'sure?': 'This does not fit the other points. Look again. The same value once more is taken.', 'not still yet': 'Not ready yet. Wait a moment.',
  'battery or sequence on': 'Stop the battery or the sequence first.', 'no reading yet': 'The unit is not ready yet. Try again.', 'use a resistor': 'This step needs a resistor.', 'limits too low': 'Your limits are too low for this step. Raise them.',
  busy: 'The unit is busy. Try again.', calibrating: 'The unit is calibrating.', 'another unit': 'This file is from another unit.', 'other firmware': 'This file is from another firmware version.', damaged: 'The file is damaged.', order: 'The file did not arrive whole. Try again.',
};
export const refusedText = (why: string) => REFUSED[why] ?? (why ? `${why[0].toUpperCase()}${why.slice(1)}.` : 'The unit refused.');
/** How a run ended that did not end well. */
export const ENDED: Record<string, string> = {
  ABORTED: 'The calibration was stopped.', LOST: 'The connection was lost for too long.', TURNEDOFF: 'The output was turned off by a protection or the POWER key.',
  NOTSETTLED: 'The output did not come to rest. Check what is connected.', SAVEFAILED: 'The unit could not save.',
};

/* ---------- Results ---------- */
export interface Row extends Point { part: Part; step: Step; check: boolean; n: number; kind: Kind; span: number; count: number; waited: number; step1: number; all: number[] }
export const taken = (r: Row) => r.state === 1;
export interface Verdict { step: Step; before: number; after: number; worse: boolean; checked: boolean }
/** Of each step the largest error before and after, at the check points in between only: at its own points a fit is
 *  always good. Without one the step is not checked, and there is no error to show. */
export function verdicts(rows: Row[]): Verdict[] {
  return STEPS.flatMap(({ id }): Verdict[] => {
    const mine = rows.filter(r => r.step === id && taken(r)), use = mine.filter(r => r.check);
    if (!mine.length) return [];
    if (!use.length) return [{ step: id, before: NaN, after: NaN, worse: false, checked: false }];
    const worst = (k: 'before' | 'after') => Math.max(...use.map(r => Math.abs(r[k] - r.meter)));
    // Less than the meter can tell apart is no difference.
    const room = Math.max(...use.map(r => stillLimit(r.kind, r.meter, r.step1))), before = worst('before'), after = worst('after');
    return [{ step: id, before, after, worse: after > before + room, checked: true }];
  });
}

/** Calibrated points that are still off by far more than the check points: shown beside the largest error, never left to
 *  the details alone. */
export function stillOff(rows: Row[]): Row[] {
  const v = verdicts(rows);
  return rows.filter(r => !r.check && taken(r)).filter(r => {
    const s = v.find(x => x.step === r.step), off = Math.abs(r.after - r.meter);
    return !!s?.checked && off > 5 * s.after + 3 * stillLimit(r.kind, r.meter, r.step1);
  });
}

/* ---------- The run ---------- */
export type Phase = 'check' | 'old' | 'setup' | 'run' | 'ended' | 'result' | 'saving' | 'saved';
export type Ask = (line: string) => Promise<string>;
const pause = (s: number) => new Promise<void>(r => setTimeout(r, s * 1000));
const Q = 'CAL:GUID:';

export class Guide {
  phase = signal<Phase>('check');
  stat = signal<Stat | null>(null);
  at = signal(0);
  jobs = signal<Job[]>([]);
  rows = signal<Row[]>([]);
  wires = signal<Wires>(NO_WIRES);
  /** The user has said once what is connected. Before that nothing is taken for granted. */
  known = signal(false);
  /** The unit's or the meter's objection to a value, in words. */
  said = signal<string | null>(null);
  trouble = signal<Trouble | null>(null);
  /** A part the unit did not begin: why. */
  refused = signal<string | null>(null);
  still = signal<Still | null>(null);
  reading = signal<Kind | null>(null);
  /** The meter did not give a value: the user looks, then measures again. */
  held = signal<string | null>(null);
  doubts = signal<Doubt | null>(null);
  /** The meter shows volts and amps of one wiring. Off once its amps path opened. */
  both = signal(true);
  ended = signal('');
  skipped = signal<Step[]>([]);
  noLink = signal(false);
  /** The last calibration was not finished. */
  broken = signal(false);
  choice: Choice = FIRST_CHOICE;
  meter: Meter | null = null;
  private ask: Ask; private tickS: number; private alive = false; private measuring = ''; private run = 0; private taps = new Map<string, Still>(); private busy = false; private opened = false; private sure: number | null = null;
  constructor(ask: Ask, tickS = 0.5) { this.ask = ask; this.tickS = tickS; }

  job(): Job | null { return this.jobs.value[this.at.value] ?? null; }
  kind(): Kind { const j = this.job(); return j && needsLoad(j.step) ? 'A' : 'V'; }

  /** Is the firmware new enough? Ends what an earlier window left running. */
  async probe() {
    let a: string;
    try { a = await this.ask(`${Q}STAT?`); } catch { this.phase.value = 'old'; return; }
    const s = parseStat(a);
    this.stat.value = s;
    // A page that was closed or loaded again left its run behind: output off, the old calibration back.
    if (s && (s.state !== 'IDLE' || s.unsaved)) { await this.send('ABOR').catch(() => undefined); this.broken.value = true; }
    else if (s && ['ABORTED', 'LOST', 'TURNEDOFF', 'NOTSETTLED'].includes(s.note)) this.broken.value = true;
    this.phase.value = s ? 'setup' : 'old';
  }
  async begin(c: Choice, m: Meter | null) {
    this.choice = c; this.meter = m; this.jobs.value = plan(c); this.at.value = 0; this.rows.value = []; this.wires.value = NO_WIRES; this.known.value = false; this.both.value = m ? m.auto : true; this.applied = false; this.trusted = false; this.asks.value = false; this.skipped.value = []; this.ended.value = '';
    this.phase.value = 'run'; this.alive = true;
    await this.start();
    void this.loop(++this.run);
  }
  private async loop(run: number) {
    // A refused line is said and the run goes on looking: it never stands still without a word.
    while (this.alive && run === this.run) { try { await this.tick(); } catch (e) { this.said.value = refusedText(reason(e)); } await pause(this.tickS); }
  }
  private clear() { this.said.value = null; this.trouble.value = null; this.held.value = null; this.still.value = null; this.doubts.value = null; this.reading.value = null; this.measuring = ''; this.opened = false; }
  /** Begins the part that stands at `at`, or ends with the result. */
  private async start(): Promise<void> {
    this.clear(); this.refused.value = null; this.taps.clear();
    const j = this.job();
    if (!j) { this.phase.value = 'result'; return; }
    try { await this.ask(startLine(this.choice, j)); } catch (e) {
      this.refused.value = refusedText(reason(e));
      // A refused start holds the unit all the same: it is given back, unless that would drop what earlier parts brought.
      if (!this.rows.value.length && !this.applied) await this.send('ABOR').catch(() => undefined);
      return;
    }
    await this.tick();
  }

  /** One look at the unit, and what follows from it. */
  async tick(): Promise<void> {
    if (this.busy) return;
    this.busy = true;
    try {
      let s: Stat | null;
      try { s = parseStat(await this.ask(`${Q}STAT?`)); this.noLink.value = false; } catch { this.noLink.value = true; return; }
      if (!s) return;
      this.stat.value = s;
      if (this.phase.value === 'saving') {
        if (s.state === 'IDLE') { if (s.note === 'SAVED') { this.phase.value = 'saved'; this.alive = false; } else this.end(s.note); }
        return;
      }
      if (this.phase.value === 'result') { if (['ABORTED', 'LOST'].includes(s.note) || !s.unsaved && this.changed()) this.end(s.note); return; }
      if (this.phase.value !== 'run' || this.refused.value) return;
      const j = this.job()!;
      // Only the change to volts tells: a change of the amps range opens the path for a moment too.
      if (s.note === 'OPEN' && !this.opened && this.reading.value === 'V') { this.opened = true; if (this.meter) this.both.value = false; }
      if (s.state === 'IDLE') return this.end(s.note);
      if (s.state === 'WIRE') {
        const need = wiresFor(this.choice, j, s.note), found = j.part === 'ZERO' && s.note === 'LOADON' ? 'NOTFREE' : s.note;
        if (s.note === 'OFF' || s.note === 'ON' || s.note === 'NONE') {
          this.trouble.value = null;
          // The dial has to move first: the user says when.
          if (this.known.value && sameWires(need, this.wires.value) && !ownCurrent(j, s.note) && !loadToZero(need, s.note)) { await this.send('NEXT'); const t = parseStat(await this.ask(`${Q}STAT?`)); if (t) this.stat.value = t; }
        } else this.trouble.value ??= troubleFor(found, this.kind(), need.load ?? null, need.socket) ?? { title: 'The wiring test failed', todo: ['Compare the wires with the picture.'], show: 'none' };
      } else if (s.state === 'DONE') await this.finish(j, s);
      else if (s.state === 'TEST' || s.state === 'READ') { if (this.meter) void this.measure(j, s); } else this.still.value = null;
    } finally { this.busy = false; }
  }
  private changed() { return this.rows.value.some(r => !r.check && taken(r)); }
  private end(note: string) { this.clear(); this.ended.value = note; this.phase.value = 'ended'; this.alive = false; }
  private async send(what: string) { await this.ask(Q + what); }

  /** The user says the wires are as shown. */
  async wired() {
    const s = this.stat.value, j = this.job(); if (s?.state !== 'WIRE' || !j) return;
    // One NEXT only: a look at the unit that runs now would send a second one, which is refused.
    while (this.busy) await pause(0.01);
    if (this.stat.value?.state !== 'WIRE') return;
    this.busy = true;
    this.known.value = true; this.wires.value = wiresFor(this.choice, j, s.note); this.trouble.value = null; this.said.value = null;
    try {
      if (this.meter?.auto && ownCurrent(j, s.note)) { this.meter.span(0.4e-3); await this.meter.one('A'); }
      await this.send('NEXT');
    } catch (e) { this.said.value = e instanceof MeterTrouble ? e.message : refusedText(reason(e)); } finally { this.busy = false; }
    await this.tick();
  }
  private key(j: Job, s: Stat) { return `${this.at.value}:${j.part}:${s.state}:${s.point}`; }

  /** A value the user typed. True when the unit took it. */
  async give(value: number, step: number, volts?: number, tap?: Still): Promise<boolean> {
    const s = this.stat.value, j = this.job(); if (!s || !j) return false;
    this.said.value = null; this.trouble.value = null;
    const key = `${this.at.value}:${s.point}`, test = s.state === 'TEST', line = `VAL ${valText(value, step)}${volts === undefined ? '' : `,${valText(volts, 1e-7)}`}`;
    if (!this.trusted && j.part === 'VOLT' && !test && s.point <= 3) {
      const off = Math.abs(value - s.volts);
      if (off > 0.02 && off > Math.abs(s.volts) * 0.01 && this.sure !== value) {
        // A meter that is wrong all the way would pass every later check: nothing stands before these points.
        this.sure = value; this.last = 'far'; this.asks.value = !!this.meter;
        this.said.value = `${(off * 1000).toFixed(0)} mV from the unit. Is the meter right?${this.meter ? '' : ' Then press Next again.'}`;
        return false;
      }
    }
    this.sure = null;
    // The unit may need a moment more than its state says: its own mean has to be long enough.
    const send = async () => { for (let i = 0; ; i++) try { return await this.send(line); } catch (e) { if (reason(e) !== 'not still yet' || i >= 12) throw e; await pause(this.tickS); const n = parseStat(await this.ask(`${Q}STAT?`)); if (n?.state !== s.state || n.point !== s.point) throw e; } };
    try { await send(); } catch (e) {
      const why = reason(e), w = wiresFor(this.choice, j, 'ON');
      const t = troubleFor(why, this.kind(), w.load, w.socket);
      if (t) this.trouble.value = t; else this.said.value = refusedText(why);
      this.last = why;
      return false;
    }
    this.last = '';
    if (!test) this.taps.set(key, tap ?? { still: true, mean: value, span: 0, n: 1, waited: 0, limit: 0, all: [{ t: 0, value, step }] });
    this.still.value = null; this.reading.value = null; this.measuring = ''; this.opened = false;
    // The next point is seen before anybody can send this value again.
    while (this.busy) await pause(0.01);
    await this.tick();
    return true;
  }
  private last = ''; private applied = false; private trusted = false;
  /** The first voltages differ much: the user has to say that the meter is right. */
  asks = signal(false);
  confirm() { this.trusted = true; this.asks.value = false; this.again(); }

  /** Connected meter: waits until it stands still, and passes what it shows. */
  private async measure(j: Job, s: Stat) {
    const key = this.key(j, s), m = this.meter!;
    if (this.measuring === key || this.held.value || this.trouble.value) return;
    this.measuring = key;
    const run = this.run, off = () => !this.alive || run !== this.run || this.measuring !== key;
    const seen = (x: Still) => { if (!off()) this.still.value = x; };
    try {
      const kind = this.kind();
      if (kind === 'A') m.span((this.stat.value?.setA || s.setA) * 1.1);
      let volts: number | undefined, first = null as number | null;
      if (kind === 'A' && s.state === 'READ' && m.auto && this.both.value) {
        this.reading.value = 'V';
        const v = await m.steady('V', { least: 1, seen, stop: off });
        if (this.both.value) volts = v.mean;
      }
      for (let tries = 0; ; tries++) {
        this.reading.value = kind; this.still.value = null;
        await m.one(kind);
        for (let i = 0; i < 40 && this.stat.value?.note === 'OPEN'; i++) await pause(0.25);
        if (off()) return;
        // First it comes to rest, then the unit and the meter measure the same seconds.
        await m.steady(kind, { seen, stop: off });
        await this.send('TAKE').catch(() => undefined);
        const a = await m.steady(kind, { least: 2, seen, stop: off });
        if (off()) return;
        this.doubts.value = doubt(kind, a.mean, kind === 'V' ? this.stat.value!.volts : this.stat.value!.amps);
        const step = (a.all[a.all.length - 1].step || 1e-9) / 10;
        // "sure?": measured once more. The same again counts.
        const value: number = first !== null && Math.abs(a.mean - first) <= a.limit ? first : a.mean;
        if (await this.give(value, step, this.both.value ? volts : undefined, a)) return;
        if (this.last !== 'sure?' || tries >= 2) break;
        first = value;
      }
      if (this.measuring === key) this.held.value = this.said.value ?? (this.trouble.value as Trouble | null)?.title ?? 'The unit refused.';
    } catch (e) { if (!off()) this.held.value = (e as Error).message; } finally { if (this.measuring === key) this.measuring = ''; }
  }
  /** After the user has looked at the meter. */
  again() { this.asks.value = false; this.held.value = null; this.trouble.value = null; this.said.value = null; this.still.value = null; this.measuring = ''; void this.tick(); }

  private async finish(j: Job, s: Stat) {
    await this.send('APPL'); this.applied = true;
    if (j.part !== 'FINE' && j.part !== 'ZERO' && j.part !== 'LIM') {
      const rows: Row[] = [];
      for (let n = 1; n <= s.points; n++) {
        const p = parsePoint(await this.ask(`${Q}POIN? ${n}`)); if (!p) continue;
        const t = this.taps.get(`${this.at.value}:${n}`);
        rows.push({ ...p, part: j.part, step: j.step, check: j.set === 'CHEC', n, kind: needsLoad(j.step) ? 'A' : 'V', span: t?.span ?? 0, count: t?.n ?? 0, waited: t?.waited ?? 0, step1: t?.all[t.all.length - 1]?.step ?? NaN, all: t?.all.map(x => x.value) ?? [] });
      }
      this.rows.value = [...this.rows.value, ...rows];
    }
    if (!this.alive) return; // stopped while the unit answered: another STAR would turn its output on again
    this.at.value++;
    // STAR looks at the unit by itself.
    this.busy = false;
    await this.start();
  }

  private async tell(what: string) { this.clear(); try { await this.send(what); } catch (e) { this.said.value = refusedText(reason(e)); } await this.tick(); }
  skipPoint() { return this.tell('SKIP'); }
  back() { this.taps.delete(`${this.at.value}:${(this.stat.value?.point ?? 1) - 1}`); return this.tell('BACK'); }
  /** Leaves the rest of this step out. */
  async skipStep() {
    const j = this.job(); if (!j) return;
    if (!this.skipped.value.includes(j.step)) this.skipped.value = [...this.skipped.value, j.step];
    let i = this.at.value; while (this.jobs.value[i]?.step === j.step) i++;
    this.at.value = i; await this.start();
  }
  /** The part again, perhaps with another resistor. */
  async restart(c?: Choice) { if (c) { this.choice = c; } await this.start(); }

  async save() {
    this.said.value = null;
    try { await this.send('SAVE'); this.phase.value = 'saving'; if (!this.alive) { this.alive = true; void this.loop(++this.run); } } catch (e) { this.said.value = refusedText(reason(e)); }
  }
  /** Ends: output off, old calibration in force. */
  async stop() { this.alive = false; this.run++; this.measuring = ''; try { await this.send('ABOR'); } catch { /* the unit does it by itself after 90 s */ } }
}
