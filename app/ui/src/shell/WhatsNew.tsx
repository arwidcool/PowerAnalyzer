// What's new (screen 79): once after an update, and from the Help menu.
import { signal, effect } from '@preact/signals';
import { Fragment } from 'preact';
import { closeDialog, dialog, openDialog, showToast } from '@/state/ui';
import { firstStart } from '@/state/firstStart';
import { isDesktop } from '@/link/desktop';
import { readMem, toShow, upTo, type Mem, type News } from '@/state/whatsnew';
import { Dialog } from './Modal';

const KEY = 'pa.news', APP = __PA_VERSION__, automated = /[?&]e2e\b/.test(location.search);
const mem = signal<Mem>(readMem(localStorage.getItem(KEY)));
const list = signal<News[]>(upTo(APP));
function keep(m: Partial<Mem>) {
  mem.value = { ...mem.peek(), ...m };
  if (automated) return;
  try { localStorage.setItem(KEY, JSON.stringify(mem.peek())); } catch (e) { showToast(`Choice not saved: ${(e as Error).message}`, 4000, { kind: 'error' }); }
}
export const hasNews = () => upTo(APP).length > 0;
export function openNews() { list.value = upTo(APP); openDialog('news'); }
/** At the start, after any dialog that asks something. */
export function newsAtStart() {
  if (automated) return;
  const n = toShow(APP, mem.peek().seen, firstStart);
  if (mem.peek().seen !== APP && !(n.length && mem.peek().show)) keep({ seen: APP });
  if (!n.length || !mem.peek().show) return;
  // noted as seen only when it is really on screen
  let done = false;
  const off = effect(() => { if (done || dialog.value) return; done = true; setTimeout(() => { off(); if (dialog.peek()) { newsAtStart(); return; } list.value = n; openDialog('news'); keep({ seen: APP }); }); });
}

export function WhatsNew() {
  const n = list.value, desk = isDesktop();
  return (
    <Dialog title={n.length ? `What's new in ${n[0].version}` : "What's new"} width={620} cls="files news" foot={<>
      <label class="fl"><input type="checkbox" checked={mem.value.show} onChange={e => keep({ show: (e.target as HTMLInputElement).checked })} />Show after updates</label>
      <button class="btn2 pri" data-primary onClick={closeDialog}>Close</button></>}>
      <div class="dlg-b">{n.map((v, i) => <Fragment key={v.version}>
        {i > 0 && <h4>{v.version}</h4>}
        {v.items.map(x => <div key={x.title} class="nitem"><b>{x.tag && <em class={`ntag ${x.tag === 'Moved' ? 'moved' : ''}`}>{x.tag}</em>}{x.title}</b><span>{desk && x.desktop || x.line}</span></div>)}</Fragment>)}</div>
    </Dialog>
  );
}
