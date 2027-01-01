// Repeat start-up in the app: its settings, the run against the unit, the results, a run opened as a tab.
// It starts only from Start and its question. The voltage and the limit are never written.
import { signal } from '@preact/signals';
import { loadEngine } from '@/engine/wasm';
import { Avg } from '@/engine/types';
import { MAGIC, newCapture, addTab, tabs, activeTab, type CapHeader } from './capture';
import { liveHeader, rawTap } from './record';
import { csvSettings } from './csvhead';
import { runCommands } from './seqmath';
import { seqRun } from './seqrun';
import { link, linkLost, uncorrected } from './stream';
import { ask, faultList, faultWhy, has, locked, refresh, seqLive, why } from './unit';
import { refusalWords } from './faultwords';
import { showToast } from './ui';
import { bootBusy } from './bootflag';
import { BOOT_DEF, bootCsv, checkBoot, rawToDrop, ranks, SPS, type BootSet, type RunData } from './bootmath';
import { newFlow, runBoot, type Flow, type Io, type Raw } from './bootflow';

const KEY = 'pa.boot';
function load(): BootSet {
  try { const j = JSON.parse(localStorage.getItem(KEY) || '{}'), o: BootSet = { ...BOOT_DEF }; for (const k of ['runs', 'on', 'off'] as const) if (typeof j[k] === 'number' && isFinite(j[k])) o[k] = j[k]; o.discharge = j.discharge === true; return o; } catch { return { ...BOOT_DEF }; }
}
export const bootSet = signal<BootSet>(load());
export function setBoot(p: Partial<BootSet>) { bootSet.value = { ...bootSet.peek(), ...p }; try { localStorage.setItem(KEY, JSON.stringify(bootSet.peek())); } catch { /* this session only */ } }

export interface Run extends RunData { header: CapHeader; raw: Raw | null; tab: number }
export interface Boot { set: BootSet; setV: number; head: string; runs: Run[]; state: 'on' | 'done' | 'stopped'; note: string; at: number; part: 'on' | 'off' }
/** The test that runs, or the last one. */
export const boot = signal<Boot | null>(null);

/** Why it cannot start now, or null. */
export function bootWhy(): string | null {
  return why('SEQ') ?? locked.value ?? (faultList.value.length ? faultWhy() : seqLive.value?.on || seqRun.value ? 'A sequence is running.' : rawTap.value && !bootBusy.value ? 'A sweep is running.'
    : checkBoot(bootSet.value)[0] ?? null);
}

let flow: Flow | null = null;
const num = (a: string | null) => (a === null ? NaN : parseFloat(a));

/** The unit behind the run. */
function unitIo(): Io {
  const l = link.peek()!;
  let tap: ((b: Uint8Array) => void) | null = null, disWas = false;
  const send = async (cmd: string) => { try { await l.scpi(cmd); return true; } catch (e) { showToast(refusalWords((e as Error).message || `${cmd.split(' ')[0]} refused.`), 5000, { kind: 'error' }); return false; } };
  return {
    why: () => (link.peek() !== l || linkLost.peek() ? 'Connection lost.' : faultList.peek().length ? 'Stopped by a fault.' : seqRun.peek() || (tap && rawTap.peek() !== tap) ? 'Another run began.' : null),
    async read() {
      const v = num(await ask('VOLT?')), i = num(await ask('CURR:LIM?')), o = await ask('OUTP?'), d = has('RELAY') ? await ask('OUTP:DISC?') : null;
      disWas = d?.trim() === '1';
      return isFinite(v) && isFinite(i) && o !== null ? { setV: v, limit: i, output: o.trim() === '1', discharge: disWas } : null;
    },
    async arm(v, i, hold) {
      for (const c of runCommands([{ shape: 'Hold', v, i, ramp: 0, hold, rec: false, stopA: null }], 1).slice(0, -1)) if (!await send(c)) return false;
      return true;
    },
    async on() { const ok = await send('OUTP ON'); void refresh(); return ok; },
    async off() {
      // The output first: the sequence ended alone leaves it on.
      const first = send('OUTP OFF'), ok = await first;
      await send('SOUR:SEQ:STAT OFF'); void refresh();
      return ok;
    },
    isOff: async () => (await ask('OUTP?'))?.trim() === '0',
    discharge: on => send(`OUTP:DISC ${on ? 'ON' : 'OFF'}`),
    tap(f) { if (f) rawTap.value = tap = f; else { if (rawTap.peek() === tap) rawTap.value = null; tap = null; } },
    engine: async () => new (await loadEngine()).Processor(SPS, Avg.Mean, 10, Avg.Off),
    sleep: ms => new Promise(r => setTimeout(r, ms)),
    now: () => performance.now(),
  };
}

