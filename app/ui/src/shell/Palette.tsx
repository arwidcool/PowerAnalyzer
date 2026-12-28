// Command palette (Ctrl+K): fuzzy search over every command (BetterSPICE shell/Palette.tsx).
import { useEffect, useMemo, useRef, useState } from 'preact/hooks';
import { closeDialog, showToast } from '@/state/ui';
import { allCommands, commandsVersion, fuzzyScore, keyShown, runCommand, type Command } from './commands';
import { MENUS } from './MenuBar';
import { Modal } from './Modal';

const RECENT = 'pa.palRecent';
function recentIds(): string[] { try { const v = JSON.parse(localStorage.getItem(RECENT) || '[]'); return Array.isArray(v) ? v.map(String).slice(0, 5) : []; } catch { return []; } }
function remember(id: string) { try { localStorage.setItem(RECENT, JSON.stringify([id, ...recentIds().filter(x => x !== id)].slice(0, 5))); } catch { /* session only */ } }

interface Item { id: string; label: string; path: string; hotkey?: string; disabled: boolean; why?: string; run: () => void }

export function Palette() {
  commandsVersion.value;
  const [q, setQ] = useState('');
  const [sel, setSel] = useState(0);
  const input = useRef<HTMLInputElement>(null), list = useRef<HTMLUListElement>(null);
  useEffect(() => { input.current?.focus(); }, []);

  const items = useMemo<Item[]>(() => {
    const recent = recentIds();
    const mIdx = (c: Command) => { const m = MENUS.indexOf((c.menuPath?.split('/')[0] ?? '') as typeof MENUS[number]); return m < 0 ? MENUS.length : m; };
    const cmds: Item[] = allCommands().filter(c => !c.hidden)
      .map((c, i) => ({ c, i })).sort((a, b) => mIdx(a.c) - mIdx(b.c) || (a.c.group ?? 0) - (b.c.group ?? 0) || a.i - b.i).map(x => x.c)
      .map(c => {
        const p = c.menuPath?.split('/') ?? [];
        const label = p.length >= 3 ? `${p[1]}: ${c.label}` : c.label;
        const dis = !!c.enabled && !c.enabled(), why = dis ? c.disabledHint || c.disabledTitle?.() || 'Not available now.' : undefined;
        return { id: c.id, label, path: p[0] ?? '', hotkey: keyShown(c.hotkey), disabled: dis, why,
          run: () => { if (dis) showToast(why!, 3500); else runCommand(c.id); } };
      });
    if (!q.trim()) {
      const rest = cmds.filter(c => !recent.includes(c.id));
      return [...recent.map(id => cmds.find(c => c.id === id)).filter((c): c is Item => !!c).map(c => ({ ...c, path: 'Recent' })),
        ...rest.filter(c => !c.disabled), ...rest.filter(c => c.disabled)].slice(0, 60);
    }
    return cmds.map(i => ({ i, s: Math.max(fuzzyScore(q, i.label), fuzzyScore(q, i.path + ' ' + i.label) - 5) - (i.disabled ? 40 : 0) }))
      .filter(x => x.s >= 0).sort((a, b) => b.s - a.s).slice(0, 60).map(x => x.i);
  }, [q, commandsVersion.value]);

  useEffect(() => { setSel(0); }, [q]);
  useEffect(() => { list.current?.querySelector('.on')?.scrollIntoView({ block: 'nearest' }); }, [sel]);
  const go = (i: number) => { const it = items[i]; closeDialog(); if (!it) return; remember(it.id); it.run(); };
  return (
    <Modal>
      <div class="backdrop pal-back" onMouseDown={e => { if (e.target === e.currentTarget) closeDialog(); }}>
        <div class="pal" role="dialog" aria-label="Command palette">
          <input ref={input} placeholder="Search commands" value={q} aria-label="Search commands"
            onInput={e => setQ((e.currentTarget as HTMLInputElement).value)}
            onKeyDown={e => {
              if (e.key === 'ArrowDown') { e.preventDefault(); setSel(s => Math.min(items.length - 1, s + 1)); }
              else if (e.key === 'ArrowUp') { e.preventDefault(); setSel(s => Math.max(0, s - 1)); }
              else if (e.key === 'Enter') { e.preventDefault(); go(sel); }
            }} />
          <ul ref={list} role="listbox">
            {items.map((it, i) => (
              <li key={it.id} role="option" aria-selected={i === sel} aria-disabled={it.disabled || undefined} title={it.why}
                class={(i === sel ? 'on' : '') + (it.disabled ? ' dis' : '')} onMouseMove={() => setSel(i)} onClick={() => go(i)}>
                <span class="lab">{it.label}</span><span class="path">{it.path}</span>{it.hotkey ? <kbd>{it.hotkey}</kbd> : <span />}
              </li>
            ))}
            {items.length === 0 && <li class="none">Nothing matches.</li>}
          </ul>
        </div>
      </div>
    </Modal>
  );
}
