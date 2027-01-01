// The bottom dock as one or two panels, each with one row of tabs. Tabs drag to reorder; what does not fit, and what
// is hidden, is under More.
import { useLayoutEffect, useRef, useState } from 'preact/hooks';
import type { ComponentChildren } from 'preact';
import { openMenu } from '@/state/ui';
import { faultList } from '@/state/unit';
import * as A from '@/state/arrange';
import { arr, arranging, shown, pickTab } from '@/state/arrangeStore';
import { startDrag, openItems, moveItem, hideItem, change, sectionItems, dnd, type Item } from './Arrange';
import { PanelBoundary } from './ErrorBoundary';
import { lowWindow } from './Dock';
import { GuideView } from './guide/Guide';
import { guideTab, guideFront, closeGuide } from './guide/state';

/** Below this width two panels are shown as one. */
const TWO_MIN = 640;

function tabItems(g: number, t: string): Item[] {
  const a = arr.peek(), sec = A.secOf(t), two = a.groups.length > 1;
  return [
    { label: 'Move left', off: A.step(a, t, -1) === a, run: () => change(A.step(arr.peek(), t, -1)) },
    { label: 'Move right', off: A.step(a, t, 1) === a, run: () => change(A.step(arr.peek(), t, 1)) },
    two ? { label: 'To other panel', run: () => moveItem(t, g === 0 ? 'g1' : 'g0', null) }
      : { label: 'Split right', off: A.move(a, t, 'split', null) === a, run: () => moveItem(t, 'split', null) },
    ...(sec && arranging.peek() ? sectionItems(sec).filter(i => i.label === 'To left' || i.label === 'To right') : []),
    { label: 'Hide', run: () => hideItem(t) },
  ];
}

const GAP = 16, MORE = 66;
/** The tabs that fit the row, in their order. The shown one is always among them. */
function inRow(list: string[], act: string, w: number[], room: number, more: boolean): string[] {
  if (w.length !== list.length || !room) return list;
  if (!more && w.reduce((n, x) => n + x + GAP, -GAP) <= room) return list;
  const at = list.indexOf(act);
  let left = room - MORE - (at < 0 ? 0 : w[at] + GAP), n = 0;
  for (; n < list.length; n++) { if (n === at) continue; left -= w[n] + GAP; if (left < -GAP) break; }
  return list.filter((_, i) => i < n || i === at);
}

/** The bottom tabs by what they are for (mockup 10). A section in the bottom is of the last group. */
const KIND: [string, string[]][] = [['Analyze', ['Pulses', 'Histogram', 'Spectrum', 'Measure', 'Math', 'Marks']], ['Capture', ['Trigger', 'Captures', 'Checks']], ['Logic', ['Logic']], ['Log', ['Log', 'Faults', 'Activity', 'Hardware', 'Console']], ['Sections', []]];
/** Where the name on screen is not the name the guide looks up. */
const KIND_LABEL: Record<string, string> = { Analyze: 'Analyse' };
const kindOf = (t: string) => KIND.find(k => k[1].includes(t))?.[0] ?? 'Sections';
/** The tab last in front, by panel and group. */
const last = new Map<string, string>();

