// "Show me" in the guide: a frame round the real control for four seconds. A pane or tab it is in opens first.
import { outs } from '@/state/popout';
import { openMenu } from '@/state/ui';
import { layout, fly, place } from '../Dock';
import { pickSide } from '../SideTabs';
import { showDock, type DockTab } from '@/state/view';
import type { SideTab } from '@/state/sidetabs';
import type { Show } from './lib';

const seen = (e: Element | null): e is HTMLElement => { const r = e?.getBoundingClientRect(); return !!r && r.width > 4 && r.height > 4; };
function find(s: Show): HTMLElement | null {
  const docs = [...Object.values(outs.peek()).map(w => w?.document), document];
  for (const q of s.sel) for (const d of docs) { const e = [...(d?.querySelectorAll(q) ?? [])].find(x => seen(x) && !x.closest('.guide-root')); if (e) return e as HTMLElement; }
  return null;
}
let stop: (() => void) | null = null;
function frame(e: HTMLElement) {
  stop?.();
  const d = e.ownerDocument, w = d.defaultView!, box = d.createElement('div');
  if (w !== window) w.focus();
  e.scrollIntoView({ block: 'nearest', inline: 'nearest' });
  box.className = 'showme'; d.body.append(box);
  // the guide's panel steps aside when it covers the control
  const panel = d.querySelector<HTMLElement>('.guide-float'), r0 = e.getBoundingClientRect(), p = panel?.getBoundingClientRect();
  const over = !!p && r0.right > p.left && r0.bottom > p.top && r0.top < p.bottom;
  if (over) panel!.style.visibility = 'hidden';
  const put = () => { const r = e.getBoundingClientRect(); box.style.cssText = `left:${r.left - 4}px;top:${r.top - 4}px;width:${r.width + 8}px;height:${r.height + 8}px`; };
  put();
  const iv = w.setInterval(put, 100), to = w.setTimeout(() => stop?.(), 4000), end = () => stop?.();
  w.addEventListener('pointerdown', end, true); w.addEventListener('keydown', end, true);
  stop = () => { stop = null; if (over) panel!.style.visibility = ''; w.clearInterval(iv); w.clearTimeout(to); box.remove(); w.removeEventListener('pointerdown', end, true); w.removeEventListener('keydown', end, true); };
}
export function showMe(s: Show, fail: (t: string) => void) {
  const k = s.pane;
  if (k && !outs.peek()[k] && layout.peek()[k].p === 'rail') place(k, 'dock');
  if (k === 'dock' && s.tab) showDock(s.tab as DockTab); else if (k && s.tab) pickSide(s.tab as SideTab);
  if (fly.peek() && fly.peek()!.k !== k) fly.value = null;
  let n = 0;
  const go = () => {
    const e = find(s); if (e) { frame(e); return; }
    if (++n < 6) { setTimeout(go, 60); return; }
    if (s.menu) { openMenu.value = s.menu; fail(`It is in the ${s.menu} menu.`); } else fail('Not on screen now.');
  };
  go();
}
