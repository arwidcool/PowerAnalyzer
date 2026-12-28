// Keyboard shortcuts (screen 77): click a key, press the new one.
import { useLayoutEffect, useMemo, useRef, useState } from 'preact/hooks';
import { closeDialog } from '@/state/ui';
import { isDesktop } from '@/link/desktop';
import { allCommands, commandsVersion, eventToHotkey, setKeys, userKeys, type Command } from './commands';
import { MENUS } from './MenuBar';
import { Dialog } from './Modal';
import { assign, clashes, matches, refused } from './keymap';

/** The screen's own names, where a command's menu label says less out of its menu. */
const NAME: Record<string, string> = { 'rec.toggle': 'Record or stop', 'unit.output': 'Output', 'range.auto': 'Auto range', 'view.hold': 'Live or pause' };
const FIRST = ['rec.toggle', 'unit.output', 'range.auto', 'view.hold', 'unit.zero', 'edit.deleteSel', 'view.monitor', 'cap.keep'];
export function nameOf(c: Command): string {
  if (NAME[c.id]) return NAME[c.id];
  const p = c.menuPath?.split('/') ?? [], l = c.label.replace(/\.\.\.$/, '');
  if (p.length > 2) return `${p[1]}: ${l}`;
  if (c.id.startsWith('range.') && l.length < 5) return `${l} range`;
  return c.id.startsWith('view.win.') ? `Window ${l}` : l;
}
function rows(): Command[] {
  const at = (c: Command) => { const i = FIRST.indexOf(c.id); if (i >= 0) return i; const m = MENUS.indexOf((c.menuPath?.split('/')[0] ?? '') as typeof MENUS[number]); return (c.defaultHotkey || c.hotkey ? 100 : 200) + (m < 0 ? 50 : m); };
  return allCommands().filter(c => c.id !== 'esc' && (!c.hidden || c.id === 'menu.f10') && !c.id.startsWith('proj.recent.')).map((c, i) => ({ c, i, k: at(c) })).sort((a, b) => a.k - b.k || a.i - b.i).map(x => x.c);
}

export function KeyEditor() {
  commandsVersion.value;
  const mine = userKeys.value, desktop = isDesktop();
  const [q, setQ] = useState('');
  const [take, setTake] = useState<string | null>(null);
  const [note, setNote] = useState<{ id: string; text: string } | null>(null);
  const [ask, setAsk] = useState<{ id: string; key: string; who: Command[] } | null>(null);
  const [all, setAll] = useState(false);
  const list = useMemo(rows, [commandsVersion.value]);
  const btn = useRef<HTMLButtonElement | null>(null);
  const set = (id: string, key: string) => { setKeys(assign(allCommands(), userKeys.peek(), id, key)); setTake(null); setNote(null); setAsk(null); };

  useLayoutEffect(() => {
    if (!take) return;
    btn.current?.focus();
    // before anything else in the app: the key pressed now is only read, never run
    const down = (e: KeyboardEvent) => {
      e.preventDefault(); e.stopImmediatePropagation();
      const k = eventToHotkey(e);
      if (!k) return;
      if (k === 'Esc') { setTake(null); setNote(null); return; }
      const no = refused(k, desktop);
      if (no) { setNote({ id: take, text: `${k}: ${no}` }); return; }
      const who = clashes(allCommands(), take, k);
      if (who.length) { setAsk({ id: take, key: k, who }); setTake(null); setNote(null); return; }
      set(take, k);
    };
    window.addEventListener('keydown', down, true);
    return () => window.removeEventListener('keydown', down, true);
  }, [take]);

  const start = (id: string) => { setAsk(null); setNote(null); setAll(false); setTake(take === id ? null : id); };
  const shown = list.filter(c => matches(q, nameOf(c), c.hotkey ?? ''));
  const changed = Object.keys(mine).length;
  return (
    <Dialog title="Keyboard shortcuts" width={720} cls="files keyed" foot={<>
      {all ? <span class="fl ask">Reset {changed} {changed === 1 ? 'key' : 'keys'}? <button class="btn2" onClick={() => { setKeys({}); setAll(false); setNote(null); }}>Reset</button><button class="btn2" onClick={() => setAll(false)}>Keep</button></span>
        : <span class="fl"><button class="btn2" disabled={!changed} title={changed ? undefined : 'Nothing changed.'} onClick={() => { setTake(null); setAsk(null); setAll(true); }}>Reset all</button></span>}
      <button class="btn2 pri" onClick={closeDialog}>Close</button></>}>
      <div class="dlg-b">
        <input class="input" placeholder="Search" aria-label="Search" value={q} onInput={e => setQ((e.target as HTMLInputElement).value)} />
        <div class="keyrows">
          {shown.map(c => {
            const on = take === c.id, a = ask?.id === c.id ? ask : null, diff = Object.hasOwn(mine, c.id);
            const fixed = c.id === 'help.guide', kept = c.hotkey && !fixed ? c.hotkey.split(' / ').map(k => refused(k, desktop)).find(Boolean) : null;
            const say = a ? `${a.key} is ${a.who.map(nameOf).join(' and ')}.` : note?.id === c.id ? note.text : on ? 'Esc cancels.' : kept ?? '';
            return (
              <div key={c.id} class="keyrow" data-id={c.id}>
                <span class="nm">{nameOf(c)}</span>
                <span class={`say ${note?.id === c.id || kept && !on && !a ? 'bad' : ''}`} role={say ? 'status' : undefined}>{say}</span>
                {a ? <><button class="lk" onClick={() => set(c.id, a.key)}>Use here</button><button class="lk" onClick={() => setAsk(null)}>Cancel</button></> : <>
                  {on && c.hotkey && <button class="lk" onClick={() => set(c.id, '')}>Clear</button>}
                  {diff && <button class="lk" title={c.defaultHotkey ? `Back to ${c.defaultHotkey}` : 'Back to no key'} onClick={() => {
                    const d = c.defaultHotkey ?? '', who = clashes(allCommands(), c.id, d);
                    if (who.length) { setTake(null); setAsk({ id: c.id, key: d, who }); } else set(c.id, d);
                  }}>Reset</button>}</>}
                <button ref={on ? btn : undefined} disabled={fixed} title={fixed ? 'F1 is always the guide.' : undefined} class={`key ${on ? 'on' : ''} ${note?.id === c.id || kept && !on ? 'bad' : ''}`} aria-label={`Key of ${nameOf(c)}: ${c.hotkey || 'not set'}`} onClick={() => start(c.id)}>{on ? 'Press a key' : c.hotkey || 'Not set'}</button>
              </div>);
          })}
          {!shown.length && <p class="mut say">Nothing found.</p>}
        </div>
      </div>
    </Dialog>
  );
}
