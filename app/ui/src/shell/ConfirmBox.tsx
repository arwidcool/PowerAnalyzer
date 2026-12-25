// "Restart the unit?": asked before what cannot be taken back. Enter and Esc leave things as they are.
import { signal } from '@preact/signals';
import { useLayoutEffect, useState } from 'preact/hooks';
import { Dialog } from './Modal';

export const confirmBox = signal<{ title: string; text: string; act: string; run: () => Promise<unknown> } | null>(null);

export function ConfirmBox() {
  const c = confirmBox.value;
  const [busy, setBusy] = useState(false);
  // Esc closes the question only, not what is under it.
  useLayoutEffect(() => {
    if (!c) return;
    const key = (e: KeyboardEvent) => { if (e.key !== 'Escape') return; e.preventDefault(); e.stopPropagation(); if (!busy) confirmBox.value = null; };
    addEventListener('keydown', key, true); return () => removeEventListener('keydown', key, true);
  }, [c, busy]);
  if (!c) return null;
  const close = () => { confirmBox.value = null; };
  const go = async () => { setBusy(true); try { await c.run(); } finally { setBusy(false); close(); } };
  return (
    <Dialog title={c.title} width={460} cls="files" busy={busy} onClose={close} foot={<>
      <span class="fl"></span><button class="btn2" data-primary disabled={busy} onClick={close}>Cancel</button>
      <button class="btn2 danger" disabled={busy} onClick={() => void go()}>{c.act}</button></>}>
      <div class="dlg-b"><p class="say">{c.text}</p></div>
    </Dialog>
  );
}