export async function startBoot(): Promise<void> {
  if (!link.peek() || bootBusy.peek() || bootWhy() || rawTap.peek()) return;
  const set = { ...bootSet.peek() }, io = unitIo(), f = newFlow(io), h = liveHeader(), setV = h.setV ?? 0;
  if (!(setV >= 0.1)) { showToast('Set a voltage first.', 4000, { kind: 'error' }); return; }
  set.discharge = set.discharge && has('RELAY');
  const head = csvSettings(h, SPS, 0, Infinity, false, null, uncorrected.peek()).replace(/^# (Output|Averaging):.*\n/gm, '') + `# On time: ${set.on} s\n# Off time: ${set.off} s\n# Discharge between runs: ${set.discharge ? 'on' : 'off'}\n`;
  flow = f; bootBusy.value = true;
  boot.value = { set, setV, head, runs: [], state: 'on', note: '', at: 0, part: 'on' };
  const gone = () => f.stop('The page was closed.');
  addEventListener('pagehide', gone);
  const note = await runBoot(io, f, set, {
    at(k, part) { boot.value = { ...boot.peek()!, at: k, part }; },
    run(r, raw) {
      const w = boot.peek()!, runs: Run[] = [...w.runs, { ...r, raw, header: liveHeader(), tab: 0 }], m = ranks(runs);
      for (const k of rawToDrop(runs.map(x => x.raw?.bytes ?? 0), m.median, m.odd)) runs[k] = { ...runs[k], raw: null };
      boot.value = { ...w, runs };
    },
  });
  removeEventListener('pagehide', gone);
  await refresh(); // the toolbar shows the output off before the runs read as done
  flow = null; bootBusy.value = false;
  const w = boot.peek()!;
  boot.value = { ...w, state: note ? 'stopped' : 'done', note: note === 'Connection lost.' ? 'Connection lost. The unit switches the output off itself.' : note };
}
/** Output first. */
export const stopBoot = () => flow?.stop('Stopped.');

/** Why a run cannot be opened, or null. */
export const noOpen = (r: Run) => (r.raw || tabs.value.some(t => t.id === r.tab) ? null : 'Raw samples not kept.');
/** A run as a recording tab, on its on time, with a mark at the start. */
export async function openRun(k: number): Promise<void> {
  const r = boot.peek()?.runs[k];
  if (!r) return;
  if (tabs.peek().some(t => t.id === r.tab)) { activeTab.value = r.tab; return; }
  if (!r.raw) return;
  const on = r.onset / SPS, h: CapHeader = { ...r.header, firstAt: undefined };
  const cap = await newCapture(`start-up run ${k + 1}`, r.raw.bytes);
  cap.start(h);
  for (const c of r.raw.chunks) cap.push(c);
  cap.end();
  h.marks = [{ t: on - cap.t0, text: 'Output on' }];
  cap.source = new Blob([MAGIC + JSON.stringify(h) + '\n', ...(r.raw.chunks as Uint8Array<ArrayBuffer>[])]);
  const tab = addTab(cap, [on, on + boot.peek()!.set.on]);
  const w = boot.peek()!;
  boot.value = { ...w, runs: w.runs.map((x, i) => (i === k ? { ...x, tab } : x)) };
}
export const csvText = () => { const w = boot.peek()!; return bootCsv(w.head, w.runs); };
