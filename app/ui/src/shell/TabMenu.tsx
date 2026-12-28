// Right-click menu of a recording tab (BetterSPICE DocTabs): close it, the others or all. Rows are commands.
import { InDoc } from './popout';
import { useLayoutEffect, useRef } from 'preact/hooks';
import { signal } from '@preact/signals';
import { openMenu } from '@/state/ui';
import { tabs, closeTab, activeTab } from '@/state/capture';
import { selMode, ovPick } from '@/state/sel';
import { addRef, showRef } from '@/state/refs';
import { prevRec } from '@/state/recname';
import { MenuItems } from './MenuBar';
import { hotkeyOf, type Command } from './commands';
import { tabRows } from './arcCommands';

/** The tab whose menu is open and where. */
export const tabMenu = signal<{ id: number; x: number; y: number; doc?: Document } | null>(null);
export function openTabMenu(id: number, e: MouseEvent) {
  e.preventDefault();
  tabMenu.value = { id, x: e.clientX, y: e.clientY, doc: (e.target as Node).ownerDocument ?? undefined };
  openMenu.value = '__tab';
}

/** The recording before this one laid over it, and the two in the table. */
function compare(id: number) {
  const p = prevRec(tabs.value.map(t => t.id), id);
  if (p === null) return;
  activeTab.value = id; selMode.value = 'rec'; ovPick.value = p; addRef(p); showRef(p, true);
}

export function TabMenu() {
  const m = tabMenu.value;
  const ref = useRef<HTMLDivElement>(null);
  useLayoutEffect(() => { ref.current?.querySelector<HTMLButtonElement>('button:not(:disabled)')?.focus(); }, [m]);
  if (!m || openMenu.value !== '__tab') return null;
  const others = () => tabs.value.filter(t => t.id !== m.id);
  const c = (id: string, label: string, run: () => void, extra: Partial<Command> = {}): Command => ({ id: 'tab.' + id, label, group: 0, run, menuPath: 'Tab/' + label, ...extra });
  const cmds: Command[] = [
    ...tabRows(m.id, (id, label, run, extra = {}, group = 0) => c(id, label, run, { group, ...extra })),
    c('compare', 'Compare', () => compare(m.id), { group: 2, enabled: () => tabs.value.length > 1 }),
    c('close', 'Close', () => closeTab(m.id), { group: 3, hotkey: hotkeyOf('file.close') }),
    c('others', 'Close others', () => others().forEach(t => closeTab(t.id)), { group: 3, enabled: () => others().length > 0 }),
    c('all', 'Close all', () => tabs.value.forEach(t => closeTab(t.id)), { group: 3 }),
  ];
  const left = Math.min(m.x, (m.doc?.defaultView ?? window).innerWidth - 200), top = Math.min(m.y, (m.doc?.defaultView ?? window).innerHeight - 120);
  return (
    <InDoc doc={m.doc}><div ref={ref} class="drop ctxmenu" role="menu" aria-label="Tab" style={`position:fixed;left:${left}px;top:${top}px;z-index:60`}>
      <MenuItems cmds={cmds} onDone={() => { openMenu.value = null; tabMenu.value = null; }} />
    </div></InDoc>
  );
}
