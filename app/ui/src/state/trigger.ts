// Trigger, from the approved mockup screen 03 (trigger): a current, voltage or power edge in the stream starts a
// capture of the raw bytes around it. The test runs on every live row's min and max (each row covers every raw
// sample in it), so a spike shorter than a row still fires. The capture is cut from the raw bytes kept by the stream
// (rawCut), whole chunks, so it holds every raw sample of the window and a little more on each side.
import { signal, effect } from '@preact/signals';
import { newCapture, addTab, closeTab, tabs, type CapHeader } from './capture';
import { nowS, link, addEvent, SPS } from './stream';
import { rawCut, coreSpan, send as core } from '@/engine/live/client';
import { breather } from '@/engine/hist';
import { quiet } from './history';
import { MAGIC } from './capture';
import { desk, isDesktop } from '@/link/desktop';
import { liveClock, isoAt } from './clock';
import { relMarks } from './marks';
import { outLog } from './outlog';
import { ext } from './unit';
import { showToast } from './ui';
import { unit, faultList, faultWhy, trips } from './unit';
import { addHit, picked } from './trighist';
import { EdgeWatch, timeWatch, type TrigKind } from './trigtime';

/** D: a logic line, from the edges the engine finds in the stream. X: the trigger port, timed by the unit (trigport.ts). */
export type TrigSrc = 'I' | 'V' | 'P' | 'D' | 'X';
export type TrigEdge = 'rise' | 'fall' | 'both';
export type TrigMode = 'auto' | 'normal' | 'single';
export interface TrigSet { src: TrigSrc; /** Logic line 0 to 7. */ line: number; edge: TrigEdge; level: number; holdoff: number; mode: TrigMode; length: number; pre: number;
  /** Every capture also goes to a file (desktop app). */
  save: boolean;
  /** A pulse on the trigger port when the trigger fires. */
  pulse: boolean;
  /** A pulse on the trigger port when a recording starts. */
  recPulse: boolean;
  /** An edge, or a time (trigtime.ts): `high` and `time` count for a time only. */
  kind: TrigKind; high: boolean; time: number; hyst: number }

const KEY = 'pa.trigger';
const DEF: TrigSet = { src: 'I', line: 0, edge: 'rise', level: 0.01, holdoff: 0.05, mode: 'normal', length: 0.02, pre: 0.2, save: false, pulse: false, recPulse: false, kind: 'edge', high: true, time: 0.005, hyst: 0.05 };
function load(): TrigSet { try { return { ...DEF, ...JSON.parse(localStorage.getItem(KEY) || '{}') }; } catch { return DEF; } }

export const trig = signal<TrigSet>(load());
export function setTrig(p: Partial<TrigSet>) {
  trig.value = { ...trig.value, ...p };
  try { localStorage.setItem(KEY, JSON.stringify(trig.value)); } catch { /* storage off */ }
}
/** Off, armed (waiting for the edge), or catching (edge seen, waiting for the rest of the window). */
export const trigState = signal<'off' | 'armed' | 'catching'>('off');
export const trigCount = signal(0);
export const trigLast = signal<Date | null>(null);
/** What fired last: "D3 rise". */
export const trigWhy = signal('');
/** Pulses this app sent out of the trigger socket. */
export const pulsesOut = signal<{ n: number; last: Date | null }>({ n: 0, last: null });

const edges = new EdgeWatch();
let holdUntil = -Infinity, armedAt = 0, lastTab = 0;
let pending: { tt: number; t0: number; t1: number; forced: boolean } | null = null;

export const trigTab = () => lastTab;

/** No capture starts while a fault is live. True when refused. */
function faulted() {
  if (!faultList.peek().length) return false;
  disarm(); showToast(trips.peek().length ? 'Trigger refused: clear the fault first.' : faultWhy(), 5000, { kind: 'error' });
  return true;
}
/** Run before the trigger waits: what its source needs (state/logic.ts). */
export const beforeArm: (() => void)[] = [];
export function arm() {
  if (!link.value || faulted()) return;
  beforeArm.forEach(f => f());
  edges.reset(); holdUntil = -Infinity; armedAt = nowS(); pending = null;
  trigState.value = 'armed';
}
/** Another unit: its time starts at 0. What waits goes on from there. */
export function trigAgain() { if (trigState.peek() !== 'off') { edges.reset(); holdUntil = -Infinity; armedAt = 0; pending = null; trigState.value = 'armed'; } }
export function disarm() { trigState.value = 'off'; pending = null; }

