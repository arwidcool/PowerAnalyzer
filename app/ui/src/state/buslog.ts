// The bus lines of the Log tab. Live: read while the unit samples a bus, whether the tab is open or not, so no line is
// missed. A recording: decoded whole when its log is shown.
import { signal, effect } from '@preact/signals';
import { useEffect, useState } from 'preact/hooks';
import { rawCut } from '@/engine/live/client';
import { runLab, useLab } from '@/engine/lab/client';
import type { LogicOut, Source } from '@/engine/lab/protocol';
import { link, nowS, SPS, RAW_KEEP } from './stream';
import type { Tab } from './capture';
import { dec, port } from './logic';
import { capOf, capSource } from './logicrun';
import { PROTOS, decCode, decFault, decMask, tooFast, type DecSet, type Proto } from './logicmath';
import { LiveMsgs, messages, type BusMsg } from './busmsg';
import { readAs } from './logicview';

const LINES_MAX = 20_000, ITEMS_MAX = 200_000, EVERY = 500, OVER = 0.03;
export interface BusLog { msgs: BusMsg[]; /** Said beside the list. */ notes: string[]; part: number | null }
const NONE: BusLog = { msgs: [], notes: [], part: null };
export const busLive = signal<BusLog>(NONE);

const speedNote = (d: DecSet, o: LogicOut) => tooFast(d.proto, d.proto === 'UART' ? d.uart.baud || o.baud : o.clock || (d.proto === 'I2C' ? d.i2c.hz : d.spi.hz));

/* ---------- live ---------- */
let log = new LiveMsgs(LINES_MAX), of = -1, end = 0, first = 0, baud = 0, bus: Proto | null = null, code = '';
/** Where the bus listened to now began: what was read before belongs to another one. */
let start = 0;
let turn: Promise<void> = Promise.resolve();
function clear() { log = new LiveMsgs(LINES_MAX); end = first = baud = 0; bus = null; code = ''; busLive.value = NONE; }

async function look(proto: Proto, alive: () => boolean) {
  const l = link.peek(); if (!l) return;
  const d: DecSet = { ...dec.peek(), proto }, fault = decFault(d);
  if (fault) { busLive.value = { ...busLive.peek(), notes: [fault] }; return; }
  const now = nowS(), fresh = !end, from = fresh ? Math.max(0, now - 1) : end / SPS - OVER;
  if (!fresh && now * SPS < end - SPS) { clear(); return; }   // the unit started again
  if (!(now > from)) return;
  const cut = await rawCut(Math.max(0, from), now);
  if (!alive() || link.peek() !== l || !cut.parts.length || !isFinite(cut.at)) return;
  const c = decCode(d), id = c.join();
  const ask = async (src: Source, since: number) => (await runLab({ what: 'logic', of: `log${l.id}`, fresh: fresh && src.kind === 'stream' && src.parts.length > 0, dec: c, keep: RAW_KEEP * SPS, list: ITEMS_MAX, since, lo: 0, hi: Math.ceil(now * SPS), ahead: 0, dt: 1 / SPS, src }).done)?.logic;
  const none: Source = { kind: 'stream', parts: [], at: 0, hold: false };
  if (bus !== proto) { if (bus) log.next(end); bus = proto; code = id; baud = 0; } else if (code !== id) { log.redo(first); code = id; baud = 0; }
  let o = await ask({ kind: 'stream', parts: cut.parts, at: Math.round(cut.at * SPS), hold: false }, log.since);
  if (!o || link.peek() !== l) return;
  // Another speed was found: all that is held was decoded again.
  if (proto === 'UART' && o.baud !== baud) { log.redo(Math.max(o.first, start)); baud = o.baud; o = await ask(none, log.since); if (!o || link.peek() !== l) return; }
  const list = o.list!, notes: string[] = [];
  end = o.last; first = Math.max(o.first, start);
  log.take(proto, list.items, o.last, d.show === 'hex');
  const fast = speedNote(d, o); if (fast) notes.push(fast);
  if (list.total > ITEMS_MAX) notes.push('Too much data. Lines are missing.');
  if (log.gone) notes.push(`${log.gone.toLocaleString('en')} older lines dropped.`);
  busLive.value = { msgs: log.all, notes, part: null };
}
effect(() => {
  const l = link.value, p = port.value, listen = p?.on ? p.listen : 'OFF';
  const as = listen === 'OFF' ? null : readAs(dec.value, listen);
  if (l && l.id !== of) { of = l.id; clear(); start = 0; }
  if (!l || !as) return;
  let on = true, timer = 0;
  const bye = useLab();
  if (bus !== as) start = end;
  // One look at a time, also over a change of the settings.
  const go = async () => {
    turn = turn.then(async () => { if (on) try { await look(as, () => on); } catch (e) { busLive.value = { ...busLive.peek(), notes: [(e as Error).message] }; } });
    await turn;
    if (on) timer = window.setTimeout(() => void go(), EVERY);
  };
  void go();
  return () => { on = false; clearTimeout(timer); bye(); };
});
/* ---------- a recording ---------- */
/** The lines of a recording. Every bus whose pins it holds is read. */
export function useBusRec(tab: Tab | null, want: boolean): BusLog {
  const [log, set] = useState<BusLog>(NONE), d = dec.value, key = PROTOS.map(p => decCode({ ...d, proto: p }).join()).join('|') + d.show;
  useEffect(() => {
    set(NONE);
    if (!tab || !want) return;
    const c = tab.cap, src = capSource(c);
    if (typeof src === 'string') { set({ ...NONE, notes: [src] }); return; }
    let alive = true, stop = () => {};
    const bye = useLab(), lo = Math.round(c.t0 * SPS), hi = Math.round((c.t1 + 1 / c.rate) * SPS);
    const run = async () => {
      const msgs: BusMsg[] = [], notes: string[] = [];
      let mask = -1;
      // The bus chosen in Decode first.
      for (const proto of [d.proto, ...PROTOS.filter(p => p !== d.proto)]) {
        const x: DecSet = { ...d, proto }, need = decMask(x);
        if (decFault(x) || (mask >= 0 && !(mask & need))) continue;
        const job = runLab({ what: 'logic', of: `${capOf(c)}log`, dec: decCode(x), list: ITEMS_MAX, lo, hi, ahead: 0, dt: 1 / SPS, src }, f => { if (alive) set(s => ({ ...s, part: f })); });
        stop = job.stop;
        const o = (await job.done)?.logic; if (!o || !alive) return;
        mask = o.mask;
        if (!mask) { notes.push('No logic samples in this recording.'); break; }
        if (!(mask & need)) continue;
        if (o.full) notes.push(`Too many edges. Held from ${(o.first / SPS).toFixed(3)} s.`);
        if (o.list!.total > ITEMS_MAX) notes.push(`${proto}: the last ${ITEMS_MAX.toLocaleString('en')} bytes.`);
        const fast = speedNote(x, o); if (fast && o.list!.total) notes.push(fast);
        msgs.push(...messages(proto, o.list!.items, o.last, d.show === 'hex'));
      }
      if (alive) set({ msgs: msgs.sort((a, b) => a.t0 - b.t0), notes: [...new Set(notes)], part: null });
    };
    run().catch(e => { if (alive) set({ ...NONE, notes: [(e as Error).message] }); });
    return () => { alive = false; stop(); bye(); };
  }, [tab?.id, tab?.cap, tab?.cap.n, key, want]);
  return log;
}
