// The ways to a multimeter: the browser's own serial port where the page has it, else the helper of the Python package
// (python/poweranalyzer/meter.py), which serves this page on http://localhost and holds the meter.
import type { MeterCfg } from './metersets.ts';

export interface Wire {
  /** Sends a line. With `answer`: everything that comes until the meter is quiet, as it came. '' when nothing came. */
  ask(text: string, answer: boolean, wait?: number): Promise<string>;
  /** Whole lines of a meter that sends by itself. */
  listen(wait?: number): Promise<string[]>;
  close(): Promise<void>;
}
const EOL = { lf: '\n', cr: '\r', crlf: '\r\n' };

/* ---------- Web Serial ---------- */
interface Port { open(o: object): Promise<void>; close(): Promise<void>; readable: ReadableStream<Uint8Array> | null; writable: WritableStream<Uint8Array> | null }
interface SerialApi { requestPort(): Promise<Port> }
/** The page has serial ports: Chrome, Edge and newer Firefox, and only on a secure address or localhost. */
export const webSerial = (): SerialApi | null => (typeof navigator !== 'undefined' && (globalThis as { isSecureContext?: boolean }).isSecureContext !== false ? (navigator as unknown as { serial?: SerialApi }).serial ?? null : null);

export async function openSerial(c: MeterCfg, api = webSerial()): Promise<Wire> {
  if (!api) throw new Error('This page has no serial ports.');
  let port: Port;
  try { port = await api.requestPort(); } catch (e) { throw new Error((e as Error).name === 'NotFoundError' ? 'No port chosen.' : 'The browser refused the port.'); }
  const parity = { N: 'none', E: 'even', O: 'odd' }[c.frame[1]] ?? 'none';
  try { await port.open({ baudRate: c.baud, dataBits: Number(c.frame[0]), parity, stopBits: Number(c.frame[2]) }); } catch { throw new Error('The port is open in another program.'); }
  return streamWire(port, EOL[c.eol]);
}
/** A wire on a pair of byte streams. */
export function streamWire(port: Pick<Port, 'readable' | 'writable' | 'close'>, eol: string): Wire {
  let buf = '', at = 0, gone = false, woke = null as (() => void) | null;
  const reader = port.readable!.getReader(), text = new TextDecoder('latin1');
  void (async () => {
    try { for (;;) { const { value, done } = await reader.read(); if (done) break; buf = (buf + text.decode(value, { stream: true })).slice(-65536); at = Date.now(); woke?.(); } } catch { /* unplugged */ }
    gone = true; woke?.();
  })();
  const more = (ms: number) => new Promise<void>(r => { const t = setTimeout(() => go(), ms); const go = () => { clearTimeout(t); woke = null; r(); }; woke = go; });
  const check = () => { if (gone) throw new Error('The meter is gone.'); };
  const write = async (s: string) => { const w = port.writable!.getWriter(); try { await w.write(Uint8Array.from(s, x => x.charCodeAt(0) & 255)); } catch { throw new Error('The meter is gone.'); } finally { w.releaseLock(); } };
  return {
    async ask(line, answer, wait = 5) {
      check(); buf = '';
      await write(line + eol);
      if (!answer) return '';
      const end = Date.now() + wait * 1000;
      while (Date.now() < end) {
        if (/[\r\n]$/.test(buf) && buf.trim() && Date.now() - at > 60) break;
        await more(30); check();
      }
      return buf;
    },
    async listen(wait = 2) {
      const end = Date.now() + wait * 1000;
      for (;;) {
        check();
        const l = buf.split(/[\r\n]+/), rest = l.pop()!, whole = l.filter(s => s.trim());
        if (whole.length) { buf = rest; return whole; }
        if (Date.now() >= end) return [];
        await more(50);
      }
    },
    async close() { gone = true; try { await reader.cancel(); reader.releaseLock(); await port.close(); } catch { /* gone already */ } },
  };
}

/* ---------- The helper ---------- */
export interface Ports { serial: { id: string; name: string }[]; visa: { id: string; name: string }[]; noSerial: string | null; noVisa: string | null }
export async function helper<T>(what: string, o: object = {}, get = fetch): Promise<T> {
  let r: Response;
  try { r = await get(`/_meter/${what}`, { method: 'POST', headers: { 'Content-Type': 'application/json', 'X-PA-Meter': '1' }, body: JSON.stringify(o), cache: 'no-store' }); } catch { throw new Error('The meter helper is closed.'); }
  if (!r.ok) throw new Error('The meter helper refused.');
  const a = await r.json() as T & { error?: string };
  if (a.error) throw new Error(a.error);
  return a;
}
/** This page comes from the helper. Only asked on this PC's own address. */
export async function helperHere(host = location.hostname, get = fetch): Promise<boolean> {
  if (!/^(localhost|127\.0\.0\.1)$/.test(host)) return false;
  try { return (await helper<{ meter?: number }>('hello', {}, get)).meter === 1; } catch { return false; }
}
export async function openHelper(c: MeterCfg, get = fetch): Promise<Wire> {
  const o = c.way === 'net' ? { way: 'net', host: c.host.trim(), port: c.tcp } : { way: c.way, port: c.port, baud: c.baud, frame: c.frame };
  await helper('open', { ...o, eol: c.eol }, get);
  return {
    ask: async (text, answer, wait = 5) => (await helper<{ answer: string }>('ask', { text, answer, wait }, get)).answer,
    listen: async (wait = 2) => (await helper<{ lines: string[] }>('listen', { wait }, get)).lines,
    close: async () => { await helper('close', {}, get).catch(() => undefined); },
  };
}
