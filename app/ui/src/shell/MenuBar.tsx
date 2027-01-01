// Menu bar driven by the command registry (BetterSPICE shell/MenuBar.tsx): click opens, hover switches while one is
// open, arrow keys move and switch menus, Enter runs, Esc closes, fly-outs for three-part menu paths, F10 opens File.
// Rows the firmware or the app cannot do yet are greyed with the reason on hover. Item rows keep the mockup's
// `.it` class (screen 12) on real buttons.
import { winOf } from '@/state/popout';
import { UpdatePill } from '@/update/UpdatePanel';
import { NoticeBtn } from './Notices';
import { supply, zeroSweep } from '@/state/unit';
import { link, linkLost } from '@/state/stream';
import { useEffect, useLayoutEffect, useRef, useState } from 'preact/hooks';
import type { JSX } from 'preact';
import { openMenu } from '@/state/ui';
import { unit } from '@/state/unit';
import { tabs, activeTab } from '@/state/capture';
import { rec } from '@/state/record';
import { LayoutControls } from './Arrange';
import { commandsVersion, keyShown, menuCommands, type Command } from './commands';
import { recName } from '@/state/recname';

export const MENUS = ['File', 'Edit', 'View', 'Instrument', 'Capture', 'Analysis', 'Tools', 'Help'] as const;

function Row({ c, label = c.label, onDone }: { c: Command; label?: string; onDone: () => void }) {
  const dis = c.enabled ? !c.enabled() : false;
  return (
    <button key={c.id} role="menuitem" class={`it ${dis ? 'dis' : ''} ${c.hl?.() ? 'hl' : ''}`} disabled={dis}
      title={dis ? c.disabledTitle?.() : undefined} data-cmd={c.id} onClick={() => { onDone(); c.run(); }}>
      <span class="ck">{c.checked?.() ? '✓' : ''}</span><span>{label}</span>{keyShown(c.hotkey) ? <kbd>{keyShown(c.hotkey)}</kbd> : <span />}
    </button>
  );
}

/** Fly-out: opens on hover or click, position fixed beside its row, flips left near the window edge. */
function SubMenu({ label, kids, onDone }: { label: string; kids: Command[]; onDone: () => void }) {
  const [pos, setPos] = useState<{ x: number; y: number; left: boolean } | null>(null);
  const ref = useRef<HTMLDivElement>(null);
  const open = () => {
    const r = ref.current!.getBoundingClientRect();
    const left = r.right + 280 > innerWidth;
    setPos({ x: left ? r.left : r.right, y: Math.min(r.top - 6, innerHeight - 32 * kids.length - 20), left });
  };
  return (
    <div ref={ref} class="msub" role="none" onMouseEnter={open} onMouseLeave={() => setPos(null)}>
      <button role="menuitem" aria-haspopup="menu" aria-expanded={!!pos} class={'it msub-btn' + (pos ? ' hi' : '')} onClick={() => (pos ? setPos(null) : open())}>
        <span class="ck" /><span>{label}</span><span class="msub-arrow">▸</span>
      </button>
      {pos && (
        <div class="drop msub-drop" role="menu" aria-label={label}
          style={{ left: pos.left ? 'auto' : pos.x + 'px', right: pos.left ? (innerWidth - pos.x) + 'px' : undefined, top: Math.max(8, pos.y) + 'px' }}>
          {kids.map(k => <Row key={k.id} c={k} onDone={onDone} />)}
        </div>
      )}
    </div>
  );
}

export function MenuItems({ cmds, onDone }: { cmds: Command[]; onDone: () => void }) {
  const out: JSX.Element[] = [];
  let g: number | undefined;
  const done = new Set<string>();
  for (const c of cmds) {
    if (g !== undefined && c.group !== g) out.push(<hr key={'hr' + c.id} />);
    if (c.heading && c.group !== g) out.push(<div class="grp" key={'g' + c.id}>{c.heading}</div>);
    g = c.group;
    const parts = c.menuPath?.split('/') ?? [];
    if (parts.length >= 3) {
      const sub = parts[1];
      if (done.has(sub)) continue;
      done.add(sub);
      out.push(<SubMenu key={'sub-' + sub} label={sub} kids={cmds.filter(k => { const q = k.menuPath?.split('/') ?? []; return q.length >= 3 && q[1] === sub; })} onDone={onDone} />);
      continue;
    }
    out.push(<Row key={c.id} c={c} onDone={onDone} />);
  }
  return <>{out}</>;
}

function Menu({ name }: { name: string }) {
  commandsVersion.value;
  const open = openMenu.value === name;
  const cmds = open ? menuCommands(name) : [];
  const dropRef = useRef<HTMLDivElement>(null);
  useLayoutEffect(() => {
    const d = dropRef.current; if (!open || !d) return;
    d.style.left = '';
    const r = d.getBoundingClientRect(), over = r.right - (winOf(d).innerWidth - 8);
    if (over > 0) d.style.left = `${-Math.min(over, r.left - 8)}px`;
  }, [open]);
  return (
    <div class="mwrap">
      <button class={'mbtn' + (open ? ' open' : '')} aria-haspopup="menu" aria-expanded={open} data-menu={name}
        onMouseDown={e => { e.preventDefault(); openMenu.value = open ? null : name; }}
        onClick={e => { if (e.detail === 0) openMenu.value = open ? null : name; }}
        onMouseEnter={() => { if (openMenu.value && openMenu.value !== name && openMenu.value !== '__toolmore') openMenu.value = name; }}>
        {name}
      </button>
      {open && (
        <div ref={dropRef} class={'drop' + (cmds.length > 36 ? ' cols2' : '')} role="menu" aria-label={name}>
          <MenuItems cmds={cmds} onDone={() => { openMenu.value = null; }} />
        </div>
      )}
    </div>
  );
}

