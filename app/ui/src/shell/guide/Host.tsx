// The guide's panel over the window: on the right, as wide as it is dragged, over dialogs too.
import { createPortal } from 'preact/compat';
import { signal } from '@preact/signals';
import { outs } from '@/state/popout';
import { OutPart } from '../popout';
import { GuideView } from './Guide';
import { guideFloat, guideHost, guideShown } from './state';

const width = signal(560);
export function GuideHost() {
  const host = guideHost.value ? outs.value[guideHost.value]?.document.body ?? null : null;
  const drag = (e: PointerEvent) => {
    const el = e.currentTarget as HTMLElement, w = el.ownerDocument.defaultView!; el.setPointerCapture(e.pointerId);
    const move = (m: PointerEvent) => { width.value = Math.round(Math.min(w.innerWidth * 0.94, Math.max(340, w.innerWidth - m.clientX))); };
    const up = () => { el.removeEventListener('pointermove', move); el.removeEventListener('pointerup', up); };
    el.addEventListener('pointermove', move); el.addEventListener('pointerup', up); e.preventDefault();
  };
  const panel = guideFloat.value && !outs.value.guide ? (
    <aside class="guide-float" aria-label="Guide panel" style={`width:${width.value}px`}>
      <div class="rsz rsz-left" role="separator" aria-orientation="vertical" aria-label="Resize the guide" title="Resize the guide" onPointerDown={drag}></div>
      <GuideView place="float" />
    </aside>
  ) : null;
  return <>{panel && (host ? createPortal(panel, host) : panel)}{outs.value.guide && <OutPart part="guide" note={null}><GuideView place="popout" /></OutPart>}</>;
}
export { guideShown };
