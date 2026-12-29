// Track heights (mockup screen 53): the Tracks button and popover (S, M or L per track, show toggle, min height) and the
// drag lines between plot tracks. The heights live in state/trackh.ts, the plot draws them (shell/plot.ts, App.tsx).
import { winOf } from '@/state/popout';
import { useEffect, useRef, useState } from 'preact/hooks';
import { tracks, setTrack, tracksOn, type TrackId } from '@/state/view';
import { weights, minPx, rangeOn, busOn, rangeSize, tracksOpen, sizeOf, setSize, resetHeights, dragPair, clampMin, SIZES, MIN_PX_MIN, MIN_PX_MAX } from '@/state/trackh';
import { activeTab, tabs } from '@/state/capture';
import { EXTRA_MAX, loadCap, loadOnly, setLoad } from '@/state/alone';
import { numIn } from './format';

const ROWS: { k: TrackId; name: string; c: string }[] = [
  { k: 'I', name: 'Current', c: 'var(--tr2)' }, { k: 'V', name: 'Voltage', c: 'var(--tr1)' }, { k: 'P', name: 'Power', c: 'var(--tr3)' },
];

/** The current without the part of the capacitors on OUT+, and what is connected there. */
function LoadRows() {
  const on = loadOnly.value, tab = tabs.value.find(t => t.id === activeTab.value), no = !!tab && !tab.cap.source;
  const [txt, setTxt] = useState(String(loadCap.value)), [bad, setBad] = useState(false);
  useEffect(() => setTxt(String(loadCap.value)), [loadCap.value]);
  const keep = () => { const v = txt.trim() ? numIn(txt, 'µF') : 0; if (!(v >= 0 && v <= EXTRA_MAX)) { setBad(true); return; } setBad(false); setLoad(on, v); };
  return <>
    <div class={`trow ${on && !no ? '' : 'off'}`}><i style="background:var(--tr2)"></i><span title={no ? 'This tab holds no raw samples.' : 'Current without the capacitors on OUT+.'}>Load only</span>
      <span class="mut">LOW and MID</span>
      <button class={`tog ${on && !no ? 'on' : ''}`} role="switch" aria-checked={on && !no} aria-label="Load only" disabled={no} title={no ? 'This tab holds no raw samples.' : undefined} onClick={() => setLoad(!on)}></button>
    </div>
    {on && !no && <div class="tmin"><span title="Capacitance you connected. 0: none.">Added capacitance</span>
      <span class={`fld ${bad ? 'bad' : ''}`}><input value={txt} aria-label="Added capacitance" onInput={e => { setTxt((e.target as HTMLInputElement).value); setBad(false); }}
        onBlur={keep} onKeyDown={e => { if (e.key === 'Enter') (e.target as HTMLInputElement).blur(); if (e.key === 'Escape') setTxt(String(loadCap.value)); }} /><u>µF</u></span></div>}
  </>;
}
/** Beside the button while it is on: the plot does not show what was measured. */
function LoadTag() {
  const tab = tabs.value.find(t => t.id === activeTab.value);
  return loadOnly.value && (!tab || tab.cap.source) ? <span class="lg mut">Load only</span> : null;
}

