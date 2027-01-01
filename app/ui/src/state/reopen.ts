// Reopen after a crash or a closed tab (screen 74): finds what the last run left, opens it, or deletes it after a yes.
import { signal } from '@preact/signals';
import { desk, isDesktop } from '@/link/desktop';
import { deskBlob, deskRead } from './recstore';
import { addTab, tabs, activeTab, filled, setView } from './capture';
import { captureFromBlob } from './recedit';
import { offerList, type Left, type Row } from './crashlist';
import { deleteLeft, leftFile, linkFile, listLeft, measure, readFlags, setFlag } from './recstore';
import { checks } from './analysis';
import { busyNote, openDialog, showToast } from './ui';

const automated = typeof location !== 'undefined' && /[?&]e2e\b/.test(location.search);
export const left = signal<Row[]>([]);
/** Desktop only: the run crashed with no recording to offer. */
export const crashLog = signal<string | null>(null);

async function deskLeft(): Promise<Left[] | null> {
  const s = await desk<{ unclean: boolean; recording: string | null; log: string }>('crash_state');
  const flags = readFlags();
  // Finished recordings are the user's own files in Documents: after a normal close there is nothing to ask.
  if (!s.unclean) { for (const f of Object.keys(flags)) setFlag(f, null); return null; }
  crashLog.value = s.log;
  const now = s.recording?.split(/[\\/]/).pop();
  if (now) setFlag(now, { saved: false, seen: false, closed: false });
  const names = Object.keys(readFlags()).filter(f => f === now || !flags[f]?.closed);
  const out: Left[] = [];
  for (const f of await desk<{ file: string; bytes: number; at: number }[]>('rec_left', { files: names })) out.push({ ...f, ...(await measure(f.bytes, deskRead(f.file))) });
  return out;
}

/** At start: ask when something was left. */
export async function checkLeft() {
  if (automated) return;
  try {
    const l = isDesktop() ? { files: await deskLeft(), inUse: new Set<string>() } : await listLeft();
    if (!l.files) return;
    left.value = offerList(l.files, readFlags(), l.inUse, Date.now());
    if (left.value.length || crashLog.value) openDialog(left.value.length ? 'reopen' : 'crash');
  } catch (e) { showToast(`Earlier recordings not read: ${(e as Error).message}`, 6000, { kind: 'error' }); }
}

async function blobOf(r: Row): Promise<Blob> {
  if (!isDesktop()) return (await leftFile(r.file)).slice(0, r.end);
  return deskBlob(r.file, r.end, s => { busyNote.value = `Opening ${r.name}, ${Math.round(s * 100)} %`; });
}

/** Open the ticked recordings. `rest`: with their selections, the checks and the layout. */
export async function reopen(rows: Row[], rest: boolean, resetLayout: () => void) {
  const flags = readFlags();
  let act = 0;
  if (!rest) { checks.value = []; resetLayout(); dropSels(rows, flags); }
  for (const r of rows) {
    busyNote.value = `Opening ${r.name}`;
    try {
      const cap = filled(await captureFromBlob(r.name, await blobOf(r)));
      const g = flags[r.file], id = addTab(cap);
      if (rest && g?.view && g.view[1] > g.view[0] && g.view[0] >= cap.t0 - 1e-9 && g.view[1] <= cap.t1 + 1e-9) setView(id, g.view);
      if (g?.active) act = id;
      setFlag(r.file, { seen: true, closed: false });
      linkFile(cap, r.file);
      if (r.unfinished || r.end < r.bytes) showToast(`${r.name}: opened to its last whole frame.`, 6000, { kind: 'warn' });
    } catch (e) { showToast(`${r.name} not opened: ${(e as Error).message}`, 6000, { kind: 'error' }); }
  }
  busyNote.value = null;
  if (act && tabs.value.some(t => t.id === act)) activeTab.value = act;
  left.value = left.value.filter(r => !rows.includes(r));
}
/** Selections kept for these recordings are forgotten. */
function dropSels(rows: Row[], flags: ReturnType<typeof readFlags>) {
  try {
    const m = JSON.parse(localStorage.getItem('pa.sels') || '{}');
    for (const r of rows) { const k = flags[r.file]?.key; if (k) delete m[k]; }
    localStorage.setItem('pa.sels', JSON.stringify(m));
  } catch { /* no selections kept */ }
}
/** What Discard deletes: every ticked recording in the browser's private folder. On the desktop only the unfinished one,
 *  the others are the user's files in Documents. */
export const deletes = (rows: Row[]) => (isDesktop() ? rows.filter(r => r.unfinished) : rows);
export async function discard(rows: Row[]) {
  const flags = readFlags();
  for (const r of rows) {
    try {
      if (deletes([r]).length) { if (isDesktop()) await desk('rec_delete', { file: r.file }); else await deleteLeft(r.file); }
      setFlag(r.file, null); dropSels([r], flags);
      left.value = left.value.filter(x => x !== r);
    } catch (e) { showToast(`${r.name} not deleted: ${(e as Error).message}`, 6000, { kind: 'error' }); }
  }
}
