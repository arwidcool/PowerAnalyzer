// References (screen 67): the block at the top of the Readings pane and the chips in the plot's legend row.
import { noneTip } from '@/state/missing';
import { LossMarks } from './LossMarks';
import { useRef, useState } from 'preact/hooks';
import { tabs, activeTab } from '@/state/capture';
import { openMenu, showToast } from '@/state/ui';
import { ovPick, statsFor, tabName, viewOf, wholeOf, winStats } from '@/state/sel';
import { changePct, refChanges } from '@/state/selmath';
import {
  refList, refTick, refVar, refsFull, refStats, addRef, removeRef, showRef, moveRef, alignAll, alignDrag, triggerOffset, whyNoTrigger, fmtOff, MAX_REFS, type Ref,
} from '@/state/refs';
import { MenuItems } from './MenuBar';
import type { Command } from './commands';
import { openRecordings } from './coreCommands';
import { eng, span } from './format';
import { winOf } from '@/state/popout';

const FULL = 'Five references at most.';
const line = (r: Ref) => `background:${r.on ? `var(${refVar(r)})` : 'var(--muted)'}`;
const cmd = (id: string, label: string, run: () => void, extra: Partial<Command> = {}): Command => ({ id: 'ref.' + id, label, group: 0, run, menuPath: 'Reference/' + label, ...extra });

/** Rows of a reference's right-click menu, the same on its row and its chip. */
function refCmds(r: Ref, shown: number): Command[] {
  const trg = r.tab === shown ? null : triggerOffset(shown, r.tab), self = () => r.tab !== shown;
  return [
    cmd('show', r.on ? 'Hide' : 'Show', () => showRef(r.tab, !r.on)),
    cmd('drag', 'Align by drag', () => { const on = alignDrag.value && ovPick.value === r.tab; ovPick.value = r.tab; showRef(r.tab, true); alignDrag.value = !on; }, { group: 1, enabled: self, checked: () => alignDrag.value && ovPick.value === r.tab }),
    cmd('trig', 'Align at trigger', () => { moveRef(r.tab, trg!); alignDrag.value = false; }, { group: 1, enabled: () => trg !== null, disabledTitle: () => whyNoTrigger(shown) ?? 'No trigger point.' }),
    cmd('zero', 'Align at start', () => moveRef(r.tab, 0), { group: 1, enabled: () => r.off !== 0 }),
    cmd('del', 'Remove', () => removeRef(r.tab), { group: 2 }),
  ];
}
const Menu = ({ x, y, up, cmds, label, done }: { x: number; y: number; up?: boolean; cmds: Command[]; label: string; done: () => void }) => (
  <div class="drop ctxmenu" role="menu" aria-label={label} style={`position:fixed;z-index:60;${up ? 'right' : 'left'}:${x}px;top:${y}px`}>
    <MenuItems cmds={cmds} onDone={() => { openMenu.value = null; done(); }} /></div>
);

/** One chip per reference: a click hides or shows it, a right click opens its menu. */
export function RefChips({ shown }: { shown: number }) {
  const [menu, setMenu] = useState<{ tab: number; x: number; y: number; up: boolean } | null>(null);
  const list = refList.value.filter(r => r.tab !== shown), m = menu && list.find(r => r.tab === menu.tab);
  return (
    <>
      {list.map(r => {
        const n = tabName(r.tab), moved = Math.abs(r.off) >= 1e-9;
        return (
          <button key={r.tab} class={`lg lgc refchip ${r.on ? '' : 'off'}`} aria-pressed={r.on} title={`${r.on ? 'Hide' : 'Show'} ${n}${moved ? `. Moved ${fmtOff(r.off)}.` : ''}`} onClick={() => showRef(r.tab, !r.on)}
            onContextMenu={e => { e.preventDefault(); e.stopPropagation(); const W = winOf(e.currentTarget as Node).innerWidth, up = e.clientX > W - 260; setMenu({ tab: r.tab, x: up ? W - e.clientX : e.clientX, y: e.clientY, up }); openMenu.value = '__refchip'; }}>
            <i style={line(r)}></i><span>{n}</span>{moved && alignDrag.value && <em>{fmtOff(r.off)}</em>}
          </button>);
      })}
      {m && openMenu.value === '__refchip' && <Menu up={menu!.up} x={menu!.x} y={menu!.y} label="Reference" cmds={refCmds(m, shown)} done={() => setMenu(null)} />}
    </>
  );
}

/** Recordings from files become references: the view stays where it is. */
async function fromFiles(files: File[]) {
  const had = new Set(tabs.peek().map(t => t.id)), was = activeTab.peek();
  await openRecordings(files);
  const now = tabs.peek().filter(t => !had.has(t.id));
  if (now.length) activeTab.value = was;
  const left = now.filter(t => !addRef(t.id));
  if (left.length) showToast(`${FULL} ${left.length} only opened.`, 5000);
}
function pickFiles() {
  const el = document.createElement('input');
  el.type = 'file'; el.accept = '.pacap'; el.multiple = true;
  el.onchange = () => void fromFiles(Array.from(el.files ?? []));
  el.click();
}

