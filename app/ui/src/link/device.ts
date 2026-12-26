// Device link: the web app was served by the unit (SD card), so the unit is this page's own host.
// Endpoints are the firmware's to add (docs/DEVICE-WEB.md): /ws/scpi text lines, /ws/stream binary PAS1 frames, /ws/stream5 the same with up
// to 5 frames in a message (word WSGROUP): on a busy PC the browser takes many small messages too slowly.
// /ws/stream6 (word PACK): the same packed, about 3 times smaller, so the unit holds longer pauses. unpack.ts undoes it.
import type { Link } from './types';
import { parseLine } from '../state/scpi.ts';
import { silence } from './silence.ts';
import { unpack } from './unpack.ts';

const OPEN_MS = 12000;
/** A question this long without an answer: the error queue is asked too. */
const SLOW_MS = 2000;
/** The unit's word list is waited for this long before the stream opens. */
const CAPS_MS = 3000;
/** The unit gives its live data to one page at a time. */
export const TAKEN = 'The unit is open in another page.';
const ERR_LINE = /^\s*-?\d+\s*,\s*"([^"]*)"\s*$/;

/** What the link needs of the stream's socket: the browser's own, or one on another thread (engine/live/rx.ts). */
export interface StreamSocket { onopen: ((e: any) => void) | null; onerror: ((e: any) => void) | null; onmessage: ((e: any) => void) | null;
  /** Closed by the unit, or silent. */
  onlost: (() => void) | null; close(): void }
export function plainSocket(url: string): StreamSocket {
  const ws = new WebSocket(url); ws.binaryType = 'arraybuffer';
  let quiet: ReturnType<typeof silence> | null = null;
  const s: StreamSocket = { onopen: null, onerror: null, onmessage: null, onlost: null, close() { quiet?.stop(); ws.onclose = null; ws.close(); } };
  ws.onopen = e => { quiet = silence(() => s.onlost?.()); s.onopen?.(e); };
  ws.onerror = e => s.onerror?.(e);
  ws.onclose = () => { quiet?.stop(); s.onlost?.(); };
  ws.onmessage = e => { quiet?.seen(); s.onmessage?.({ data: unpack(e.data) }); };
  return s;
}

