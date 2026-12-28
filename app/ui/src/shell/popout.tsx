// A part of the app that can sit in its own window (state/popout.ts).
import { createPortal } from 'preact/compat';
import { useEffect } from 'preact/hooks';
import type { ComponentChildren } from 'preact';
import { outs, activeDoc, closePart, togglePart, PART_NAME, type Part } from '@/state/popout';
import { dialog } from '@/state/ui';
import { settingsPage } from '@/state/view';
import { fontTick } from './plot';
import { Ico } from './icons';

/** `children` here, or in the part's window with `note` left in its place. */
export function OutPart({ part, note, children }: { part: Part; note: ComponentChildren; children: ComponentChildren }) {
  const w = outs.value[part];
  useEffect(() => { if (w) { const f = () => fontTick.value++; void w.document.fonts?.ready.then(f); w.document.fonts?.addEventListener?.('loadingdone', f); } }, [w]);
  return w ? <>{createPortal(<div class={`win popw pop-${part}`}>{children}</div>, w.document.body)}{note}</> : <>{children}</>;
}
/** Shown in the document given: a menu or card beside the thing it belongs to. */
export function InDoc({ doc, children }: { doc: Document | undefined; children: ComponentChildren }) {
  return doc && doc !== document && doc.body ? createPortal(<>{children}</>, doc.body) : <>{children}</>;
}
/** The one button for every part that can have its own window. */
export const PopBtn = ({ part, cls }: { part: Part; cls: string }) => {
  const out = !!outs.value[part], t = PART_NAME[part];
  return <button class={`${cls} ${out ? 'on' : ''}`} title={out ? 'Put back' : `${t} in own window`} aria-label={out ? 'Put back' : `${t} in own window`} onClick={() => togglePart(part)}><Ico n="popout" /></button>;
};
export const OutNote = ({ part }: { part: Part }) => (
  <div class={`outnote ${part}`}><span>{part === 'plot' ? 'Graph is' : 'Controls are'} in a separate window.</span><button class="btn2" onClick={() => closePart(part)}>Put back</button></div>
);
/** A dialog opens in the main window: bring that forward when it was asked for in another. */
export function useRaise() {
  useEffect(() => { if ((dialog.value || settingsPage.value) && activeDoc.peek() !== document) window.focus(); }, [dialog.value, settingsPage.value]);
}
