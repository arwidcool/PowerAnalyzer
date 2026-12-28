// Right-click menu of the big figures: their unit and how long they average. The same choices as in Settings.
import { signal } from '@preact/signals';
import { useLayoutEffect, useRef } from 'preact/hooks';
import { openMenu } from '@/state/ui';
import { readAvg, setReadAvg } from '@/state/stream';
import { READ_STEPS, stepOf, readTime } from '@/state/readavg';
import { settingsPage } from '@/state/view';
import { UNITS, fixedUnit, setFixedUnit, type Quantity } from '@/state/units';
import { InDoc } from './popout';
import { MenuItems } from './MenuBar';
import type { Command } from './commands';

const readMenu = signal<{ x: number; y: number; q: Quantity; doc?: Document } | null>(null);
/** On the bar, strip or pane that holds the figures: opens over a figure only, never over a field or a button. */
export function openReadMenu(e: MouseEvent) {
  const t = e.target as HTMLElement;
  if (!t.closest?.('.vblk,.rd-v,.rd-i,.rd-p') || t.closest('button,input,.dfld,.vscale,.pbar')) return;
  e.preventDefault(); e.stopPropagation();
  const q = t.closest('.rd-v') ? 'V' : t.closest('.rd-p') ? 'W' : 'A';
  readMenu.value = { x: e.clientX, y: e.clientY, q, doc: t.ownerDocument ?? undefined };
  openMenu.value = '__read';
}

/** Readings a second of voltage, current and power, on the bar. */
export function ReadRate() {
  const s = readAvg.value;
  return (
    <span class="dd sel rrate" title="Readings a second, each the mean of its time. At most 10 a second are shown."><select aria-label="Readings a second" value={String(s)} onChange={e => setReadAvg(Number((e.target as HTMLSelectElement).value))}>
      {!stepOf(s) && <option value={String(s)}>Mean {readTime(s)}</option>}
      {[...READ_STEPS].reverse().map(x => <option key={x.name} value={String(x.s)}>Avg {x.name}</option>)}</select></span>
  );
}

export function ReadMenu() {
  const m = readMenu.value, ref = useRef<HTMLDivElement>(null);
  useLayoutEffect(() => { ref.current?.querySelector<HTMLButtonElement>('button:not(:disabled)')?.focus(); }, [m]);
  if (!m || openMenu.value !== '__read') return null;
  const c = (id: string, label: string, group: number, run: () => void, extra: Partial<Command> = {}): Command => ({ id: 'read.' + id, label, group, run, menuPath: 'Readout/' + label, ...extra });
  const now = readAvg.value, w = m.doc?.defaultView ?? window;
  const cmds: Command[] = [
    c('unit.auto', 'Auto', -1, () => setFixedUnit(m.q, ''), { heading: 'Unit', checked: () => !fixedUnit.value[m.q] }),
    ...UNITS[m.q].map(u => c(`unit.${u}`, u, -1, () => setFixedUnit(m.q, u), { checked: () => fixedUnit.value[m.q] === u })),
    ...READ_STEPS.map(s => c(s.name, `${s.name}, mean of ${s.time}`, 0, () => setReadAvg(s.s), { heading: 'Readings', checked: () => stepOf(readAvg.value) === s })),
    ...(stepOf(now) ? [] : [c('own', `Now ${readTime(now)}`, 0, () => { /* the time in use */ }, { checked: () => true })]),
    c('settings', 'Measurement settings', 1, () => { settingsPage.value = 'Measurement'; }),
  ];
  return (
    <InDoc doc={m.doc}><div ref={ref} class="drop ctxmenu" role="menu" aria-label="Reading" style={`position:fixed;left:${Math.min(m.x, w.innerWidth - 230)}px;top:${Math.min(m.y, w.innerHeight - 400)}px;z-index:60`}>
      <MenuItems cmds={cmds} onDone={() => { openMenu.value = null; readMenu.value = null; }} />
    </div></InDoc>
  );
}
