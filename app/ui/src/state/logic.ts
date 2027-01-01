// Logic section: what the user set, the state of the digital port, and the transfers. Every command goes out only on
// something the user pressed. Commands: docs/LOGIC-FIRMWARE-SPEC.md.
import { signal, computed, effect } from '@preact/signals';
import { useEffect } from 'preact/hooks';
import { link, nowS } from './stream';
import { caps, has, why, locked } from './unit';
import { ownGot, ownSent, transfersNow } from './busown';
import { readTimed } from './busownmath';
import { viewOnly } from './viewonly';
import { showToast } from './ui';
import { pinLevels } from './pins';
import { groupFor, groupOf, readAs } from './logicview';
import { beforeArm, trig } from './trigger';
import { MAX_BYTES, READ_MAX, TIMED_MAX, PROTO_MASK, cmd, parseHex, fromHex, readDec, readScan, readSend, readUart, spaced, type DecSet, type Proto, type SendSet, type Short } from './logicmath';

const automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
const KEY = 'pa.logic';

/* ---------- set-up, kept and saved in projects ---------- */
export type View = 'Lines' | 'Decode' | 'Send';
export const VIEWS: View[] = ['Lines', 'Decode', 'Send'];
export type I2cOp = 'write' | 'read' | 'wrrd';
export interface Saved { name: string; proto: Proto; as: 'text' | 'hex'; text: string; end: SendSet['end']; op: I2cOp; addr: string; n: number }
export const view = signal<View>('Lines');
export const dec = signal<DecSet>(readDec(null));
export const snd = signal<SendSet>(readSend(null));
export const saved = signal<Saved[]>([]);
export const pulseUs = signal(1000);
export const SAVED_MAX = 40;
const okSaved = (x: any): Saved | null => (x && typeof x.name === 'string' && typeof x.text === 'string' && ['UART', 'I2C', 'SPI'].includes(x.proto)
  ? { name: x.name.slice(0, 24), text: x.text.slice(0, 1200), proto: x.proto, as: x.as === 'hex' ? 'hex' : 'text', end: readSend(x).end, op: ['write', 'read', 'wrrd'].includes(x.op) ? x.op : 'write',
    addr: typeof x.addr === 'string' ? x.addr.slice(0, 7) : '', n: Number.isInteger(x.n) && x.n > 0 && x.n <= MAX_BYTES ? x.n : 1 } : null);
/** A project's settings, or the saved ones at start. */
export function applyLogic(s: Record<string, string>) {
  let o: any = null; try { o = JSON.parse(s[KEY] ?? 'null'); } catch { /* damaged: defaults */ }
  view.value = VIEWS.includes(o?.view) ? o.view : 'Lines';
  dec.value = readDec(o?.dec); snd.value = readSend(o?.snd);
  saved.value = Array.isArray(o?.saved) ? o.saved.map(okSaved).filter((x: Saved | null): x is Saved => !!x).slice(0, SAVED_MAX) : [];
  pulseUs.value = Number.isInteger(o?.pulse) && o.pulse >= 1 && o.pulse <= 1e6 ? o.pulse : 1000;
}
applyLogic((() => { try { const v = automated ? null : globalThis.localStorage?.getItem(KEY); return v ? { [KEY]: v } : {}; } catch { return {}; } })() as Record<string, string>);
effect(() => {
  const v = JSON.stringify({ view: view.value, dec: dec.value, snd: snd.value, saved: saved.value, pulse: pulseUs.value });
  if (automated) return;
  try { localStorage.setItem(KEY, v); } catch { /* session only */ }
});
export const setDec = (p: Partial<DecSet>) => { dec.value = { ...dec.peek(), ...p }; };
export const setSnd = (p: Partial<SendSet>) => { snd.value = { ...snd.peek(), ...p }; };

/* ---------- the port ---------- */
export type Mode = 'OFF' | Proto;
export interface Port { on: boolean; level: number; dir: number; out: number; mode: Mode; listen: Mode }
export const port = signal<Port | null>(null);
/** Levels read by command, for lines that are not in the stream: time and level byte. */
export const snaps: { of: number; t: number[]; v: number[] } = { of: -1, t: [], v: [] };
/** Settings as the unit holds them, from the `?` forms. */
export const conf = signal<Partial<Record<Proto, string>>>({});

