// Drop to open (screen 75): recordings, projects and the CSV files the app reads, in any of its windows. The browser
// never leaves the page for a dropped file. While dragging, a browser tells how many files there are, not their names.
import { effect } from '@preact/signals';
import { outs } from '@/state/popout';
import { showToast } from '@/state/ui';
import { openProjectFile } from '@/state/project';
import { battCfg, myBatteries } from '@/state/volt';
import { parseCurveCsv } from '@/state/battmath';
import { countText, isSequenceCsv, isTimeCsv, refusal, sortFiles } from '@/state/dropkind';
import { openRecordings } from './coreCommands';
import { loadSequence } from './Sequence';

async function openCsv(f: File) {
  const text = await f.text();
  if (isSequenceCsv(text) || isTimeCsv(text)) { loadSequence(text, f.name); return; }
  const r = parseCurveCsv(text);
  if ('error' in r) throw new Error(r.error);
  const name = f.name.replace(/\.csv$/i, '').slice(0, 32);
  myBatteries.value = [...myBatteries.peek().filter(x => x.name !== name), { ...battCfg.peek(), name, type: 'custom', curve: r.curve, cells: 1, cut: r.curve[0] }];
  showToast(`Battery ${name} added.`, 2500, { kind: 'ok' });
}

export async function openDropped(files: File[]) {
  const s = sortFiles(files);
  if (s.other.length) showToast(refusal(s.other.map(f => f.name)), 5000, { kind: 'error' });
  if (s.projects.length > 1) showToast('One project at a time.', 5000, { kind: 'error' });
  else if (s.projects.length) await openProjectFile(s.projects[0]);
  if (s.recordings.length) await openRecordings(s.recordings);
  for (const f of s.csv) {
    try { await openCsv(f); } catch (e) { showToast(`${f.name} not opened: ${(e as Error).message}`, 6000, { kind: 'error' }); }
  }
}

function listen(w: Window) {
  const d = w.document, has = (e: DragEvent) => !!e.dataTransfer?.types.includes('Files');
  let box: HTMLElement | null = null, timer = 0;
  const hide = () => { w.clearTimeout(timer); box?.remove(); box = null; };
  const show = (n: number) => {
    // dragover comes all the time while files are over the window: when it stops, they are gone
    w.clearTimeout(timer); timer = w.setTimeout(hide, 400);
    if (box) return;
    box = d.createElement('div'); box.className = 'dropbox'; box.setAttribute('role', 'status');
    const b = d.createElement('b'), s = d.createElement('span'); b.textContent = 'Drop to open'; s.textContent = countText(n);
    box.append(b, s);
    const c = d.querySelector('.canvas'), r = c?.getBoundingClientRect();
    if (r && r.width > 200 && r.height > 100) box.style.cssText = `left:${r.left}px;top:${r.top}px;width:${r.width}px;height:${r.height}px`;
    d.body.append(box);
  };
  const over = (e: DragEvent) => { if (!has(e)) return; e.preventDefault(); e.dataTransfer!.dropEffect = 'copy'; show(e.dataTransfer!.items.length); };
  const drop = (e: DragEvent) => { if (!has(e)) return; e.preventDefault(); hide(); void openDropped([...e.dataTransfer!.files]); };
  w.addEventListener('dragenter', over, true); w.addEventListener('dragover', over, true); w.addEventListener('drop', drop, true);
}

const heard = new WeakSet<Window>();
export function installDrop() {
  effect(() => { for (const w of [window, outs.value.plot, outs.value.bar]) if (w && !heard.has(w)) { heard.add(w); listen(w); } });
}
