// Toolbar folding (BetterSPICE Toolbar.tsx): when the window is too narrow, groups go into the More menu, least used
// first (highest data-prio). Every folded group's actions are there as menu rows from the command registry.
import { useLayoutEffect, useRef, useState } from 'preact/hooks';
import type { ComponentChildren } from 'preact';
import { openMenu } from '@/state/ui';
import { getCommand, type Command } from './commands';
import { MenuItems } from './MenuBar';
import { Ico } from './icons';

/** Commands that stand in for each toolbar group in the More menu. */
const FOLD: Record<number, string[]> = {
  1: ['settings'], 2: ['rec.toggle', 'cap.timed', 'cap.manual'], 3: ['range.auto', 'range.low', 'range.mid', 'range.high'],
  5: ['unit.zero'], 6: ['trig.settings', 'file.export', 'settings'],
};

export function ToolFold({ children }: { children: ComponentChildren }) {
  const row = useRef<HTMLDivElement>(null);
  const [hidden, setHidden] = useState<number[]>([]);
  useLayoutEffect(() => {
    const el = row.current!;
    const fit = () => {
      const items = [...el.querySelectorAll<HTMLElement>(':scope > [data-prio]')];
      items.forEach(i => (i.style.display = ''));
      const prios = [...new Set(items.map(i => +i.dataset.prio!))].filter(p => p > 0).sort((a, b) => b - a);
      const out: number[] = [];
      for (const p of prios) {
        if (el.scrollWidth <= el.clientWidth + 1) break;
        items.filter(i => +i.dataset.prio! === p).forEach(i => (i.style.display = 'none'));
        out.push(p);
      }
      setHidden(h => (h.join() === out.join() ? h : out));
    };
    const ro = new ResizeObserver(fit);
    ro.observe(el);
    fit();
    return () => ro.disconnect();
  }, []);
  const open = openMenu.value === '__toolmore';
  const seen = new Set<string>();
  const cmds: Command[] = [];
  hidden.slice().sort((a, b) => a - b).forEach((p, gi) => (FOLD[p] ?? []).forEach(id => {
    const c = getCommand(id); if (!c || seen.has(id)) return; seen.add(id);
    cmds.push({ ...c, group: gi, heading: undefined, menuPath: 'More/' + c.label });
  }));
  return (
    <div class="tool">
      <div class="tool-row" ref={row}>{children}</div>
      {hidden.length > 0 && (
        <div class="tool-more">
          <button class={`tbn ic ${open ? 'on' : ''}`} title="More" aria-haspopup="menu" aria-expanded={open}
            onMouseDown={e => { e.preventDefault(); openMenu.value = open ? null : '__toolmore'; }}><Ico n="more" /></button>
          {open && <div class="drop" role="menu" aria-label="More" style="right:0;left:auto;top:40px">
            <MenuItems cmds={cmds} onDone={() => { openMenu.value = null; }} /></div>}
        </div>
      )}
    </div>
  );
}
