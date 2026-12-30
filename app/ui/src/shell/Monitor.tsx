// Monitor window (mockup screen 44): a small floating card with live values, Ctrl+M shows and hides it. Edit picks what it
// shows and the units of charge and energy (also used by the Selections table and Totals). Pin keeps it above dialogs.
import { voltParts, wattParts } from './livevolt';
import { useRef } from 'preact/hooks';
import { outs } from '@/state/popout';
import { OutPart, PopBtn } from './popout';
import { readout, link, readAvg, totalsAt, resetTotal1 } from '@/state/stream';
import { ResetBtn, sinceText } from './ResetBtn';
import { unit, faultList } from '@/state/unit';
import { win } from '@/state/view';
import { monOpen, monPin, monEdit, monItems, monPos, winStats, unitsAh, MON_ITEMS, toggleMonitor, type MonId } from '@/state/sel';
import { readParts } from '@/state/units';
import { span } from './format';
import { modeNow } from './Readouts';
import { partsQ, partsE } from './Selections';
import { hotkeyOf } from './commands';

const RANGES = ['LOW', 'MID', 'HIGH'];
const W = 340;

export function Monitor() {
  const bar = useRef<HTMLDivElement>(null);
  if (!monOpen.value && !outs.value.mon) return null;
  const own = !!outs.value.mon;
  const r = readout.value, u = unit.value, nd = !link.value, st = winStats.value, items = monItems.value;
  const pos = monPos.value ?? { x: Math.max(20, innerWidth - W - 380), y: 258 };
  const x = Math.min(Math.max(0, pos.x), Math.max(0, innerWidth - 120)), y = Math.min(Math.max(0, pos.y), Math.max(0, innerHeight - 60));
  const big = (parts: [string, string], color?: string) => <b style={color ? `color:${color}` : undefined}>{parts[0]}{parts[1] && <u>{parts[1]}</u>}</b>;
  const dash: [string, string] = ['-', ''];
  const wl = span(win.value);
  const total = (k: 'charge' | 'energy', name: string) => <>{name}<ResetBtn tip={`Reset ${k}, ${sinceText(totalsAt.value.at[k])}`} run={() => resetTotal1(k)} /></>;
  const rows: Record<MonId, [preact.ComponentChildren, preact.JSX.Element]> = {
    cur: ['Current', big(nd ? dash : readParts(r.amps, 'A', 3, readAvg.value, r.fine), 'var(--tr2)')],
    volt: ['Voltage', big(nd ? dash : voltParts(r.volts), 'var(--tr1)')],
    pow: ['Power', big(nd ? dash : wattParts(r.watts, 4, r.fine), 'var(--tr3)')],
    mean: [`Mean ${wl}`, big(nd || !st ? dash : readParts(st.a[0], 'A', 4, undefined, st.fine))],
    max: [`Max ${wl}`, big(nd || !st ? dash : readParts(st.a[2], 'A', 4, undefined, st.fine))],
    charge: [total('charge', 'Charge'), big(nd ? dash : partsQ(r.coulombs))],
    energy: [total('energy', 'Energy'), big(nd ? dash : partsE(r.joules))],
    range: ['Range', <b class="sm">{nd ? '-' : RANGES[r.range] ?? '-'}</b>],
    out: ['Output', <b class="sm">{nd || u.output === null ? '-' : u.output ? `On ${modeNow() ?? ''}`.trim() : 'Off'}</b>],
    faults: ['Faults', <b class={`sm ${faultList.value.length ? 'err' : ''}`}>{nd ? '-' : faultList.value.length ? faultList.value.map(f => f.name).join(', ') : 'None'}</b>],
  };
  const down = (e: PointerEvent) => {
    if ((e.target as HTMLElement).closest('button')) return;
    const dx = e.clientX - x, dy = e.clientY - y;
    const mv = (m: PointerEvent) => { monPos.value = { x: Math.max(0, Math.min(innerWidth - 120, m.clientX - dx)), y: Math.max(0, Math.min(innerHeight - 60, m.clientY - dy)) }; };
    const up = () => { removeEventListener('pointermove', mv); removeEventListener('pointerup', up); };
    addEventListener('pointermove', mv); addEventListener('pointerup', up);
  };
  const flip = (id: MonId) => { const on = items.includes(id); monItems.value = on ? items.filter(i => i !== id) : MON_ITEMS.map(m => m.id).filter(i => i === id || items.includes(i)); };
  const ex = x - 250 >= 4 ? x - 250 : x + W + 10;
  return (
    <OutPart part="mon" note={null}>
      <div class={`monwin ${own ? 'own' : monPin.value ? 'pin' : ''}`} style={own ? undefined : `left:${x}px;top:${y}px`} role="dialog" aria-label="Monitor">
        <div class="hd" ref={bar} onPointerDown={own ? undefined : down as never}>Monitor<span class="kb">{hotkeyOf('view.monitor')}</span><span class="r">
          <button class={`btn2 sm ${monEdit.value ? 'on' : ''}`} onClick={() => (monEdit.value = !monEdit.value)}>Edit</button>
          {!own && <button class={`btn2 sm ${monPin.value ? 'on' : ''}`} aria-pressed={monPin.value} title={monPin.value ? 'Unpin' : 'Keep on top'} onClick={() => (monPin.value = !monPin.value)}>Pin</button>}
          <PopBtn part="mon" cls="btn2 sm popm" />
          {!own && <button class="btn2 sm" title="Close" onClick={toggleMonitor}>×</button>}</span></div>
        {items.length ? <div class="mon">{MON_ITEMS.filter(m => items.includes(m.id)).flatMap(m => [<span key={`l${m.id}`}>{rows[m.id][0]}</span>, rows[m.id][1]])}</div>
          : <div class="none">Nothing shown. Press Edit.</div>}
      </div>
      {monEdit.value && (
        <div class={`monedit ${own ? 'own' : monPin.value ? 'pin' : ''}`} style={own ? undefined : `left:${ex}px;top:${y}px`}>
          <div class="hd">Show in monitor</div>
          {MON_ITEMS.map(m => (
            <label key={m.id} class="chk"><i class={items.includes(m.id) ? 'on' : ''}>{items.includes(m.id) ? '✓' : ''}</i>
              <input type="checkbox" checked={items.includes(m.id)} onChange={() => flip(m.id)} />{m.label}</label>))}
          <div class="chk un">Units<span class="seg sm"><button class={!unitsAh.value ? 'on' : ''} onClick={() => (unitsAh.value = false)}>C, J</button>
            <button class={unitsAh.value ? 'on' : ''} onClick={() => (unitsAh.value = true)}>Ah, Wh</button></span></div>
        </div>)}
    </OutPart>
  );
}
