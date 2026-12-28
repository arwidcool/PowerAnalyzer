// "Previous view" (Backspace): every view of the live plot and of each recording, one step back at a time.
import { effect } from '@preact/signals';
import { activeTab, tabs, setView } from '@/state/capture';
import { link } from '@/state/stream';
import { hold, liveJump, win } from '@/state/view';
import { Views } from '@/state/viewhist';

const all = new Map<number, Views>();
const of = (tab: number) => { let v = all.get(tab); if (!v) all.set(tab, v = new Views()); return v; };

/** Called by the live plot after each draw, with the span it drew. */
export const noteLive = (t0: number, t1: number) => of(0).note(hold.peek() ? { follow: false, t0, t1 } : { follow: true, t0: 0, t1: t1 - t0 }, performance.now());

// recordings tell by themselves; a new link starts the live time again
effect(() => {
  const open = tabs.value;
  for (const t of open) of(t.id).note({ follow: false, t0: t.view[0], t1: t.view[1] }, performance.now());
  for (const id of [...all.keys()]) if (id && !open.some(t => t.id === id)) all.delete(id);
});
effect(() => { void link.value?.id; all.delete(0); });

export const canBack = () => !!all.get(activeTab.value)?.can;
export function viewBack() {
  const tab = activeTab.value, v = all.get(tab)?.back(performance.now());
  if (!v) return;
  if (tab) { setView(tab, [v.t0, v.t1]); return; }
  if (v.follow) { win.value = v.t1 - v.t0; hold.value = false; } else liveJump.value = { t1: v.t1, w: v.t1 - v.t0, pan: true };
}
