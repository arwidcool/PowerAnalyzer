// Sends a firmware file to the unit and follows the update to its end, over the restart (firmware net/FwUpdate). The unit's
// own page asks it directly; the desktop app through Rust (`fw_call`, `fw_put`), as with the card files.
import { signal } from '@preact/signals';
import { sha256 } from './sha256.ts';
import type { Pafw } from './pafw.ts';
import { partOf } from './pafw.ts';

export type Stage = 'idle' | 'check' | 'ready' | 'copy' | 'restart' | 'trial' | 'panel' | 'done' | 'failed';
export interface FwStatus {
  stage: Stage; what: 'main' | 'panel' | 'loader'; pct: number; err: string;
  fw: string; panel: string; loader: number; back: string; hold: string; flash: number;
}
export const MAIN = 1, PANEL = 2, LOADER = 4;

export interface Way {
  call(path: string, method: 'GET' | 'POST'): Promise<FwStatus>;
  put(bytes: ArrayBuffer, onPct: (pct: number) => void): Promise<{ size: number; sha256: string }>;
}

/** What the dialog shows. step: what runs now. pct null: no figure. */
export interface Run { busy: boolean; step: string; pct: number | null; done: string; err: string }
const IDLE: Run = { busy: false, step: '', pct: null, done: '', err: '' };
export const fwRun = signal<Run>(IDLE);
export const fwStatus = signal<FwStatus | null>(null);

const sleep = (ms: number) => new Promise(r => setTimeout(r, ms));
const set = (r: Partial<Run>): void => { fwRun.value = { ...fwRun.peek(), ...r }; };
const fail = (e: unknown) => set({ busy: false, step: '', pct: null, err: sentence(e) });
const sentence = (e: unknown) => { const s = String((e as Error)?.message ?? e).trim(); return /[.!?]$/.test(s) ? s : `${s}.`; };
/** The unit is away longer than a swap and two starts take. */
export const LOST_MS = 150_000;
const POLL_MS = 150;   // the unit copies for 2 s
const FULL_MS = 250;
const INSTALLING = 'Installing, see the unit';
const STEP: Record<Stage, string> = { idle: '', check: 'Checking', ready: 'Checking', copy: 'Copying', restart: 'Restarting', trial: 'Checking the new firmware', panel: 'Updating the front panel', done: '', failed: '' };

const PANEL_STEP: Partial<Record<Stage, string>> = { copy: 'Front panel: copying', panel: 'Front panel: copying', restart: 'Front panel: restarting', trial: 'Front panel: checking' };

/** The next step. The one before is through: its bar is seen full first. */
async function step(name: string, pct: number | null, wait: (ms: number) => Promise<unknown>): Promise<void> {
  const r = fwRun.peek();
  if (r.step && r.step !== name && r.pct !== null) { set({ pct: 100 }); await wait(FULL_MS); }
  set({ busy: true, step: name, pct });
}

/** Unit status, null when it does not answer. */
export async function readStatus(w: Way): Promise<FwStatus | null> {
  try { return (fwStatus.value = await w.call('', 'GET')); } catch { return null; }
}

/** Follow an update that runs until it ends. want: the main firmware's version afterwards, '' = not asked for. */
export async function follow(w: Way, want: string, wait: (ms: number) => Promise<unknown> = sleep, now: () => number = Date.now): Promise<void> {
  let seen = now(), away = false, was: FwStatus | null = null;
  for (;;) {
    const s = await readStatus(w);
    if (!s) {
      if (!away) {   // gone in the middle of a step: that one is not through
        away = true;
        const told = fwRun.peek().step === INSTALLING;
        set({ step: told ? INSTALLING : 'No answer', pct: null });
      }
      if (now() - seen > LOST_MS) return fail('The unit does not answer. See its display.');
    } else {
      seen = now(); away = false; was ??= s;
      if (s.stage === 'failed') return fail(s.what === 'panel' && s.err && !s.err.startsWith('Front panel') ? `Front panel: ${s.err}` : s.err || 'Update failed.');
      if (s.stage === 'done' || (s.stage === 'idle' && fwRun.peek().step !== '')) {
        if (want && s.fw !== want) return fail(s.stage === 'idle' ? `The unit restarted before the end. It runs ${s.fw}. Try again.` : `The unit runs ${s.fw}, not ${want}.`);
        // Idle with no "done" before it: the unit lost its power on the way, or another page has read the end. The versions tell.
        if (!want && s.stage === 'idle') {
          if (s.panel !== was.panel) return void set({ busy: false, step: '', pct: null, done: 'Front panel updated.' });
          if (s.fw === was.fw && s.loader === was.loader) return fail('The unit restarted before the end. Try again.');
        }
        return void set({ busy: false, step: '', pct: null, done: s.what === 'panel' && !want ? `Front panel updated.` : s.what === 'loader' ? `Loader ${s.loader} runs.` : `Firmware ${s.fw} runs.` });
      }
      await step(s.what === 'panel' ? PANEL_STEP[s.stage] ?? STEP[s.stage] : s.stage === 'restart' ? INSTALLING : STEP[s.stage], s.stage === 'restart' ? null : s.pct, wait);
    }
    await wait(POLL_MS);
  }
}