/** Only when the unit cannot work from its input: the volts and what to do. */
function InputWarn() {
  const s = supply.value;
  return s?.bad ? <span class="vin-warn" role="alert">{s.src} {s.volts === null ? '' : `${s.volts.toFixed(2)} V. `}{s.bad}</span> : null;
}

/** The unit zeroes itself after a start and every 30 min, output off (firmware board/ZeroSweep). */
function ZeroRun() {
  const p = zeroSweep.value;
  return link.value && p > 0 && unit.value.output === false ? <span class="zero-run" role="status" title="Output on ends it.">Zeroing Low range, {p} %</span> : null;
}

export function MenuBar() {
  const u = unit.value;
  useEffect(() => {
    const onDown = (e: MouseEvent) => {
      if (!openMenu.value) return;
      const t = e.target as HTMLElement;
      if (!t.closest('.mwrap') && !t.closest('.tool-more') && !t.closest('.msub-drop') && !t.closest('.ctxmenu')) openMenu.value = null;
    };
    const onKey = (e: KeyboardEvent) => {
      const m = openMenu.value;
      if (!m || !MENUS.includes(m as typeof MENUS[number])) return;
      const a = document.activeElement as HTMLElement | null;
      const sub = a?.closest<HTMLElement>('.msub-drop');
      // The menu closes (command Esc): the keyboard stays at its name, not at the top of the page.
      if (e.key === 'Escape') { a?.closest('.mwrap')?.querySelector<HTMLButtonElement>('.mbtn')?.focus(); return; }
      if (a?.classList.contains('msub-btn') && (e.key === 'ArrowRight' || e.key === 'Enter' || e.key === ' ')) {
        e.preventDefault(); e.stopPropagation();
        if (a.getAttribute('aria-expanded') !== 'true') a.click();
        requestAnimationFrame(() => a.parentElement?.querySelector<HTMLButtonElement>('.msub-drop button:not(:disabled)')?.focus());
        return;
      }
      if (sub && e.key === 'ArrowLeft') {
        e.preventDefault(); e.stopPropagation();
        const btn = sub.closest('.msub')?.querySelector<HTMLButtonElement>('.msub-btn');
        btn?.click(); btn?.focus();
        return;
      }
      const items = sub ? [...sub.querySelectorAll<HTMLButtonElement>('button:not(:disabled)')]
        : [...document.querySelectorAll<HTMLButtonElement>('.menu .drop button:not(:disabled)')].filter(b => !b.closest('.msub-drop'));
      const i = items.indexOf(document.activeElement as HTMLButtonElement);
      if (e.key === 'ArrowDown' || e.key === 'ArrowUp') {
        e.preventDefault(); e.stopPropagation();
        const n = items.length; if (!n) return;
        items[e.key === 'ArrowDown' ? (i + 1 + n) % n : (i - 1 + n) % n].focus();
      } else if (e.key === 'ArrowLeft' || e.key === 'ArrowRight') {
        e.preventDefault(); e.stopPropagation();
        const k = MENUS.indexOf(m as typeof MENUS[number]);
        openMenu.value = MENUS[(k + (e.key === 'ArrowRight' ? 1 : MENUS.length - 1)) % MENUS.length];
        requestAnimationFrame(() => document.querySelector<HTMLButtonElement>('.menu .drop button:not(:disabled)')?.focus());
      }
    };
    window.addEventListener('mousedown', onDown);
    window.addEventListener('keydown', onKey, true);
    return () => { window.removeEventListener('mousedown', onDown); window.removeEventListener('keydown', onKey, true); };
  }, []);
  const tab = tabs.value.find(t => t.id === activeTab.value);
  const unitName = (link.value || linkLost.value) && u.model ? `${u.model}${u.serial ? ` ${u.serial}` : ''}` : '';
  const fname = tab ? recName(tab.cap.name) : rec.value ? `${unitName || 'Live'} · recording to ${rec.value.name}.pacap` : unitName || 'No instrument';
  useEffect(() => { document.title = `${fname} - PowerAnalyzer`; }, [fname]);
  return (
    <nav class="menu" aria-label="Main menu">
      <div class="mark" aria-label="PowerAnalyzer">Power<em>Analyzer</em></div>
      {MENUS.map(m => <Menu key={m} name={m} />)}
      <span class="fname" title={fname}>{fname}</span>
      <InputWarn />
      <ZeroRun />
      <LayoutControls />
      <NoticeBtn />
      <UpdatePill />
    </nav>
  );
}
