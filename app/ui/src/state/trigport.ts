// The trigger port. In: the unit times each pulse to the sample and the app asks for them. It switches its output or
// starts its sequence itself, marks and recordings are made here. Out: what sends a pulse. The rules are in trigportmath.ts.
import { effect, signal } from '@preact/signals';
import { ask, ext, has, send } from './unit';
import { addEvent, link, resetTotals } from './stream';
import { setValue } from './volt';
import { maxOf } from './limits';
import { placeAt } from '@/engine/live/client';
import { trig, setTrig, trigPort, sendPulse } from './trigger';
import { autoMark } from './marks';
import { rec, startRecording, stopRecording } from './record';
import { newPulses, readPulses, unitAct, unitWhen, actOf, whenOf, readOwn, type InAct, type OutWhen, type OwnActs } from './trigportmath';

const KEY = 'pa.trigport';
const kept = () => { try { return localStorage.getItem(KEY); } catch { return null; } };
/** What the app does on a pulse in. */
export const own = signal<OwnActs>(readOwn(kept()));
export function setOwn(p: Partial<OwnActs>) {
  own.value = { ...own.peek(), ...p };
  try { localStorage.setItem(KEY, JSON.stringify(own.value)); } catch { /* storage off */ }
}
/** What the unit does on a pulse in, one thing: its output or its sequence. */
export const unitDoes = () => actOf(ext.value['TRIG:ACT'], '');
export const setUnitDoes = (a: InAct) => void send(`TRIG:ACT ${unitAct(a)}`);
/** What sends a pulse out. */
export const outWhen = () => whenOf(ext.value['TRIG:WHEN'], trig.value.pulse, trig.value.recPulse);
export function setOutWhen(w: OutWhen) {
  setTrig({ pulse: w === 'trig', recPulse: w === 'rec' });
  if (has('TRIGIN')) void send(`TRIG:WHEN ${unitWhen(w)}`);
}

/** Pulses since the port was set to In, and the time of the last one. */
export const pulsesIn = signal<{ n: number; last: Date | null }>({ n: 0, last: null });
const POLL_MS = 50, LATE_MS = 100, TRIES = 20;
let count = -1, busy = false;

function act(t: number) {
  trigPort(t);
  const a = own.peek(), max = maxOf('V');
  if (a.mark) autoMark(0, t, 'Trigger in');
  if (a.zero) resetTotals();
  if (a.volt !== null) { if (max !== null && a.volt > max) addEvent(`Trigger in, ${a.volt} V is over the limit of the device`, true); else void setValue('V', a.volt); }
  if ((a.rec === 'start' || a.rec === 'toggle') && !rec.peek()) void startRecording();
  else if ((a.rec === 'stop' || a.rec === 'toggle') && rec.peek()) void stopRecording();
}
async function look() {
  const l = link.peek(), r = readPulses(await ask('TRIG:EVEN?'));
  if (!r || l !== link.peek()) return;
  const { at, missed } = newPulses(r, count), first = count < 0;
  count = r.n;
  if (first || !(at.length + missed)) return;
  pulsesIn.value = { n: pulsesIn.peek().n + at.length + missed, last: new Date() };
  if (missed) addEvent(`Trigger in, ${missed} without a time`, true);
  // The samples can be some ms behind the answer.
  let t = await placeAt(r.run, at);
  for (let i = 0; i < TRIES && t.some(isNaN); i++) { await new Promise(res => setTimeout(res, LATE_MS)); if (l !== link.peek()) return; t = await placeAt(r.run, at); }
  for (const x of t) if (isNaN(x)) addEvent('Trigger in, its samples are missing', true); else act(x);
}
let timer = 0 as unknown as ReturnType<typeof setInterval>, of: unknown = null;
effect(() => {
  const l = link.value, on = !!l && has('TRIGIN') && ext.value['TRIG:PORT'] === 'IN';
  const now = on ? l : null;
  if (now === of) return;
  of = now; clearInterval(timer);
  if (!on) return;
  count = -1; pulsesIn.value = { n: 0, last: null };
  timer = setInterval(() => { if (busy) return; busy = true; void look().catch(() => {}).finally(() => { busy = false; }); }, POLL_MS);
});

let recOn = false;
effect(() => {
  const on = !!rec.value;
  if (on && !recOn && trig.peek().recPulse && ext.peek()['TRIG:PORT'] === 'OUT') void sendPulse();
  recOn = on;
});