const asMode = (s: string | undefined): Mode => { const v = (s ?? '').trim().toUpperCase(); return v === 'SPI' || v === 'I2C' || v === 'UART' ? v : 'OFF'; };
/** Why a part of the port cannot be used, or undefined. */
export const whyPort = (cap: 'DIGIO' | 'DIGBUS' | 'DIGLIST') => why(cap) ?? (viewOnly.value ? 'View only.' : locked.value);
/** Lines the mode or the listening uses, and what for. */
export const busy = computed(() => { const p = port.value; return !p ? 0 : (p.mode === 'OFF' ? 0 : PROTO_MASK[p.mode]) | (p.listen === 'OFF' ? 0 : PROTO_MASK[p.listen]); });

let asking: Promise<void> | null = null;
export function readPort(): Promise<void> { return (asking ??= readPort1().finally(() => { asking = null; })); }
async function readPort1() {
  const l = link.peek(), c = caps.peek();
  if (!l || !c.has('DIGIO')) { port.value = null; return; }
  const qs = ['DIG:ENAB?', 'DIG:LEV?', 'DIG:DIR?', 'DIG:OUTP?', ...(c.has('DIGBUS') ? ['DIG:MODE?'] : []), ...(c.has('DIGLIST') ? ['DIG:LIST?'] : [])];
  let a: string[];
  try { a = (await l.scpi(qs.join(';'))).split(';').map(x => x.trim()); } catch { port.value = null; return; }
  if (link.peek() !== l) return;
  const n = a.slice(1, 4).map(Number);
  if (a.length !== qs.length || n.some(x => !Number.isInteger(x) || x < 0 || x > 255)) { port.value = null; return; }
  const p: Port = { on: /^(1|ON)$/i.test(a[0]), level: n[0], dir: n[1], out: n[2], mode: asMode(c.has('DIGBUS') ? a[4] : ''), listen: asMode(c.has('DIGLIST') ? a[a.length - 1] : '') };
  pinLevels.value = p.on ? Array.from({ length: 8 }, (_, i) => !!(p.level >> i & 1)) : null;
  const o = port.peek();
  if (!o || (Object.keys(p) as (keyof Port)[]).some(k => p[k] !== o[k])) port.value = p;
  const t = nowS();
  if (snaps.of !== l.id) { pulsed.length = 0; snaps.of = l.id; snaps.t = []; snaps.v = []; }
  if (!p.on) return;
  snaps.t.push(t); snaps.v.push(p.level);
  if (snaps.t.length > 6000) { snaps.t.splice(0, 1000); snaps.v.splice(0, 1000); }
}
/** Readings a second of the levels by command. */
export const SNAP_HZ = 10;
/** The same with the port off, or with the levels in the stream. */
const IDLE_HZ = 2;
let watchers = 0, timer = 0;
/** Reads the port while something shows it. */
export function usePort(on = true) {
  useEffect(() => {
    if (!on) return;
    if (!watchers++) { const go = async () => { await readPort(); if (watchers) timer = window.setTimeout(go, 1000 / (port.peek()?.on && port.peek()?.listen === 'OFF' ? SNAP_HZ : IDLE_HZ)); }; void go(); }
    return () => { if (!--watchers) clearTimeout(timer); };
  }, [on]);
}
/** One setting the user made. A refusal shows as a toast. */
export async function put(...lines: string[]): Promise<boolean> {
  const l = link.peek(); if (!l) return false;
  let ok = true;
  try { for (const x of lines) await l.scpi(x); } catch (e) { ok = false; showToast((e as Error).message, 5000, { kind: 'error' }); }
  await asking; await readPort();
  return ok;
}
export const setPort = (on: boolean) => put(`DIG:ENAB ${on ? 'ON' : 'OFF'}`);
/** The level first, the one the line has now, so the pin starts without a jump. */
export const makeOutput = (i: number) => { const p = port.peek(); return p ? put(`DIG:OUTP ${1 << i},${p.level & 1 << i}`, `DIG:DIR ${p.dir | 1 << i}`) : Promise.resolve(false); };
export const makeInput = (i: number) => { const p = port.peek(); return p ? put(`DIG:DIR ${p.dir & ~(1 << i)}`) : Promise.resolve(false); };
export const drive = (i: number, high: boolean) => put(`DIG:OUTP ${1 << i},${high ? 1 << i : 0}`);
/** Pulses given on an output, for the lines: too short for the readings by command. When they were asked for. */
export const pulsed: { t: number; pin: number; us: number }[] = [];
export async function pulse(i: number) {
  const t = nowS(), us = pulseUs.peek();
  if (await put(`DIG:PULS ${i},${us}`)) { pulsed.push({ t, pin: i, us }); if (pulsed.length > 500) pulsed.shift(); }
}
export const listenTo = (m: Mode) => put(`DIG:LIST ${m}`);

