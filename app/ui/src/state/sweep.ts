// Running an I/V sweep: one sequence of voltage steps on the unit, measured from the raw samples that come meanwhile.
// It starts only from the Start button. However it ends, the output goes off.
import { effect, signal } from '@preact/signals';
import { loadEngine } from '@/engine/wasm';
import { Avg } from '@/engine/types';
import { Capture, MAX_ROWS } from './capture';
import { liveHeader, rawTap } from './record';
import { bootBusy } from './bootflag';
import { seqRun, startSequence } from './seqrun';
import { link, linkLost, uncorrected } from './stream';
import { ext, faultList, faultWhy, sendAll, seqLive, unit, why, V_MAX, I_MAX } from './unit';
import { maxOf } from './limits';
import { csvSettings } from './csvhead';
import { checkSweep, findStart, pointOf, stepIn, sweepRate, sweepSteps, sweepVolts, SWEEP_DEF, type Point, type SweepSet } from './sweepmath';
import { noteOff } from './offcause';

const KEY = 'pa.sweep';
function load(): SweepSet {
  try { const j = JSON.parse(localStorage.getItem(KEY) || '{}'), o: SweepSet = { ...SWEEP_DEF }; for (const k of ['start', 'stop', 'step', 'dwell', 'limit'] as const) if (typeof j[k] === 'number' && isFinite(j[k])) o[k] = j[k]; o.both = j.both === true; return o; } catch { return { ...SWEEP_DEF }; }
}
export const sweepSet = signal<SweepSet>(load());
export function setSweep(p: Partial<SweepSet>) { sweepSet.value = { ...sweepSet.peek(), ...p }; try { localStorage.setItem(KEY, JSON.stringify(sweepSet.peek())); } catch { /* this session only */ } }

export interface Sweep { set: SweepSet; volts: number[]; points: Point[]; /** Head lines of its CSV. */ head: string; state: 'on' | 'done' | 'stopped'; note: string }
/** The sweep that runs, or the last one. */
export const sweep = signal<Sweep | null>(null);

/** The lowest of the unit's ceiling, the device profile and what the unit can make. */
export function sweepLimits() {
  const top = (q: string, k: 'V' | 'I', m: number) => Math.min(m, Number(ext.value[q]) > 0 ? Number(ext.value[q]) : m, maxOf(k) ?? m);
  return { v: top('VOLT:MAX', 'V', V_MAX), i: top('CURR:MAX', 'I', I_MAX), trip: unit.value.ovp };
}
/** Why it cannot start now, or null. */
export const sweepWhy = (): string | null => why('SEQ') ?? (faultList.value.length ? faultWhy() : bootBusy.value ? 'Repeat start-up is running.' : seqLive.value?.on || seqRun.value ? 'A sequence is running.' : null);

let cap: Capture | null = null, on = 0 as unknown as ReturnType<typeof setInterval>, guess: number[] = [], start: number | null = null, stopped = '';
/** Up to here the unit has said that the sweep runs: what came later may be of an output that is off. */
let sure = -Infinity;
const total = (s: SweepSet, n: number) => n * s.dwell;
effect(() => {
  const l = seqLive.value;
  if (!l?.on || !cap?.n) return;
  // With the output off the voltage is not at the terminals.
  if (!l.waits && unit.peek().output !== false) { guess.push(cap.t1 - l.seconds); sure = cap.t1; }
  else if (guess.length && !stopped) void stopSweep('The output was turned off.');
});

/** The points whose part has come, up to `till`. Their place in time is settled once: a point shown never changes. */
function measure(all: boolean, till: number) {
  const w = sweep.peek(), c = cap;
  if (!w || !c || !c.n || !guess.length) return;
  if (start === null) {
    // The answer of the unit that came quickest is the nearest one.
    const g = Math.min(...guess), last = c.t1;
    if (!all && last < g + 0.6 + Math.min(4, w.volts.length) * w.set.dwell) return;
    start = findStart(c, w.volts, w.set.dwell, g);
    if (start === null) return;
  }
  const p = [...w.points];
  while (p.length < w.volts.length && stepIn(c, start, w.set.dwell, p.length, till)) { const x = pointOf(c, start, w.set, w.volts, p.length); if (!x) break; p.push(x); }
  if (p.length > w.points.length) sweep.value = { ...w, points: p };
}
async function finish() {
  clearInterval(on);
  const lost = !link.peek() || !!linkLost.peek(), fault = faultList.peek().length > 0;
  // The unit ends a sequence with the output off. Said again, so it is off after a stop or a refused command too.
  noteOff('by the sweep');
  const off = lost ? false : await sendAll(['OUTP OFF']);
  await new Promise(r => setTimeout(r, 300)); // the last samples are on their way
  // Run to its end: the last answer came before the last step was over.
  const n0 = sweep.peek()!, ran = !fault && !stopped && !!cap && guess.length > 0 && cap.t1 >= Math.min(...guess) + total(n0.set, n0.volts.length);
  measure(true, ran ? Infinity : sure);
  const w = sweep.peek()!, whole = w.points.length === w.volts.length;
  rawTap.value = null; cap = null;
  sweep.value = { ...w, state: whole ? 'done' : 'stopped', note: lost ? 'Connection lost. The unit ends the sweep itself.' : !off ? 'Output off refused. Check the output.'
    : whole ? '' : fault ? 'Stopped by a fault.' : stopped || (start === null ? 'The voltage did not follow the steps.' : 'Ended early.') };
}

export async function startSweep(): Promise<void> {
  const set = { ...sweepSet.peek() }, l = link.peek();
  if (!l || sweepWhy() || cap || checkSweep(set, sweepLimits()).length) return;
  const volts = sweepVolts(set), rate = sweepRate(set.dwell, total(set, volts.length), MAX_ROWS);
  const c = new Capture('sweep', new (await loadEngine()).Processor(rate, Avg.Mean, 10, Avg.Off), rate);
  const h = { ...liveHeader(), limitA: set.limit, outOff: [] as [number, number][] };
  c.start(h);
  cap = c; guess = []; start = null; stopped = ''; sure = -Infinity;
  rawTap.value = b => { if (cap === c) c.push(b); };
  sweep.value = { set, volts, points: [], state: 'on', note: '',
    head: csvSettings(h, 400_000, set.dwell * 0.4, Infinity, false, null, uncorrected.peek()).replace(/^# Set voltage:.*\n/m, `# Set voltage: ${set.start} V to ${set.stop} V${set.both ? ' and back' : ''}, ${set.step} V a step\n# Time per step: ${set.dwell} s\n`) };
  if (!(await startSequence(sweepSteps(set), 1, 'off'))) { stopped = 'Refused by the unit.'; await finish(); return; }
  on = setInterval(() => { if (!seqRun.peek()) void finish(); else measure(false, sure); }, 200);
}
/** Output first, then the steps. */
export async function stopSweep(says = 'Stopped.') { stopped = says; noteOff('by the sweep'); await sendAll(['OUTP OFF', 'SOUR:SEQ:STAT OFF']); }
