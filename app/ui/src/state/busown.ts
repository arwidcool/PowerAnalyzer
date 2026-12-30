// The unit's own transfers on the logic port, at their place in the live stream. The strip on the plot and the Log tab show them.
import { signal, effect } from '@preact/signals';
import { placeAt } from '@/engine/live/client';
import { link, SPS } from './stream';
import { has } from './unit';
import { messages, MSG_MAX, type BusMsg } from './busmsg';
import { LOGIC_SPS, type Proto } from './logicmath';
import { gotItems, newTimes, readTimes, sentItems, uartBits, type Set1, type Timed } from './busownmath';

const KEEP = 2000, TRIES = 20, LATE_MS = 100;
export const busOwn = signal<BusMsg[]>([]);
let of = -1;
effect(() => { const id = link.value?.id ?? -1; if (id !== of) { of = id; busOwn.value = []; } });

const add = (bus: Proto, items: number[], hex: boolean) => {
  if (!items.length) return;
  const m = messages(bus, Float64Array.from(items), Infinity, hex);
  busOwn.value = [...busOwn.peek(), ...m].sort((a, b) => a.t0 - b.t0).slice(-KEEP);
};
/** Sample numbers of the unit in samples of the stream. The stream can be some ms behind the answer. */
async function places(run: number, at: number[]): Promise<number[]> {
  const l = link.peek(), want = at.filter(x => x > 0);
  let t = await placeAt(run, want);
  for (let i = 0; i < TRIES && t.some(isNaN) && l === link.peek(); i++) { await new Promise(r => setTimeout(r, LATE_MS)); t = await placeAt(run, want); }
  let k = 0; return at.map(x => (x > 0 ? t[k++] * SPS : NaN));
}

/** How many transfers the unit counts now, null when it does not say. */
export async function transfersNow(): Promise<number | null> {
  const l = link.peek(); if (!l || !has('DIGTIME')) return null;
  try { return readTimes(await l.scpi('DIG:TIME?'))?.n ?? null; } catch { return null; }
}
export interface Own { bus: Proto; hz: number; set: Set1; hex: boolean; /** Bytes sent and read, for each command. */ parts: { sent: number[]; got: number[] | null }[]; addr?: number; failed?: boolean }
/** What was sent since the count `had`. */
export async function ownSent(had: number | null, o: Own) {
  const l = link.peek(); if (had === null || !l) return;
  try {
    const t = readTimes(await l.scpi('DIG:TIME?')); if (!t) return;
    const at = newTimes(t, had).slice(-o.parts.length);
    for (let i = 0; i < at.length; i++) {
      const a = at[i], p = o.parts[i + o.parts.length - at.length]; if (!a) continue;
      const s = await places(t.run, a); if (isNaN(s[0]) || l !== link.peek()) continue;
      add(o.bus, sentItems(o.bus, s, o.hz, o.set, p.sent, p.got, o.addr, o.failed), o.hex);
    }
  } catch { /* the transfer itself was reported */ }
}
let gotEnd = -Infinity;
export async function ownGot(r: Timed, hz: number, set: Set1, hex: boolean) {
  if (!r.bytes.length) return;
  const s = await places(r.run, r.pieces.map(p => p.at)); if (s.some(isNaN)) return;
  const items = gotItems(r.bytes, r.pieces.map((p, i) => ({ n: p.n, at: s[i] })), uartBits(set.uart) * LOGIC_SPS / hz, gotEnd <= s[0] ? gotEnd : -Infinity);
  // What follows at once belongs to the same line.
  const L = busOwn.peek(), k = L.reduce((a, m, i) => (m.bus === 'UART' && m.lane === 1 ? i : a), -1), q = L[k], len = items[1] - items[0];
  if (q?.b && q.b.length < 6 * MSG_MAX && q.b[q.b.length - 2] !== 10 && items[0] - gotEnd < 4 * len + 0.02 * SPS && q.t1 === gotEnd) { busOwn.value = L.filter((_, i) => i !== k); items.unshift(...q.b); }
  gotEnd = items[items.length - 5];
  add('UART', items, hex);
}
