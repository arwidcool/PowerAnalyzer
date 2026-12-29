// A side pane as two sets of tabs, one above the other (state/sidetabs.ts). The bar between them drags, a double click puts
// it back. The buttons of the pane (edge, own window) stand at the end of the first row.
import type { ComponentChildren } from 'preact';
import { side } from '@/state/sideStore';
import { sideSets, shownIn, slotOf, isLow, secTabs, tabSec, SHARE, type SideTab } from '@/state/sidetabs';
import type { SecId } from '@/state/arrange';
import { readoutLayout } from '@/state/ui';
import { activeTab, tabs } from '@/state/capture';
import { arr } from '@/state/arrangeStore';
import * as A from '@/state/arrange';
import { selMode } from '@/state/sel';
import { PanelBoundary } from './ErrorBoundary';

const recOpen = () => tabs.value.some(t => t.id === activeTab.value);
const idsOf = (right: boolean) => arr.value[right ? 'right' : 'left'].filter(id => A.available(id, readoutLayout.value));
const setsOf = (right: boolean) => sideSets(idsOf(right), recOpen(), right);
/** Every tab of a pane, for its rail. */
export const sideNames = (right: boolean): string[] => setsOf(right).flat();

/** Tabs that are called something else than their kept name. */
export const SIDE_LABEL: Partial<Record<SideTab, string>> = { Port: 'In/Out' };
export function pickSide(t: SideTab, right?: boolean) {
  const sec = tabSec(t), r = right ?? (t === 'Record' || (!!sec && arr.peek().right.includes(sec)));
  const set = setsOf(r).find(s => s.includes(t)); if (!set) return;
  if (t === 'Selections' || t === 'Recordings') selMode.value = t === 'Recordings' ? 'rec' : 'sel';
  side.value = { ...side.peek(), act: { ...side.peek().act, [slotOf(r, isLow(set), recOpen())]: t } };
}
/** A command wants this section: its first tab, or the one in front when that is of it. */
export function pickSec(id: SecId) {
  if (id === 'selections') { pickSide(selMode.peek() === 'rec' ? 'Recordings' : 'Selections'); return; }
  const r = arr.peek().right.includes(id), set = setsOf(r).find(s => s.includes(secTabs(id)[0])); if (!set) return;
  if (!secTabs(id).includes(shownIn(set, side.peek().act[slotOf(r, isLow(set), recOpen())]))) pickSide(secTabs(id)[0], r);
}

export function SideTabs({ right, buttons, over, body }: { right: boolean; buttons: ComponentChildren; over?: ComponentChildren; body: (t: SideTab) => ComponentChildren }) {
  const sets = setsOf(right), rec = recOpen(), k = right ? 'r' : 'l', share = side.value.share[k];
  // Selections and Recordings is one panel with two views: what a command shows is what the tab says
  const act = (s: SideTab[]) => { const t = shownIn(s, side.value.act[slotOf(right, isLow(s), rec)]); return t === 'Selections' || t === 'Recordings' ? shownIn(s, selMode.value === 'rec' ? 'Recordings' : 'Selections') : t; };
  const drag = (e: PointerEvent) => {
    e.preventDefault();
    const box = (e.currentTarget as HTMLElement).parentElement!.getBoundingClientRect(), w = (e.currentTarget as HTMLElement).ownerDocument.defaultView!;
    const mv = (m: PointerEvent) => { side.value = { ...side.peek(), share: { ...side.peek().share, [k]: Math.min(0.85, Math.max(0.15, (m.clientY - box.top) / box.height)) } }; };
    const up = () => { w.removeEventListener('pointermove', mv); w.removeEventListener('pointerup', up); };
    w.addEventListener('pointermove', mv); w.addEventListener('pointerup', up);
  };
  const nudge = (d: number) => { side.value = { ...side.peek(), share: { ...side.peek().share, [k]: Math.min(0.85, Math.max(0.15, share + d)) } }; };
  const move = (s: SideTab[], t: SideTab, d: number) => { const n = s[(s.indexOf(t) + d + s.length) % s.length]; pickSide(n, right); setTimeout(() => document.querySelector<HTMLElement>(`.stabs [data-side="${n}"]`)?.focus(), 0); };
  return (
    <div class="stabs" data-zone={right ? 'right' : 'left'}>
      {over}
      <div class="ssets">
        {sets.map((s, i) => { const t = act(s); return (
          <>
            {i > 0 && <div class="sbar" role="separator" aria-orientation="horizontal" aria-label="Height" tabIndex={0} title="Drag. Double-click puts it back." onPointerDown={drag as never}
              onDblClick={() => { side.value = { ...side.peek(), share: { ...side.peek().share, [k]: SHARE[k] } }; }} onKeyDown={e => { if (e.key === 'ArrowUp') nudge(-0.03); else if (e.key === 'ArrowDown') nudge(0.03); else return; e.preventDefault(); }}></div>}
            <section key={i} class="sset" style={sets.length > 1 ? `flex:${i ? 1 - share : share} 1 0` : 'flex:1 1 0'}>
              <div class="stabrow" role="tablist">
                {s.map(n => <button key={n} role="tab" data-side={n} aria-selected={n === t} tabIndex={n === t ? 0 : -1} class={n === t ? 'on' : ''} onClick={() => pickSide(n, right)}
                  onKeyDown={e => { if (e.key === 'ArrowRight' || e.key === 'ArrowLeft') { e.preventDefault(); move(s, t, e.key === 'ArrowRight' ? 1 : -1); } }} title={n === 'Port' ? 'Trigger in and out' : n === 'Pins' ? 'Logic port D0 to D7' : undefined}>{SIDE_LABEL[n] ?? n}</button>)}
                {i === 0 && buttons}
              </div>
              <div class="sbox" role="tabpanel" aria-label={t}><PanelBoundary name={t} key={t}>{body(t)}</PanelBoundary></div>
            </section>
          </>); })}
        {!sets.length && <><div class="stabrow">{buttons}</div><div class="sbox mut">Every section is hidden.</div></>}
      </div>
    </div>
  );
}