/** The button on the plot's tool row, and the popover under it. */
export function TracksBtn() {
  const open = tracksOpen.value, btn = useRef<HTMLButtonElement>(null), box = useRef<HTMLDivElement>(null);
  const [pos, setPos] = useState<{ top: number; right: number }>({ top: 0, right: 0 });
  const [txt, setTxt] = useState(String(minPx.value)), [bad, setBad] = useState(false);
  useEffect(() => setTxt(String(minPx.value)), [minPx.value, open]);
  useEffect(() => {
    if (!open) return;
    const r = btn.current?.getBoundingClientRect();
    if (r) setPos({ top: Math.round(r.bottom) + 4, right: Math.max(8, Math.round(winOf(btn.current).innerWidth - r.right)) });
    const key = (e: KeyboardEvent) => { if (e.key === 'Escape') { tracksOpen.value = false; e.stopPropagation(); } };
    const down = (e: MouseEvent) => { const t = e.target as HTMLElement; if (!box.current?.contains(t) && !btn.current?.contains(t)) tracksOpen.value = false; };
    addEventListener('keydown', key, true); addEventListener('mousedown', down);
    return () => { removeEventListener('keydown', key, true); removeEventListener('mousedown', down); };
  }, [open]);
  const keepMin = () => {
    const v = numIn(txt, 'px');
    if (!isFinite(v) || v < MIN_PX_MIN || v > MIN_PX_MAX) { setBad(true); return; }
    setBad(false); minPx.value = clampMin(v);
  };
  return (
    <>
      <LoadTag />
      <button ref={btn} class={`dtool ${open ? 'on' : ''}`} aria-haspopup="dialog" aria-expanded={open} title="Track heights" onClick={() => (tracksOpen.value = !open)}>Tracks</button>
      {open && (
        <div class="apop" ref={box} role="dialog" aria-label="Tracks" style={`top:${pos.top}px;right:${pos.right}px;width:400px`}>
          <div class="hd">Tracks<span class="r">Drag a line to resize</span></div>
          <div class="body">
            {ROWS.map(r => {
              const on = tracks.value[r.k], sz = sizeOf(weights.value[r.k]);
              return (
                <div class={`trow ${on ? '' : 'off'}`} key={r.k}><i style={`background:${r.c}`}></i><span>{r.name}</span>
                  <div class="seg sm">{SIZES.map(s => <button key={s} class={s === sz ? 'on' : ''} title={s === 'S' ? 'Small' : s === 'M' ? 'Medium' : 'Large'} onClick={() => setSize(r.k, s)}>{s}</button>)}</div>
                  <button class={`tog ${on ? 'on' : ''}`} role="switch" aria-checked={on} aria-label={`Show ${r.name}`} disabled={on && tracksOn() <= 1}
                    title={on && tracksOn() <= 1 ? 'Keep one track shown.' : undefined} onClick={() => setTrack(r.k, !on)}></button>
                </div>
              );
            })}
            <div class={`trow ${rangeOn.value ? '' : 'off'}`}><i style="background:var(--muted)"></i><span>Range</span>
              <div class="seg sm">{SIZES.map(s => <button key={s} class={s === rangeSize.value ? 'on' : ''} title={s === 'S' ? 'Small' : s === 'M' ? 'Medium' : 'Large'} onClick={() => (rangeSize.value = s)}>{s}</button>)}</div>
              <button class={`tog ${rangeOn.value ? 'on' : ''}`} role="switch" aria-checked={rangeOn.value} aria-label="Show Range" onClick={() => (rangeOn.value = !rangeOn.value)}></button>
            </div>
            <div class={`trow ${busOn.value ? '' : 'off'}`}><i style="background:var(--accent)"></i><span>Logic</span>
              <span class="mut">UART, I2C, SPI</span>
              <button class={`tog ${busOn.value ? 'on' : ''}`} role="switch" aria-checked={busOn.value} aria-label="Show Logic" onClick={() => (busOn.value = !busOn.value)}></button>
            </div>
            <LoadRows />
            <div class="tmin"><span>Min height</span>
              <span style="display:flex;gap:8px;align-items:center"><button class="btn2 xs" onClick={resetHeights}>Reset</button>
                <span class={`fld ${bad ? 'bad' : ''}`}><input value={txt} aria-label="Min height" onInput={e => { setTxt((e.target as HTMLInputElement).value); setBad(false); }}
                  onBlur={keepMin} onKeyDown={e => { if (e.key === 'Enter') (e.target as HTMLInputElement).blur(); if (e.key === 'Escape') setTxt(String(minPx.value)); }} /><u>px</u></span></span>
            </div>
          </div>
        </div>
      )}
    </>
  );
}

/** The lines between neighbouring tracks: drag one to move height from one track to the other. `ys` are the lines' y in
 *  px of the plot, `keys` the shown tracks top to bottom, `ppw` the px of one unit of weight. */
export function TrackHandles({ ys, keys, ppw }: { ys: number[]; keys: TrackId[]; ppw: number }) {
  const [drag, setDrag] = useState<number | null>(null);
  const down = (i: number) => (e: PointerEvent) => {
    if (e.button !== 0) return;
    e.preventDefault(); e.stopPropagation();
    const a = keys[i], b = keys[i + 1], y0 = e.clientY, wa = weights.peek()[a], wb = weights.peek()[b];
    setDrag(i);
    const mv = (m: PointerEvent) => { const [na, nb] = dragPair(wa, wb, m.clientY - y0, ppw, minPx.peek()); weights.value = { ...weights.peek(), [a]: na, [b]: nb }; };
    const up = () => { removeEventListener('pointermove', mv); removeEventListener('pointerup', up); setDrag(null); };
    addEventListener('pointermove', mv); addEventListener('pointerup', up);
  };
  return <>{ys.map((y, i) => (
    <div key={i} class={`thandle ${drag === i ? 'drag' : ''}`} style={`top:${Math.round(y) - 4}px`} role="separator" aria-orientation="horizontal"
      aria-label={`Resize ${keys[i]} and ${keys[i + 1]}`} onPointerDown={down(i) as never} onDblClick={(e: Event) => { e.stopPropagation(); resetHeights(); }}></div>
  ))}</>;
}