/** One live row (seconds, min and max of current, voltage and power). Called by the stream for every new row. */
export const trigSrc = () => trig.peek().src;
export function trigRow(t: number, amn: number, amx: number, vmn: number, vmx: number, pmn: number, pmx: number, gap: boolean) {
  if (trigState.value !== 'armed' || gap) return;
  const s = trig.value;
  if (s.src === 'D' || s.src === 'X' || s.kind !== 'edge') return;
  const lo = s.src === 'I' ? amn : s.src === 'V' ? vmn : pmn;
  const hi = s.src === 'I' ? amx : s.src === 'V' ? vmx : pmx;
  const { rise, fall } = edges.row(lo, hi, s.level, Math.abs(s.level) * s.hyst);
  if (t < holdUntil) return;
  if ((s.edge !== 'fall' && rise) || (s.edge !== 'rise' && fall)) fire(t, false);
}

/** Edges of the watched line: sample numbers, negative for a fall. The trigger is at the very sample. */
export function trigEdges(e: Float64Array) {
  const s = trig.value;
  for (const x of e) {
    const t = Math.abs(x) / SPS;
    if (trigState.value !== 'armed' || s.src !== 'D') return;
    if (t < holdUntil || t < armedAt || (s.edge === 'rise' && x < 0) || (s.edge === 'fall' && x > 0)) continue;
    fire(t, false);
  }
}
/** A pulse on the trigger port. The unit took its edge. */
export function trigPort(t: number) {
  if (trigState.value === 'armed' && trig.value.src === 'X' && t >= holdUntil && t >= armedAt) fire(t, false);
}
/** Samples at which the watched time was broken. */
export function trigTimed(e: Float64Array) {
  for (const x of e) {
    const t = x / SPS;
    if (trigState.value !== 'armed' || trig.value.kind === 'edge') return;
    if (t >= holdUntil && t >= armedAt) fire(t, false);
  }
}
let watched = 'null';
// Sent again only when it changed: the engine starts its times over with each one.
effect(() => { const w = trigState.value !== 'off' ? timeWatch(trig.value) : null, j = JSON.stringify(w); if (j !== watched) { watched = j; core({ k: 'time', w }); } });
effect(() => core({ k: 'watch', line: trig.value.src === 'D' && trig.value.kind === 'edge' && trigState.value !== 'off' ? trig.value.line : -1 }));

/** One pulse out of the trigger port. The unit needs the port set to Out. */
export async function sendPulse() {
  try { const l = link.value; if (!l) return; await l.scpi('*TRG'); pulsesOut.value = { n: pulsesOut.peek().n + 1, last: new Date() }; } catch (e) { showToast(`No pulse: ${(e as Error).message}`, 5000, { kind: 'error' }); }
}

/** The capture's raw bytes as a recording file in the recordings folder. */
async function saveCapture(header: CapHeader, parts: Uint8Array[], d: Date) {
  try {
    const head = new TextEncoder().encode(MAGIC + JSON.stringify(header) + '\n');
    let s = '';
    for (const b of [head, ...parts]) for (let i = 0; i < b.length; i += 0x8000) s += String.fromCharCode(...b.subarray(i, i + 0x8000));
    const at = new Date(d.getTime() - d.getTimezoneOffset() * 60000).toISOString().replace(/[-:]/g, '').replace('T', '-').replace('.', '-').slice(0, 19);
    await desk('capture_save', { name: `trig-${at}`, base64: btoa(s) });
  } catch (e) {
    setTrig({ save: false });
    showToast(`Capture not saved: ${(e as Error).message}`, 8000, { kind: 'error' });
  }
}

/** When the first sample of a cut was taken, on this PC's clock. */
const cutStart = (at: number, t0: number): { started: string; firstAt?: string; made: string } => {
  const firstAt = isoAt(liveClock.at(at)), made = new Date().toISOString();
  return firstAt ? { started: firstAt, firstAt, made } : { started: isoAt(liveClock.at(t0)) ?? made, made };
};

/** A capture of raw stream chunks. It keeps them, so it can be exported and cropped like a recording. */
async function captureOf(name: string, header: CapHeader, parts: Uint8Array[], at: number) {
  if (!parts.length) throw new Error('No raw samples held.');
  const cap = await newCapture(name, parts.reduce((n, c) => n + c.length, 0)), rest = breather();
  cap.start(header);
  cap.align = () => at;
  for (const c of parts) { cap.push(c); await rest(); }
  await rest(true);
  cap.end();
  cap.source = new Blob([MAGIC + JSON.stringify(header) + '\n', ...parts as Uint8Array<ArrayBuffer>[]]);
  await rest(true); // a new tab draws the whole review screen: not in the same task
  return cap;
}