/* ---------- reading a bus ---------- */
/** The bus read now, or null. */
export const reading = computed<Proto | null>(() => { const p = port.value; return p?.on && p.listen !== 'OFF' ? readAs(dec.value, p.listen) : null; });
/** Samples the lines of the bus set. The port goes on with it. */
export async function startRead(): Promise<boolean> {
  const g = groupFor(dec.peek());
  if (!g) { showToast(APART, 5000, { kind: 'error' }); return false; }
  return put(...(port.peek()?.on ? [] : ['DIG:ENAB ON']), `DIG:LIST ${g}`);
}
export const APART = 'The unit samples D0 to D3, D4 and D5, or D6 and D7. Choose pins of one group.';
export const stopRead = () => listenTo('OFF');
/** Another bus or other pins. What is read now follows. */
export async function setBus(p: Partial<DecSet>) {
  const on = reading.peek() !== null; setDec(p);
  const g = groupFor(dec.peek());
  if (on && g && port.peek()?.listen !== g && !whyPort('DIGLIST')) await listenTo(g);
}
/** Samples one line, as the bus it belongs to. */
export async function readLine(i: number) { const g = groupOf(i); if (readAs(dec.peek(), g) === g) setDec({ proto: g }); await put(...(port.peek()?.on ? [] : ['DIG:ENAB ON']), `DIG:LIST ${g}`); }
/** Whether a line is in the stream. Null: not known. */
export const lineRead = (i: number) => { const p = port.value; return p ? p.on && p.listen !== 'OFF' && !!(PROTO_MASK[p.listen] >> i & 1) : null; };
// Arming on a logic line reads it, when no bus is read or driven.
beforeArm.push(() => { const s = trig.peek(), p = port.peek(); if (s.src === 'D' && !whyPort('DIGLIST') && (!p || (p.listen === 'OFF' && p.mode === 'OFF'))) void readLine(s.line); });

/* ---------- transfers ---------- */
export const confOf = (b: Proto, s: SendSet = snd.peek()) => (b === 'UART' ? cmd.uartConf(s.uart) : b === 'I2C' ? cmd.i2cConf(s.i2c.hz) : cmd.spiConf(s.spi));
let confSent: Partial<Record<Proto, string>> = {}, confFor = -1;
effect(() => { const id = link.value?.id ?? -1; if (id !== confFor) { confFor = id; confSent = {}; conf.value = {}; port.value = null; pinLevels.value = null; } });
/** Gives the bus its settings and pins. Returns the commands that were needed. */
export async function ready(b: Proto): Promise<string[]> {
  const l = link.peek(); if (!l) throw new Error('No instrument.');
  const no = whyPort('DIGBUS'); if (no) throw new Error(no);
  const did: string[] = [], c = confOf(b);
  // Asked each time: a script or the Console tab may have set the bus since.
  const q = c.replace(/ .*/, '?'), [mode, now] = (await l.scpi(`DIG:MODE?;${q}`)).split(';').map(x => x.trim());
  if (confSent[b] !== c || now !== conf.peek()[b]) { await l.scpi(c); did.push(c); confSent[b] = c; conf.value = { ...conf.peek(), [b]: (await l.scpi(q)).trim() }; }
  if (asMode(mode) !== b) { await l.scpi(`DIG:MODE ${b}`); did.push(`DIG:MODE ${b}`); }
  if (did.length) await readPort();
  return did;
}
export async function release() { await put('DIG:MODE OFF'); }

export interface Entry { id: number; at: number; k: 'sent' | 'got' | 'err' | 'note'; bus: Proto; bytes: number[]; text?: string; /** Last bytes added, ms. */ end?: number }
export const log = signal<Entry[]>([]);
const LOG_KEEP = 2000; let ids = 0;
export function note(k: Entry['k'], bus: Proto, bytes: number[], text?: string) {
  // The UART is read ten times a second: bytes that follow at once belong to the same line.
  const L = log.peek(), l = L[L.length - 1], now = Date.now();
  if (k === 'got' && bus === 'UART' && l?.k === 'got' && l.bus === 'UART' && now - (l.end ?? l.at) < 250 && l.bytes.length + bytes.length <= 256) { log.value = [...L.slice(0, -1), { ...l, bytes: [...l.bytes, ...bytes], end: now }]; return; }
  log.value = [...log.peek().slice(1 - LOG_KEEP), { id: ++ids, at: Date.now(), k, bus, bytes, text }];
}
/** Addresses that answered the last scan. */
export const found = signal<number[] | null>(null);

