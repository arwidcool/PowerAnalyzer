// Over the current and the power track: the line that names the peaks past the scale, a button with the three ways to
// show them. A click on a peak's window goes there.
import { useEffect, useRef, useState } from 'preact/hooks';
import { PEAK_MODES } from '@/state/peakmath';
import { peakMode, setPeakMode } from '@/state/peaks';
import { peakBars, peakRev } from './peakdraw';

const stop = (e: Event) => e.stopPropagation();

export function PeakBars({ cv, onWindow }: { cv: HTMLCanvasElement | null; onWindow: (t0: number, t1: number) => void }) {
  peakRev.value;
  const [open, setOpen] = useState(-1);
  const box = useRef<HTMLDivElement>(null);
  // the menu closes on a press elsewhere and on Escape
  useEffect(() => {
    if (open < 0) return;
    const down = (e: Event) => { if (!box.current?.contains(e.target as Node)) setOpen(-1); };
    const key = (e: KeyboardEvent) => { if (e.key === 'Escape') { e.stopPropagation(); setOpen(-1); } };
    const d = box.current!.ownerDocument;
    d.addEventListener('pointerdown', down, true); d.addEventListener('keydown', key, true);
    return () => { d.removeEventListener('pointerdown', down, true); d.removeEventListener('keydown', key, true); };
  }, [open]);
  if (!cv) return null;
  const bars = peakBars(cv);
  return (
    <div ref={box} class="peakbars" onPointerDown={stop} onPointerMove={stop} onDblClick={stop}>
      {bars.map((b, i) => (
        <div key={b.unit}>
          <button class="peakline" style={`top:${b.top}px;right:${b.right}px`} aria-haspopup="menu" aria-expanded={open === i} title="Peaks above the scale" onClick={() => setOpen(open === i ? -1 : i)}>{b.text}<i /></button>
          {open === i && <div class="drop peakmenu" role="menu" style={`top:${b.top + 18}px;right:${b.right}px`}>
            {PEAK_MODES.map(([m, name]) => <button key={m} class="it" role="menuitemradio" aria-checked={peakMode.value === m} onClick={() => { setPeakMode(m); setOpen(-1); }}><span class="ck">{peakMode.value === m ? '✓' : ''}</span><span>{name}</span></button>)}
          </div>}
          {b.cards.map((c, k) => <button key={k} class="peakwin" style={`left:${c.x}px;top:${c.y}px;width:${c.w}px;height:${c.h}px`} title="Go to this peak" aria-label="Go to this peak" onClick={() => { const now = peakBars(cv)[i]?.cards[k] ?? c; onWindow(now.t0, now.t1); }} />)}
        </div>
      ))}
    </div>
  );
}