/** Send the file, have the unit check it, start, follow. */
export async function install(w: Way, bytes: ArrayBuffer, f: Pafw, what: number, wait: (ms: number) => Promise<unknown> = sleep, now: () => number = Date.now): Promise<void> {
  if (fwRun.peek().busy) return;
  fwRun.value = { busy: true, step: 'Sending', pct: 0, done: '', err: '' };
  try {
    const r = await w.put(bytes, pct => set({ pct }));
    if (r.size !== bytes.byteLength || r.sha256.toLowerCase() !== await sha256(bytes)) throw new Error('The unit wrote something else.');
    await step('Checking', 0, wait);
    await w.call('/check', 'POST');
    const from = now();
    for (;;) {
      const s = await readStatus(w);
      if (s?.stage === 'failed') throw new Error(s.err);
      if (s?.stage === 'ready') break;
      if (s) set({ pct: s.pct });
      if (now() - from > 60_000) throw new Error('The unit does not answer.');
      await wait(POLL_MS);
    }
    await w.call(`/start/${what}`, 'POST');
    await step('Copying', 0, wait);
  } catch (e) { return fail(e); }
  await follow(w, what & MAIN ? partOf(f, 'main')!.version : '', wait, now);
}

/** No answer came: the unit restarts before it is out. A refusal has the unit's words and is an Error of answer(). */
export const noAnswer = (e: unknown) => (e as Error)?.name === 'AbortError' || e instanceof TypeError;

export async function goBack(w: Way, to: string): Promise<void> {
  if (fwRun.peek().busy) return;
  fwRun.value = { busy: true, step: 'Restarting', pct: null, done: '', err: '' };
  try { await w.call('/back', 'POST'); } catch (e) { if (!noAnswer(e)) return fail(e); }
  await sleep(1500);
  await follow(w, to);
}

/** The same file into the unit's loader over USB (desktop app): main board only, or the loader. No card, no restart to wait for. */
export interface UsbLoader { version: string; loader: number }
export async function installUsb(desk: <T>(cmd: string, args?: Record<string, unknown>) => Promise<T>, on: (cb: (pct: number) => void) => Promise<() => void>, bytes: ArrayBuffer, loader: boolean): Promise<void> {
  if (fwRun.peek().busy) return;
  fwRun.value = { busy: true, step: 'Sending over USB', pct: loader ? null : 0, done: '', err: '' };
  const off = await on(pct => set({ pct }));
  try {
    const v = await desk<string>('fw_usb_update', { base64: base64(bytes), loader });
    set({ busy: false, step: '', pct: null, done: loader ? `Loader ${v} runs.` : `Firmware ${v} is in. The unit starts it.` });
  } catch (e) { fail(e); } finally { off(); }
}

/** The end was read. */
export async function closeRun(w: Way | null): Promise<void> {
  if (fwRun.peek().busy) return;
  const told = fwRun.peek().done || fwRun.peek().err;
  fwRun.value = IDLE;
  if (told && w) try { await w.call('/seen', 'POST'); } catch { /* it forgets it at the next start */ }
}

/* ---- the two ways to a unit ---- */
async function answer(r: Response): Promise<any> {
  let j: any = null;
  try { j = await r.json(); } catch { /* told below */ }
  if (!r.ok || j?.ok !== true) throw new Error(j?.error === 'another client drives the unit' ? 'Another page drives the unit. Close it.' : r.status === 404 ? 'This firmware takes no updates yet.' : j?.error ?? `HTTP ${r.status}`);
  return j;
}
export const pageWay: Way = {
  async call(path, method) {
    const c = new AbortController(), t = setTimeout(() => c.abort(), 4000);
    try { return await answer(await fetch(`/api/fw${path}`, { method, cache: 'no-store', signal: c.signal })); } finally { clearTimeout(t); }
  },
  put: (bytes, onPct) => new Promise((ok, no) => {   // fetch() tells no upload progress
    const x = new XMLHttpRequest();
    x.open('PUT', '/api/file/FW.PAF');
    x.upload.onprogress = e => { if (e.total) onPct(Math.round((e.loaded * 100) / e.total)); };
    x.onerror = () => no(new Error('Connection lost.'));
    x.onload = () => {
      let j: any = null;
      try { j = JSON.parse(x.responseText); } catch { /* told below */ }
      if (x.status === 200 && j?.ok) ok({ size: j.size, sha256: String(j.sha256) }); else no(new Error(j?.error ?? `HTTP ${x.status}`));
    };
    x.send(bytes);
  }),
};
const base64 = (bytes: ArrayBuffer) => {
  const u = new Uint8Array(bytes); let s = '';
  for (let i = 0; i < u.length; i += 0x8000) s += String.fromCharCode(...u.subarray(i, i + 0x8000));
  return btoa(s);
};
export const deskWay = (host: string, desk: <T>(cmd: string, args?: Record<string, unknown>) => Promise<T>): Way => ({
  call: (path, method) => desk<FwStatus>('fw_call', { host, path, post: method === 'POST' }),
  async put(bytes) {
    fwRun.value = { ...fwRun.peek(), pct: null };
    return desk('fw_put', { host, base64: base64(bytes) });
  },
});
