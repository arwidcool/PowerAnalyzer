// When a live check fails: the switches, the look every 200 ms and the doing. Nothing runs with all switches off.
import { effect, signal } from '@preact/signals';
import { checks, compute, measured } from './analysis';
import { decide, failed, fresh, NONE, SAVE_MAX, type Act, type Acts, type ActState, type Failed } from './checkact';
import { addEvent, link, nowS, windowCols } from './stream';
import { rec, stopRecording } from './record';
import { send, unit } from './unit';
import { win } from './view';
import { showToast } from './ui';
import type { Measured } from './checkmath';
import { noteOff } from './offcause';

const KEY = 'pa.checkActs', NAMES: Act[] = ['sound', 'save', 'stop', 'off'];
export const acts = signal<Acts>((() => { try { const v = JSON.parse(localStorage.getItem(KEY) || '{}'); return Object.fromEntries(NAMES.map(n => [n, v[n] === true])) as Acts; } catch { return NONE; } })());
/** The last thing done. */
export const lastAct = signal<{ at: Date; text: string } | null>(null);
/** Said in words by the panel, which knows the units. */
export const hooks: { say: (f: Failed) => string; save: () => Promise<void> } = { say: f => f.c.kind, save: async () => {} };

let ctx: AudioContext | null = null;
/** Two short tones. A browser gives sound only after a click on the page. */
export async function beep() {
  ctx ??= new AudioContext();
  if (ctx.state !== 'running') await Promise.race([ctx.resume(), new Promise(r => setTimeout(r, 400))]);
  if (ctx.state !== 'running') { showToast('No sound. Click the page once.', 6000, { kind: 'warn' }); return; }
  for (const at of [0, 0.22]) {
    const o = ctx.createOscillator(), g = ctx.createGain(), t = ctx.currentTime + at;
    o.frequency.value = 880; g.gain.setValueAtTime(0.0001, t); g.gain.exponentialRampToValueAtTime(0.3, t + 0.01); g.gain.exponentialRampToValueAtTime(0.0001, t + 0.16);
    o.connect(g).connect(ctx.destination); o.start(t); o.stop(t + 0.17);
  }
}
export function setAct(a: Act, on: boolean) {
  acts.value = { ...acts.peek(), [a]: on };
  if (a === 'save' && on) state = { ...state, saves: 0, lastSave: -Infinity };
  try { localStorage.setItem(KEY, JSON.stringify(acts.value)); } catch { /* storage off */ }
  if (a === 'sound' && on) void beep();
}

let state: ActState = fresh(0);
function measure(t0: number, t1: number, k: string): Measured {
  if (k === 'pulse' || k === 'sleep') return measured(compute(0, t0, t1));
  const s = windowCols(t0, t1, 1).stats;
  return { data: s.n > 0, lost: s.lost, none: s.gaps - s.lost, peak: s.a[2], mean: s.a[0], vmin: s.v[1], charge: s.q, sleep: NaN, pulses: [] };
}
const DONE: Record<Act, string> = { off: 'Output off', sound: 'Sound', stop: 'Recording stopped', save: 'Keeping last 30 s' };
export function look() {
  if (!link.peek()) return;
  const now = nowS(), r = decide(state, now, win.peek(), acts.peek(), !!unit.peek().output, s => failed(checks.peek(), s, now, win.peek(), measure));
  state = r.s;
  const todo = r.todo.filter(a => a !== 'stop' || rec.peek());
  if (!todo.length) return;
  const text = `${hooks.say(r.fails[0])}. ${todo.filter(a => a !== 'sound').map(a => DONE[a]).join('. ')}`.replace(/ $/, '');
  if (todo.includes('off')) { noteOff('by a check'); void send('OUTP OFF').then(ok => { if (!ok) addEvent('Output off for a failed check did not go through', true); }); }
  if (todo.includes('stop')) void stopRecording();
  if (todo.includes('sound')) void beep();
  if (todo.includes('save')) {
    void hooks.save();
    if (r.s.saves >= SAVE_MAX) { setAct('save', false); showToast(`Saving stopped after ${SAVE_MAX}.`, 8000, { kind: 'warn' }); }
  }
  lastAct.value = { at: new Date(), text };
  addEvent(`Check failed: ${text}`, true);
  showToast(text, 10000, { kind: 'error' });
}
let timer: ReturnType<typeof setInterval> | undefined;
effect(() => {
  const on = NAMES.some(n => acts.value[n]) && checks.value.length > 0;
  if (on && timer === undefined) { state = { ...fresh(nowS()), onAt: unit.peek().output ? -Infinity : NaN }; timer = setInterval(look, 200); }
  if (!on && timer !== undefined) { clearInterval(timer); timer = undefined; }
});