/** A new tab with every raw sample of t0..t1. Returns its name. */
export async function rawCapture(prefix: string, t0: number, t1: number): Promise<string> {
  const { parts, at } = await rawCut(t0, t1), u = unit.value, d = new Date();
  const header: CapHeader = { app: 'PowerAnalyzer', version: __PA_VERSION__, unit: `${u.model ?? ''} ${u.serial ?? ''}`.trim() || (link.value?.where ?? ''),
    ...cutStart(at, t0), setV: u.setV, limitA: u.limitA, marks: relMarks(0, at, t1), outOff: outLog.spans(at, t1) };
  const cap = await captureOf(`${prefix}-${d.toTimeString().slice(0, 8).replace(/:/g, '')}`, header, parts, at);
  quiet(() => { addTab(cap, [t0, t1], null); });
  return cap.name;
}

const KIND_WORD = { long: 'too long', short: 'too short', miss: 'missing' };
function fire(tt: number, forced: boolean) {
  if (faulted()) return;
  const s = trig.value;
  if (s.pulse && !forced && ext.peek()['TRIG:PORT'] === 'OUT') void sendPulse();
  pending = { tt, t0: tt - s.length * s.pre, t1: tt + s.length * (1 - s.pre), forced };
  trigState.value = 'catching';
}

/** Once per screen frame: finish a capture whose window has passed, force one in Auto mode. */
export async function trigTick() {
  const now = nowS();
  if (trigState.value === 'armed' && trig.value.mode === 'auto' && now - armedAt > Math.max(1, trig.value.length * 2)) fire(now - trig.value.length * (1 - trig.value.pre), true);
  if (trigState.value !== 'catching' || !pending || now < pending.t1) return;
  const p = pending; pending = null;
  const s = trig.value;
  holdUntil = p.tt + s.holdoff;
  if (s.mode === 'single') trigState.value = 'off'; else { trigState.value = 'armed'; armedAt = now; edges.reset(); }
  const [{ parts, at }, fig] = await Promise.all([rawCut(p.t0, p.t1), coreSpan(p.t0, p.t1)]);
  if (!parts.length) { addEvent('Capture lost: no raw samples held', true, p.tt, 'trigger'); return; }
  const u = unit.value;
  const header: CapHeader = { app: 'PowerAnalyzer', version: __PA_VERSION__, unit: `${u.model ?? ''} ${u.serial ?? ''}`.trim() || (link.value?.where ?? ''),
    ...cutStart(at, p.t0), setV: u.setV, limitA: u.limitA, marks: relMarks(0, at, p.t1), outOff: outLog.spans(at, p.t1) };
  const d = new Date();
  if (s.save && isDesktop()) void saveCapture(header, parts, d);
  const hh = (x: number) => String(x).padStart(2, '0');
  const cap = await captureOf(`trig-${hh(d.getHours())}${hh(d.getMinutes())}${hh(d.getSeconds())}${p.forced ? '-auto' : ''}`, header, parts, at);
  trigCount.value++; trigLast.value = d;
  const why = s.src === 'X' ? 'Trigger in' : `${s.src === 'D' ? `D${s.line}` : s.src} ${s.kind === 'edge' ? s.edge : KIND_WORD[s.kind]}`;
  trigWhy.value = p.forced ? 'Auto' : why;
  addEvent(p.forced ? 'Trigger, auto' : `Trigger ${why}`, false, p.tt, 'trigger');
  addHit(cap, { at: d, t: p.tt, t0: p.t0, t1: p.t1, why: p.forced ? 'Auto' : why, forced: p.forced, start: at }, fig);
  if (picked.peek() !== null) return; // an older one is looked at: the new one only joins the list
  // Normal and Auto keep one trigger tab, updated each time; Single adds its own. A capture the trigger made itself
  // never enters the undo list.
  quiet(() => {
    if (s.mode !== 'single' && lastTab && tabs.value.some(t => t.id === lastTab)) closeTab(lastTab);
    lastTab = addTab(cap, [p.t0, p.t1], p.forced ? null : p.tt);
  });
}