/** The clock the unit really set. */
const realHz = (b: Proto) => Number((conf.peek()[b] ?? '').split(',')[0]) || (b === 'UART' ? snd.peek().uart.baud : b === 'I2C' ? snd.peek().i2c.hz : snd.peek().spi.hz);
/** The bytes and the address in a command. */
const sentOf = (x: string) => { const m = /(?:[ ,])([0-9A-F]{2,})$/i.exec(x); return m && !/READ\?/i.test(x) ? parseHex(m[1]) : []; };
const addrOf = (x: string | undefined) => Number(/^DIG:I2C:\w+\?? (\d+)/.exec(x ?? '')?.[1] ?? 0);

/** One transfer. The bytes sent and read go to the log, a refusal as an error. False when it failed. */
export async function transfer(b: Proto, lines: string[], sent: number[], ans: Short['ans'], label?: string): Promise<boolean> {
  let had: number | null = null, ok = false; const tried: { sent: number[]; got: number[] | null }[] = [];
  try {
    const l = link.peek(); if (!l) throw new Error('No instrument.');
    await ready(b);
    if (b === 'I2C') freed = await timesFreed();
    if (sent.length || label) note('sent', b, sent, label);
    had = await transfersNow();
    for (const x of lines) {
      tried.push({ sent: sentOf(x), got: ans === 'bytes' ? [] : null });
      const a = await l.scpi(x);
      if (ans === 'bytes') { const r = fromHex(a); tried[tried.length - 1].got = r; note('got', b, r, label); }
      if (ans === 'scan') { found.value = readScan(a); note('got', b, found.value, found.value.length ? 'Addresses found' : 'No device answered.'); }
    }
    ok = true;
  } catch (e) { note('err', b, [], (e as Error).message); } finally { if (b === 'I2C') await sayFreed(); }
  if (ans !== 'scan') void ownSent(had, { bus: b, hz: realHz(b), set: snd.peek(), hex: snd.peek().as === 'hex', parts: tried, addr: addrOf(lines[0]), failed: !ok });
  return ok;
}
/** How often the unit had to free the bus before a transfer. Null: firmware before 0.1.60. */
const timesFreed = async () => { try { return Number(await link.peek()!.scpi('DIG:I2C:FREE?')); } catch { return null; } };
let freed: number | null = null;
async function sayFreed() {
  const n = await timesFreed();
  if (n !== null && freed !== null && n > freed) note('note', 'I2C', [], 'The bus was stuck. Freed.');
}
/** Nine clocks for a target that holds SDA. */
export async function freeBus() {
  try { await ready('I2C'); await link.peek()!.scpi('DIG:I2C:FREE'); note('note', 'I2C', [], 'Bus is free.'); } catch (e) { note('err', 'I2C', [], (e as Error).message); }
}
/** Bytes received by UART since the last look. */
async function takeUart(add: (k: Entry['k'], b: number[], text?: string) => void) {
  const l = link.peek(); if (!l) return;
  // 256 bytes an answer: full ones follow each other at once, up to what the unit can hold
  for (let k = 0; k < 20; k++) {
    const timed = has('DIGTIME') ? readTimed(await l.scpi('DIG:UART:TREA?')) : null, r = timed ?? readUart(await l.scpi('DIG:UART:READ?'));
    if (timed) await ownGot(timed, realHz('UART'), snd.peek(), snd.peek().as === 'hex');
    if (r.lost) add('err', [], `${r.lost} bytes lost`);
    if (r.bytes.length) add('got', r.bytes);
    if (r.bad) add('err', [], `${r.bad} framing or parity errors`);
    if (r.bytes.length < (timed ? TIMED_MAX : READ_MAX)) return;
  }
}
/** Reads what comes in while a tab that shows it is open and the unit is in UART mode. */
export function useUart(add: (k: Entry['k'], b: number[], text?: string) => void) {
  const on = port.value?.mode === 'UART' && !viewOnly.value, id = link.value?.id;
  useEffect(() => {
    if (!on) return;
    let t = 0, alive = true;
    const go = async () => {
      try { await takeUart(add); } catch (e) {
        await readPort();
        if (alive && port.peek()?.mode === 'UART') { add('err', [], (e as Error).message); alive = false; }
      }
      if (alive) t = window.setTimeout(go, 100);
    };
    void go();
    return () => { alive = false; clearTimeout(t); };
  }, [on, id]);
}
/** A short form of the Console tab. Answers are lines for it. */
export async function runShort(s: Short, say: (k: 'm' | 'a', t: string) => void) {
  const l = link.peek(); if (!l) throw new Error('No instrument.');
  for (const x of await ready(s.bus)) say('m', x);
  for (const x of s.lines) {
    say('m', x);
    const a = await l.scpi(x);
    if (s.ans === 'bytes') say('a', spaced(fromHex(a)));
    if (s.ans === 'scan') { const f = readScan(a); say('a', f.length ? spaced(f) : 'No device answered.'); }
  }
}