interface View { g: number; list: string[]; act: string; render: (t: string) => ComponentChildren; right: (t: string) => ComponentChildren; extra: ComponentChildren; guide: boolean }
function Group({ g, list: full, act, render, right, extra, guide }: View) {
  const on = arranging.value, book = guide && guideFront.value;
  // While arranging every tab is in the row. A group of one tab is that tab.
  const kinds = [...new Set(full.map(kindOf))].sort((a, b) => KIND.findIndex(k => k[0] === a) - KIND.findIndex(k => k[0] === b)), kind = kindOf(act), grouped = !on && kinds.length > 1;
  last.set(`${g}|${kind}`, act);
  const of = (k: string) => full.filter(t => kindOf(t) === k), list = grouped ? of(kind) : full;
  const toKind = (k: string) => { const w = last.get(`${g}|${k}`), l = of(k); pickTab(g, w && l.includes(w) ? w : KIND.find(x => x[0] === k)![1].find(t => l.includes(t)) ?? l[0]); };
  const strip = useRef<HTMLDivElement>(null), ruler = useRef<HTMLDivElement>(null);
  const [size, setSize] = useState<{ w: number[]; room: number }>({ w: [], room: 0 });
  const faults = faultList.value.length;
  const key = list.join('|') + on + faults;
  useLayoutEffect(() => {
    const s = strip.current, r = ruler.current; if (!s || !r) return;
    const count = () => {
      // The line before Console takes its width and a gap too: without them the last tab was cut.
      const sep = s.querySelector<HTMLElement>('.dsep'), more = sep ? sep.offsetWidth + GAP : 0;
      const w = [...r.children].map((c, i) => (c as HTMLElement).offsetWidth + (list[i] === 'Console' && list[i - 1] === 'Log' ? more : 0));
      // The row asks for all its tabs: the panel's controls go under it before a tab goes under More. Not in a low window: one row.
      s.style.flexBasis = lowWindow() && s.ownerDocument === document ? '0px' : `${w.reduce((n, x) => n + x + GAP, -GAP)}px`;
      setSize(o => (o.room === s.clientWidth && o.w.join() === w.join() ? o : { w, room: s.clientWidth }));
    };
    count();
    const ro = new (s.ownerDocument.defaultView!.ResizeObserver)(count); ro.observe(s); ro.observe(r); addEventListener('resize', count);
    return () => { ro.disconnect(); removeEventListener('resize', count); };
  }, [key, arr.value.hidden.length]);
  const here = inRow(list, act, size.w, size.room, g === 0 && arr.value.hidden.length > 0);
  const over = list.filter(t => !here.includes(t)), hidden = g === 0 ? arr.value.hidden : [];
  const label = (t: string) => <>{A.tabName(t)}{t === 'Faults' && faults ? <span class="pillc">{faults}</span> : null}</>;
  const from = (t: string) => `.dgroup .dtab[data-item="${t}"]`;
  const more = (el: HTMLElement) => openItems(el, [
    ...over.map(t => ({ label: A.tabName(t), run: () => pickTab(g, t) })),
    ...hidden.map(t => ({ label: `Show ${t}`, run: () => moveItem(t, g === 0 ? 'g0' : 'g1', null) })),
  ], `.dgroup[data-zone="g${g}"] .dmore`);
  return (
    <div class="dgroup" data-zone={`g${g}`}>
      <div class={`dockhead ${grouped ? 'grouped' : ''}`} role="tablist" onPointerUpCapture={e => { if (guide && (e.target as HTMLElement).closest('.dtab, .dkinds button') && !(e.target as HTMLElement).closest('.gtab')) guideFront.value = false; }}>
        {grouped && <div class="dkinds">{kinds.map(k => <button key={k} data-kind={k} aria-pressed={k === kind} class={k === kind ? 'on' : ''} onClick={() => k !== kind && toKind(k)}>{of(k).length === 1 && A.tabName(of(k)[0]) !== k ? A.tabName(of(k)[0]) : KIND_LABEL[k] ?? k}{k === 'Log' && faults ? <span class="pillc">{faults}</span> : null}</button>)}</div>}
        <div class={`dstrip ${grouped && list.length === 1 ? 'one' : ''}`} ref={strip}>
          {here.map((t, i) => (
            <span key={t} class="tabwrap">
              {t === 'Console' && here[i - 1] === 'Log' && <span class="dsep"></span>}
              <span data-item={t} role="tab" tabIndex={act === t ? 0 : -1} aria-selected={act === t} class={`dtab ${act === t ? 'on' : ''} ${dnd.value?.id === t ? 'moving' : ''}`}
                onPointerDown={e => startDrag(e as unknown as PointerEvent, t, () => pickTab(g, t))}
                onContextMenu={e => { e.preventDefault(); openItems(e.currentTarget as HTMLElement, tabItems(g, t), from(t), { x: e.clientX, y: e.clientY }); }}
                onKeyDown={e => {
                  const el = e.currentTarget as HTMLElement;
                  if (e.key === 'Enter' || e.key === ' ') pickTab(g, t);
                  else if (e.key === 'ContextMenu' || (e.key === 'F10' && e.shiftKey)) openItems(el, tabItems(g, t), from(t));
                  else if (e.key === 'ArrowLeft' || e.key === 'ArrowRight') {
                    const to = here[(i + (e.key === 'ArrowRight' ? 1 : here.length - 1)) % here.length];
                    pickTab(g, to); (el.closest('.dstrip')!.querySelector(`[data-item="${to}"]`) as HTMLElement | null)?.focus();
                  } else return;
                  e.preventDefault(); e.stopPropagation();
                }}>
                {on && <i class="grip"></i>}{label(t)}{on && <button class="xb" title="Hide" aria-label={`Hide ${A.tabName(t)}`} onClick={() => hideItem(t)}>×</button>}
              </span>
            </span>))}
          {over.length + hidden.length > 0 && <button class="dmore" title="More tabs" aria-haspopup="menu"
            onMouseDown={e => e.stopPropagation()} onClick={e => more(e.currentTarget as HTMLElement)}>More<i class="dn">▾</i></button>}
          <div class="druler" ref={ruler} aria-hidden="true">{list.map(t => <span key={t} class="rtab">{on && <i class="grip"></i>}{label(t)}{on && <span class="xb">×</span>}</span>)}</div>
        </div>
        {guide && <span class={`dtab gtab ${book ? 'on' : ''}`} role="tab" tabIndex={0} aria-selected={book} onClick={() => (guideFront.value = true)} onKeyDown={e => { if (e.key === 'Enter') guideFront.value = true; }}>Guide<button class="xb" title="Close the guide" aria-label="Close the guide" onClick={e => { e.stopPropagation(); closeGuide(); }}>×</button></span>}
        <span class="dright">{!book && right(act)}{extra}</span>
      </div>
      <div class="dockbody"><PanelBoundary name={book ? 'Guide' : A.tabName(act) || 'Panel'}>{book ? <GuideView place="dock" /> : act ? render(act) : <div class="dempty">Drop a tab here</div>}</PanelBoundary></div>
    </div>
  );
}

