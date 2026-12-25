// Toasts (BetterSPICE): up to three, hover holds, click dismisses, an action button when given.
// They sit at the foot of the Instrument pane (or the Readings pane, or the plot when both are away), and that
// pane's body gives up the room they take, so a toast never covers a panel's content.
import { useLayoutEffect, useRef, useState } from 'preact/hooks';
import { toasts, dismissToast, holdToast } from '@/state/ui';
import { layout, paneSize } from './Dock';
import { activeDoc } from '@/state/popout';
import { InDoc } from './popout';

type Host = { el: HTMLElement; side: 'l' | 'r' };
function hostEl(): Host | null {
  const L = layout.value;
  const q = (s: string) => document.querySelector<HTMLElement>(s);
  if (L.lib.p === 'dock') { const el = q('.app > .lib'); if (el) return { el, side: 'l' }; }
  if (L.side.p === 'dock') { const el = q('.app > .side'); if (el) return { el, side: 'r' }; }
  const el = q('.app > .canvas');
  return el ? { el, side: 'l' } : null;
}

export function Toasts() {
  const list = toasts.value, doc = activeDoc.value, away = doc !== document;
  void layout.value; void paneSize.value;                     // place again when a pane moves or is resized
  const box = useRef<HTMLDivElement>(null);
  const [pos, setPos] = useState('');
  const [, bump] = useState(0);

  useLayoutEffect(() => {
    const onResize = () => bump(n => n + 1);
    addEventListener('resize', onResize);
    return () => removeEventListener('resize', onResize);
  }, []);

  useLayoutEffect(() => {
    const h = list.length && !away ? hostEl() : null;
    const clear = () => document.querySelectorAll<HTMLElement>('.has-toasts').forEach(e => { e.classList.remove('has-toasts'); e.style.removeProperty('--toast-h'); });
    if (!h) { clear(); return; }
    document.querySelectorAll<HTMLElement>('.has-toasts').forEach(e => { if (e !== h.el) { e.classList.remove('has-toasts'); e.style.removeProperty('--toast-h'); } });
    const place = () => {
      const r = h.el.getBoundingClientRect(), b = box.current;
      const th = b ? b.getBoundingClientRect().height : 0;
      h.el.classList.add('has-toasts');
      h.el.style.setProperty('--toast-h', `${Math.ceil(th)}px`);
      const x = h.side === 'l' ? `left:${Math.round(r.left + 12)}px;right:auto` : `left:auto;right:${Math.round(innerWidth - r.right + 12)}px;justify-items:end`;
      const next = `${x};bottom:${Math.round(innerHeight - r.bottom + 8)}px;max-width:${Math.max(160, Math.round(r.width - 24))}px`;
      setPos(p => (p === next ? p : next));
    };
    place();
    const ro = new ResizeObserver(place);
    if (box.current) ro.observe(box.current);
    ro.observe(h.el);
    return () => ro.disconnect();
  });

  useLayoutEffect(() => () => document.querySelectorAll<HTMLElement>('.has-toasts').forEach(e => e.classList.remove('has-toasts')), []);

  if (!list.length) return null;
  return (
    <InDoc doc={doc}><div class="toasts" ref={box} style={away ? 'left:12px;right:auto;bottom:12px;max-width:calc(100vw - 24px)' : pos} role="status" aria-live="polite">
      {list.map(t => (
        <div key={t.id} class={`toast ${t.kind}`} role={t.kind === 'error' ? 'alert' : undefined}
          onMouseEnter={() => holdToast(t.id, true)} onMouseLeave={() => holdToast(t.id, false)} onClick={() => dismissToast(t.id)}>
          <span>{t.text}</span>
          {t.action && <button class="mini-btn" onClick={e => { e.stopPropagation(); dismissToast(t.id); t.action!.run(); }}>{t.action.label}</button>}
        </div>
      ))}
    </div></InDoc>
  );
}
