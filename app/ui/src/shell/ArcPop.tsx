// Popover for the recording screens: fixed under an anchor, closes on Esc or a click outside (Pop), anchor of a tab.
import { useEffect, useRef } from 'preact/hooks';
import type { ComponentChildren } from 'preact';
import { tabs } from '@/state/capture';

export interface Anchor { x: number; y: number }

/** Left-bottom of a recording's tab in the tab row, else under the menu bar. */
export function anchorOf(id: number): Anchor {
  const t = tabs.value.find(x => x.id === id);
  const el = t ? [...document.querySelectorAll<HTMLElement>('.doctab')].find(e => e.title === t.cap.name) : null;
  const r = el?.getBoundingClientRect();
  return r ? { x: r.left, y: r.bottom + 2 } : { x: 320, y: 170 };
}

export function Pop({ anchor, w, onClose, children, label, cls = '' }: { anchor: Anchor; w: number; onClose: () => void; children: ComponentChildren; label: string; cls?: string }) {
  const ref = useRef<HTMLDivElement>(null);
  useEffect(() => {
    const down = (e: MouseEvent) => { if (ref.current && !ref.current.contains(e.target as Node) && !(e.target as HTMLElement).closest?.('.ctxmenu, .drop')) onClose(); };
    const key = (e: KeyboardEvent) => { if (e.key === 'Escape') { e.stopPropagation(); onClose(); } };
    const t = setTimeout(() => window.addEventListener('mousedown', down), 0);
    window.addEventListener('keydown', key, true);
    return () => { clearTimeout(t); window.removeEventListener('mousedown', down); window.removeEventListener('keydown', key, true); };
  }, []);
  const left = Math.max(8, Math.min(anchor.x, innerWidth - w - 8)), top = Math.max(8, Math.min(anchor.y, innerHeight - 120));
  return <div ref={ref} class={`arc-pop ${cls}`} role="dialog" aria-label={label} style={`left:${left}px;top:${top}px;width:${w}px`}>{children}</div>;
}
