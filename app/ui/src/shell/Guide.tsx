// The guide (screen 78): eight short topics. "Show me" closes it and puts a frame round the real control.
import { signal } from '@preact/signals';
import { closeDialog, openMenu, showToast } from '@/state/ui';
import { showDock } from '@/state/view';
import { outs } from '@/state/popout';
import { TOPICS, type Topic } from '@/state/guide';
import { layout, fly, place } from './Dock';
import { Dialog } from './Modal';

const at = signal('connect');
const seen = (e: Element | null): e is HTMLElement => { const r = e?.getBoundingClientRect(); return !!r && r.width > 4 && r.height > 4; };
function find(t: Topic): HTMLElement | null {
  const docs = [outs.peek().bar?.document, outs.peek().plot?.document, document];
  for (const s of t.sel) for (const d of docs) { const e = [...(d?.querySelectorAll(s) ?? [])].find(seen); if (e) return e as HTMLElement; }
  return null;
}
let stop: (() => void) | null = null;
function frame(e: HTMLElement) {
  stop?.();
  const d = e.ownerDocument, w = d.defaultView!, box = d.createElement('div');
  if (w !== window) w.focus();
  e.scrollIntoView({ block: 'nearest', inline: 'nearest' });
  box.className = 'showme'; d.body.append(box);
  const put = () => { const r = e.getBoundingClientRect(); box.style.cssText = `left:${r.left - 4}px;top:${r.top - 4}px;width:${r.width + 8}px;height:${r.height + 8}px`; };
  put();
  // panes may still move: follow for the 4 s it is shown, or until a click or a key
  const iv = w.setInterval(put, 100), to = w.setTimeout(() => stop?.(), 4000), end = () => stop?.();
  w.addEventListener('pointerdown', end, true); w.addEventListener('keydown', end, true);
  stop = () => { stop = null; w.clearInterval(iv); w.clearTimeout(to); box.remove(); w.removeEventListener('pointerdown', end, true); w.removeEventListener('keydown', end, true); };
}
function showMe(t: Topic) {
  closeDialog();
  if (t.pane === 'side' && layout.peek().side.p === 'rail') place('side', 'dock');
  if (t.pane === 'Trigger') { if (layout.peek().dock.p === 'rail') place('dock', 'dock'); showDock('Trigger'); fly.value = null; }
  setTimeout(() => {
    const e = find(t);
    if (e) { frame(e); return; }
    if (!t.menu) { showToast('Not on screen now.', 3000); return; }
    openMenu.value = t.menu.name;
    const cmd = t.menu.cmd;
    setTimeout(() => { const r = document.querySelector(`.menu .drop [data-cmd="${cmd}"]`); if (seen(r)) frame(r); }, 60);
  }, 80);
}

export function Guide() {
  const t = TOPICS.find(x => x.id === at.value)!;
  const go = (e: KeyboardEvent) => {
    const d = e.key === 'ArrowDown' ? 1 : e.key === 'ArrowUp' ? -1 : 0; if (!d) return;
    e.preventDefault(); const i = (TOPICS.indexOf(t) + d + TOPICS.length) % TOPICS.length; at.value = TOPICS[i].id;
    ((e.currentTarget as HTMLElement).children[i] as HTMLElement).focus();
  };
  return (
    <Dialog title="Guide" width={1000} cls="files guide" foot={<button class="btn2 pri" onClick={closeDialog}>Close</button>}>
      <div class="dlg-b">
        <div class="topics" role="tablist" aria-label="Topics" aria-orientation="vertical" onKeyDown={go}>
          {TOPICS.map(x => <button key={x.id} role="tab" aria-selected={x === t} tabIndex={x === t ? 0 : -1} class={x === t ? 'on' : ''} onClick={() => (at.value = x.id)}>{x.title}</button>)}</div>
        <div class="topic" role="tabpanel" aria-label={t.title}>
          <h3>{t.title}</h3>
          <p>{t.text[0]}</p>
          {t.bars && <div class="gbars">{t.bars.map(([n, w, s]) => <div key={n}><b>{n}</b><span><i style={`width:${w}%`}></i></span><em>{s}</em></div>)}</div>}
          {t.text.slice(1).map(p => <p key={p}>{p}</p>)}
          <button class="btn2" onClick={() => showMe(t)}>Show me</button>
        </div>
      </div>
    </Dialog>
  );
}
