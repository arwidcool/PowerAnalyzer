// Notices (mockup screen 54): the count button at the right of the menu bar and the panel it opens (Ctrl+I). Every toast
// and fault is in the list with its time, newest first, a dot coloured by kind, and Clear all.
import { hotkeyOf, hotkeyParen } from './commands';
import { useEffect, useRef, useState } from 'preact/hooks';
import { notices, noticesOpen, unreadCount, readBefore, clearNotices, toggleNotices } from '@/state/notices';

const hhmm = (t: number) => new Date(t).toTimeString().slice(0, 5);

/** The button on the menu bar: "Notices" and the number not yet read. */
export function NoticeBtn() {
  const n = unreadCount.value, open = noticesOpen.value;
  return (
    <button class={`nbtn ${open ? 'open' : ''}`} data-notices="btn" aria-haspopup="dialog" aria-expanded={open} title={`Notices${n ? `, ${n} new` : ''}${hotkeyParen('view.notices')}`}
      onMouseDown={e => e.preventDefault()} onClick={toggleNotices}>
      Notices{n > 0 && <b>{n > 99 ? '99+' : n}</b>}
    </button>
  );
}

export function NoticePanel() {
  const open = noticesOpen.value;
  const box = useRef<HTMLDivElement>(null);
  const [top, setTop] = useState(36);
  useEffect(() => {
    if (!open) return;
    const nav = document.querySelector('nav.menu');
    if (nav) setTop(Math.round(nav.getBoundingClientRect().bottom) + 2);
    const key = (e: KeyboardEvent) => { if (e.key === 'Escape') { noticesOpen.value = false; e.stopPropagation(); } };
    const down = (e: MouseEvent) => {
      const t = e.target as HTMLElement;
      if (!box.current?.contains(t) && !t.closest('[data-notices="btn"]')) noticesOpen.value = false;
    };
    addEventListener('keydown', key, true); addEventListener('mousedown', down);
    return () => { removeEventListener('keydown', key, true); removeEventListener('mousedown', down); };
  }, [open]);
  if (!open) return null;
  const list = [...notices.value].reverse(), seen = readBefore.value;
  return (
    <div class="apop" ref={box} role="dialog" aria-label="Notices" style={`top:${top}px;right:12px;width:420px`}>
      <div class="hd">Notices{hotkeyOf('view.notices') && <kbd>{hotkeyOf('view.notices')}</kbd>}<span class="r"><button class="btn2 sm" disabled={!list.length} title={list.length ? undefined : 'No notices.'} onClick={clearNotices}>Clear all</button></span></div>
      <div class="body">
        {list.length === 0 && <div class="nempty">None.</div>}
        {list.map(n => (
          <div key={n.id} class={`nrow ${n.kind} ${n.id <= seen ? 'seen' : ''}`}>
            <span class="c"></span><span class="nt">{n.text}{n.detail && <small>{n.detail}</small>}</span><em>{hhmm(n.at)}</em>
          </div>
        ))}
      </div>
    </div>
  );
}