export function DockGroups({ render, right, buttons }: { render: (t: string) => ComponentChildren; right: (t: string) => ComponentChildren; buttons: ComponentChildren }) {
  const box = useRef<HTMLDivElement>(null);
  const [wide, setWide] = useState(true);
  useLayoutEffect(() => {
    const el = box.current; if (!el) return;
    const ro = new (el.ownerDocument.defaultView!.ResizeObserver)(() => { if (el.clientWidth) setWide(el.clientWidth >= TWO_MIN); });
    ro.observe(el); return () => ro.disconnect();
  }, []);
  const a = arr.value, act = shown.value, two = a.groups.length > 1 && wide;
  // A narrow dock: both panels' tabs in one row; the layout itself is kept.
  const views = two ? a.groups.map((list, g) => ({ g, list, act: act[g] }))
    : [{ g: 0, list: a.groups.flat(), act: act[0] }];
  const splitBtn = (
    <button class={`dtool ${a.groups.length > 1 ? 'on' : ''}`} title={a.groups.length > 1 ? 'One panel' : 'Two panels'} aria-label="Two panels" aria-pressed={a.groups.length > 1}
      onClick={() => change(A.split(arr.peek(), shown.peek()[0]))}>
      <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><rect x="3" y="5" width="18" height="14" /><path d="M12 5v14" /></svg></button>
  );
  return (
    <div class={`dgroups ${two ? 'two' : ''}`} ref={box}>
      {views.map((v, i) => <Group key={v.g} {...v} render={render} right={right} guide={i === views.length - 1 && guideTab.value} extra={i === views.length - 1 ? <>
        <span class="dsep2"></span>{wide && splitBtn}{buttons}</> : null} />)}
    </div>
  );
}