/** References, on top of the Readings pane. Nothing without references. */
export function RefPanel({ shown }: { shown: number }) {
  const [menu, setMenu] = useState<{ tab: number; x: number; y: number } | null>(null);
  const [add, setAdd] = useState<{ x: number; y: number } | null>(null);
  const btn = useRef<HTMLButtonElement>(null);
  const list = refList.value;
  if (!list.length) return null;
  void refTick.value;   // Live among them: read again
  const v = viewOf(shown), st = shown === 0 ? winStats.value : v && statsFor(shown, v[0], v[1]), mean = st?.a[0] ?? NaN;
  const m = menu && list.find(r => r.tab === menu.tab), why = whyNoTrigger(shown), full = refsFull();
  // no "-0.0"
  const pct = (x: number) => { const r = Math.round(x * 10) / 10 || 0; return isFinite(x) ? `${r > 0 ? '+' : ''}${r.toFixed(1)} %` : '-'; };
  const free = [0, ...tabs.value.map(t => t.id)].filter(id => id !== shown && !list.some(r => r.tab === id));
  const cmds = [...free.map(id => cmd('add' + id, tabName(id), () => { addRef(id); })), cmd('file', 'From file...', pickFiles, { group: 1 })];
  return (
    <div class="panel refp"><h2>References<span class="r">{list.length} of {MAX_REFS}</span></h2>
      <table class="seltbl"><thead><tr><th>Name</th><th title="Mean of the part shown">Mean I</th><th title="Shown mean against the reference">Change</th></tr></thead><tbody>
        <tr><td class="nm"><i class="ln" style="background:var(--tr2)"></i><span title={tabName(shown)}>{tabName(shown)}</span></td><td>{eng(mean, 'A', 4, st?.fine)}</td><td></td></tr>
        {list.map(r => {
          const self = r.tab === shown, s = self ? st : refStats(r, shown), a = s?.a[0] ?? NaN, n = tabName(r.tab);
          const part = !self && !!v && !!s && s.n > 0 && s.dur < (v[1] - v[0]) * 0.98;
          return (
            <tr key={r.tab} title={noneTip(s)} class={r.on ? '' : 'off'} onContextMenu={e => { e.preventDefault(); setMenu({ tab: r.tab, x: innerWidth - e.clientX, y: e.clientY }); openMenu.value = '__ref'; }}>
              <td class="nm"><i class="ln" style={line(r)}></i><span title={n}>{n}</span><LossMarks s={s} />{part && !s?.gaps && <em class="lostmk" title={`Covers ${span(s!.dur)} of the view.`}>part</em>}
                <button class="selx" title="Remove" aria-label={`Remove ${n}`} onClick={() => removeRef(r.tab)}>×</button></td>
              <td>{eng(a, 'A', 4, s?.fine)}</td><td>{self ? '' : pct(changePct(mean, a))}{self ? <span class="mut">Shown</span> : <button class="reft" aria-label={`${r.on ? 'Hide' : 'Show'} ${n}`} onClick={() => showRef(r.tab, !r.on)}>{r.on ? 'Hide' : 'Show'}</button>}</td>
            </tr>);
        })}
      </tbody></table>
      <table class="seltbl refchg" aria-label="Change against each reference"><thead><tr><th>Change</th><th title="Highest current">Peak</th><th>Charge</th><th>Energy</th><th title="Length of the recording">Length</th></tr></thead><tbody>
        {list.filter(r => r.tab !== shown).map(r => {
          const len = (id: number) => { const w = id ? wholeOf(id) : null; return w ? w[1] - w[0] : NaN; };
          return (
            <tr key={r.tab} class={r.on ? '' : 'off'}>
              <td class="nm"><i class="ln" style={line(r)}></i><span title={tabName(r.tab)}>{tabName(r.tab)}</span></td>
              {refChanges(st, refStats(r, shown), len(shown), len(r.tab)).map((x, i) => <td key={i} class={x >= 0.05 ? 'worse' : x <= -0.05 ? 'better' : ''}>{pct(x)}</td>)}
            </tr>);
        })}
      </tbody></table>
      <div class="selbtns">
        <button ref={btn} class="btn2" disabled={full} title={full ? FULL : undefined} aria-haspopup="menu"
          onClick={() => { const b = btn.current!.getBoundingClientRect(); setAdd({ x: b.left, y: b.bottom + 4 }); openMenu.value = '__refadd'; }}>Add recording</button>
        <button class="btn2" disabled={!!why} title={why ?? undefined} onClick={() => { const miss = alignAll(shown); if (miss.length) showToast(`No trigger point in ${miss.join(', ')}.`, 4000); }}>Align at trigger</button>
      </div>
      {m && openMenu.value === '__ref' && <Menu up x={menu!.x} y={menu!.y} label="Reference" cmds={refCmds(m, shown)} done={() => setMenu(null)} />}
      {add && openMenu.value === '__refadd' && <Menu x={add.x} y={add.y} label="Add recording" cmds={cmds} done={() => setAdd(null)} />}
    </div>
  );
}
