// The switch "Load only": live, zoom, figures, recordings and CSV files show the current without the part of the capacitors on
// OUT+. The raw samples stay as measured, so it goes both ways at any time. Recordings of means keep what was measured.
import { effect, signal } from '@preact/signals';
import { setAloneHere } from '@/engine/alone';
import { send } from '@/engine/live/client';
import { captureFromBlob } from './recedit';
import { rawRev } from './rawzoom';
import { tabs, type Capture } from './capture';
import { Cancelled, startJob } from './job';
import { drawAgain } from './stream';
import { showToast } from './ui';

/** Most that can be set, µF. */
export const EXTRA_MAX = 100_000;
const get = (k: string) => { try { return localStorage.getItem(k); } catch { return null; } };
const put = (k: string, v: string) => { try { localStorage.setItem(k, v); } catch { /* this session only */ } };
const kept = Number(get('pa.loadCap') ?? 0);
export const loadOnly = signal(get('pa.loadOnly') === '1');
/** Connected on OUT+, µF. */
export const loadCap = signal(kept >= 0 && kept <= EXTRA_MAX ? kept : 0);

const farads = () => (loadOnly.peek() ? loadCap.peek() * 1e-6 : null);
const tell = () => { const f = farads(); setAloneHere(f); send({ k: 'alone', f }); };
if (loadOnly.peek()) tell();

export function setLoad(on: boolean, uF = loadCap.peek()) {
  if (on === loadOnly.peek() && uF === loadCap.peek()) return;
  const same = !on && !loadOnly.peek();
  loadOnly.value = on; loadCap.value = uF;
  put('pa.loadOnly', on ? '1' : '0'); put('pa.loadCap', String(uF));
  if (same) return;
  tell(); drawAgain();
  void again();
}

/** The open recordings from their raw samples again. A newer change stops it. */
let turn = 0;
async function again() {
  const mine = ++turn, todo = tabs.peek().filter(t => t.cap.source);
  if (!todo.length) return;
  const job = startJob('Reading recordings');
  try {
    for (let i = 0; i < todo.length; i++) {
      const was = todo[i].cap;
      const cap = await captureFromBlob(was.name, was.source!, s => { if (mine !== turn) throw new Cancelled(); job.at((i + s) / todo.length); }, was.shift);
      if (mine !== turn) return;
      cap.note = was.note; cap.header = was.header; cap.faults = was.faults;
      tabs.value = tabs.peek().map(t => (t.cap === was ? { ...t, cap } : t)); rawRev.value++;
    }
  } catch (e) {
    if (mine === turn) showToast(e instanceof Cancelled ? 'Stopped. Some recordings are unchanged.' : `Recording not read: ${(e as Error).message}`, 5000, { kind: 'error' });
  } finally { job.end(); }
}

/** The setting each recording was read with. One that Undo or Redo brings back may have an older one: it is read again. */
const readWith = new WeakMap<Capture, number | null>();
let open = new Set<number>();
effect(() => {
  const was = open, now = farads(); let old = false;
  open = new Set(tabs.value.map(t => t.id));
  for (const { id, cap } of tabs.value) if (!readWith.has(cap)) readWith.set(cap, now); else if (!was.has(id) && cap.source && readWith.get(cap) !== now) old = true;
  if (old) queueMicrotask(() => void again());
});
