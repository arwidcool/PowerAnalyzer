// Modal behaviour for every dialog (BetterSPICE shell/Modal.tsx): focus moves in (first field, else the primary
// button), Tab stays inside, Enter runs the primary button, focus goes back on close, aria-modal is set.
// Also the dialog frame: backdrop, header with "Esc to close", body and footer.
import type { ComponentChildren } from 'preact';
import { useEffect, useRef } from 'preact/hooks';
import { closeDialog } from '@/state/ui';

const FOCUSABLE = 'input:not([type=hidden]):not([disabled]), select:not([disabled]), textarea:not([disabled]), button:not([disabled]), [href], [tabindex]:not([tabindex="-1"])';
const FIELD = 'input:not([type=hidden]):not([type=file]):not([type=checkbox]):not([type=radio]):not([disabled]), select:not([disabled]), textarea:not([disabled])';
const visible = (el: HTMLElement) => el.offsetParent !== null || el.getClientRects().length > 0;

export function Modal({ children }: { children: ComponentChildren }) {
  const ref = useRef<HTMLDivElement>(null);
  const opener = useRef(typeof document !== 'undefined' ? document.activeElement as HTMLElement | null : null);
  useEffect(() => {
    const host = ref.current!;
    const before = opener.current;
    let dlg: HTMLElement | null = null;
    const find = () => host.querySelector<HTMLElement>('[role="dialog"]');
    const init = () => {
      const d = find();
      if (!d || d === dlg) return;
      dlg = d;
      d.setAttribute('aria-modal', 'true');
      if (d.contains(document.activeElement)) return;
      const f = [...d.querySelectorAll<HTMLElement>(FIELD)].find(visible) ?? d.querySelector<HTMLElement>('.btn2.pri:not(:disabled), [data-primary]:not(:disabled)');
      if (f) f.focus(); else { d.tabIndex = -1; d.focus(); }
    };
    init();
    const mo = new MutationObserver(init);
    mo.observe(host, { childList: true, subtree: true });
    const onKey = (e: KeyboardEvent) => {
      const d = find(); if (!d) return;
      if (e.key === 'Tab') {
        const list = [...d.querySelectorAll<HTMLElement>(FOCUSABLE)].filter(visible);
        if (!list.length) { e.preventDefault(); return; }
        const i = list.indexOf(document.activeElement as HTMLElement);
        if (e.shiftKey && i <= 0) { e.preventDefault(); list[list.length - 1].focus(); }
        else if (!e.shiftKey && (i === -1 || i === list.length - 1)) { e.preventDefault(); list[0].focus(); }
        return;
      }
      if (e.key !== 'Enter' || e.ctrlKey || e.altKey || e.metaKey || e.isComposing) return;
      const t = e.target as HTMLElement;
      if (/^(TEXTAREA|BUTTON|SELECT|A)$/.test(t.tagName) || (t as HTMLInputElement).type === 'checkbox') return;
      setTimeout(() => {
        if (e.defaultPrevented || !d.isConnected) return;
        const p = d.querySelector<HTMLButtonElement>('[data-primary]:not(:disabled)') ?? [...d.querySelectorAll<HTMLButtonElement>('.btn2.pri:not(:disabled)')].find(visible);
        p?.click();
      });
    };
    host.addEventListener('keydown', onKey, true);
    return () => {
      mo.disconnect();
      host.removeEventListener('keydown', onKey, true);
      const a = document.activeElement;
      if (a && a !== document.body && !host.contains(a)) return;
      if (before && before.isConnected && before !== document.body) before.focus({ preventScroll: true });
    };
  }, []);
  return <div ref={ref} style={{ display: 'contents' }}>{children}</div>;
}

/** The frame every dialog uses: backdrop (click closes unless busy), box with role dialog, header with Esc hint. */
export function Dialog({ title, sub, width, height, busy, onClose = closeDialog, foot, children, cls = '' }: {
  title: string; sub?: ComponentChildren; width?: number; height?: number; busy?: boolean; onClose?: () => void;
  foot?: ComponentChildren; children: ComponentChildren; cls?: string;
}) {
  return (
    <Modal>
      <div class="backdrop back" onMouseDown={e => { if (e.target === e.currentTarget && !busy) onClose(); }}>
        <div class={`dlg ${cls}`} role="dialog" aria-label={title} style={`${width ? `width:${width}px;` : ''}${height ? `height:${height}px;` : ''}`}>
          <div class="dlg-h"><h2>{title}</h2>{sub}{!busy && <span class="esc">Esc to close</span>}</div>
          {children}
          {foot && <div class="dlg-f">{foot}</div>}
        </div>
      </div>
    </Modal>
  );
}