export async function deviceLink(host = location.host, socket = plainSocket, wait = OPEN_MS): Promise<Link> {
  const scpiWs = new WebSocket(`ws://${host}/ws/scpi`);
  let streamWs: StreamSocket | null = null;
  const subs = new Set<(b: Uint8Array) => void>();
  const waiting: { res: (s: string) => void; rej: (e: Error) => void }[] = [];
  // Both sockets, or no link. The unit serves 4 connections and the rest wait in line: closing these sooner and trying
  // again only puts them at the end of it.
  const opened = (ws: Pick<StreamSocket, 'onopen' | 'onerror'>, refused: string, late = refused) => new Promise<void>((res, rej) => {
    ws.onopen = () => res(); ws.onerror = () => rej(new Error(refused)); setTimeout(() => rej(new Error(late)), wait);
  });
  let onChange: (() => void) | null = null;
  // "!" is no answer: a setting changed (word NOTIFY).
  scpiWs.onmessage = e => { const a = String(e.data); if (a === '!') onChange?.(); else waiting.shift()?.res(a); };
  // No answer comes any more: whoever waits is told, else the poll would wait for ever.
  const drop = () => { for (const w of waiting.splice(0)) w.rej(new Error('Link lost.')); };
  scpiWs.onclose = drop;
  const ask = () => new Promise<string>((res, rej) => waiting.push({ res, rej }));
  /** Questions without an answer yet, and the read of the error queue made for one. */
  type Asked = { err?: Promise<string>; all?: Promise<string>[] };
  const open1 = new Set<Asked>();
  const readErr = (o: Asked) => {
    if (!o.err) { o.err = ask(); o.err.catch(() => {}); if (scpiWs.readyState === WebSocket.OPEN) scpiWs.send('SYST:ERR?'); }
    return o.err;
  };
  let lost = false, onLost: (() => void) | null = null;
  const link: Link = {
    kind: 'device', id: 0,
    where: host,
    async scpi(line) {
      if (scpiWs.readyState !== WebSocket.OPEN) throw new Error('Link lost.');
      const cmds = parseLine(line);
      if (cmds.some(c => c.query) && cmds.every(c => c.query)) {
        // Questions only: one line. *STB? behind them always answers, so a line with only the status byte was refused,
        // and its bit 2 says that the error queue holds something. Only then the queue is read.
        const o: Asked = {};
        open1.add(o);
        const p = ask(), slow = setTimeout(() => readErr(o), SLOW_MS);
        scpiWs.send(`${line};*STB?`);
        let a: string;
        try { a = await p; } finally { clearTimeout(slow); open1.delete(o); }
        const no = ERR_LINE.exec(a);
        // The unit dropped the line whole: this was the queue's answer, and its own place in the line goes.
        if (no) { waiting.shift(); o.err?.catch(() => {}); throw new Error(`${no[1]}.`); }
        const cut = a.lastIndexOf(';'), left = !(+a.slice(cut + 1) & 4) && cut >= 0;
        if (!left || o.err) {
          await readErr(o);
          // Read for several questions at once: the error may have come with another one's read.
          const e = (await Promise.all(o.all ?? [readErr(o)])).map(x => /^\s*(-?\d+)\s*,\s*"?(.*?)"?\s*$/.exec(x)).find(m => m && +m[1] !== 0);
          if (cut < 0) throw new Error(e ? `${e[2]}.` : 'No answer from the unit.');
        }
        return a.slice(0, cut);
      }
      // A setting must not get the error of a question before it: that one is read first, in the same go.
      const all = [...open1].map(readErr);
      for (const o of open1) o.all ??= all;
      if (cmds.some(c => c.query)) {
        // The unit may drop a line with settings whole, and then only the error queue answers: its answer ends in a
        // text. The queue is read in the same go: read later, a setting sent in between would get this error.
        const p = ask(), q = ask();
        scpiWs.send(`${line};*STB?`); scpiWs.send('SYST:ERR?');
        const a = await p, no = ERR_LINE.exec(a);
        // Only one answer came: the second one's place in the line goes to whoever asked next.
        if (no) { waiting.shift(); q.catch(() => {}); throw new Error(`${no[1]}.`); }
        const e = /^\s*(-?\d+)\s*,\s*"?(.*?)"?\s*$/.exec(await q), cut = a.lastIndexOf(';');
        if (cut >= 0) return a.slice(0, cut);
        throw new Error(e && +e[1] !== 0 ? `${e[2]}.` : 'No answer from the unit.');
      }
      // A setting has no answer, so a refusal would stay unseen: ask the error queue right behind it (one send, so
      // no other line gets between) and turn a non-zero code into the error the caller shows as a toast.
      const e = ask();
      scpiWs.send(line);
      scpiWs.send('SYST:ERR?');
      const m = /^\s*(-?\d+)\s*,\s*"?(.*?)"?\s*$/.exec(await e);
      if (m && +m[1] !== 0) throw new Error(`${m[2]}.`);
      return '';
    },
    onStream(cb) { subs.add(cb); return () => subs.delete(cb); },
    onChange(cb) { onChange = cb; },
    onLost(cb) { onLost = cb; if (lost) cb(); },
    close() { onLost = null; scpiWs.close(); streamWs?.close(); subs.clear(); drop(); },
  };
  try {
    await opened(scpiWs, 'No link to the unit.');
    // Older firmware refuses the question.
    const caps = await Promise.race([link.scpi('SYST:CAP?').catch(() => ''), new Promise<string>(r => setTimeout(() => r(''), CAPS_MS))]);
    const has = caps.split(',').map(w => w.trim());
    if (has.includes('NOTIFY')) scpiWs.send('NOTIFY');
    const s = streamWs = socket(`ws://${host}/ws/${has.includes('PACK') ? 'stream6' : has.includes('WSGROUP') ? 'stream5' : 'stream'}`);
    s.onmessage = e => { const b = new Uint8Array(e.data as ArrayBuffer); subs.forEach(cb => cb(b)); };
    s.onlost = () => { lost = true; onLost?.(); };
    // The unit answers but keeps its one stream: another page has it.
    await opened(s, TAKEN, 'No live stream from the unit.');
  } catch (e) { scpiWs.close(); streamWs?.close(); throw e; }  // the caller shows the error
  return link;
}
