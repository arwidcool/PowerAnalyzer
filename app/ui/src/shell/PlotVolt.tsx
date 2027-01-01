// Drag the voltage line on the live plot (mockup screen 64). The voltage track shows 0 to 15 V while dragging; the
// value waits for Set.
import { useState } from 'preact/hooks';
import { frameTick, readout, link } from '@/state/stream';
import { unit, battery, seqLive, V_MAX, locked } from '@/state/unit';
import { proposal, setWin } from '@/state/volt';
import { paneGeo, L, R } from './plot';
import { Confirm } from './VoltBar';

export function PlotVolt({ cv }: { cv: HTMLCanvasElement | null }) {
  frameTick.value; // the panes move with the layout and the y range
  const [drag, setDrag] = useState<number | null>(null);
  const [at, setAt] = useState<{ top: number; ph: number; w: number } | null>(null);
  const u = unit.value, p = proposal.value?.at === 'plot' ? proposal.value : null;
  if (!cv || locked.value || u.setV === null || battery.value?.state || seqLive.value?.on) return null;
  const pane = paneGeo(cv).find(g => g.label.toUpperCase().startsWith('VOLTAGE'));
  if (!pane) return null;
  const w = cv.clientWidth - L - R;
  const value = drag ?? p?.v ?? null;
  const geo = (value !== null && at) || { top: pane.top, ph: pane.ph, w };
  const y = (v: number) => geo.top + 8 + (geo.ph - 16) * (1 - v / V_MAX);
  const volts = readout.value.volts;
  const line = pane.yv(isFinite(volts) && u.output ? volts : u.setV);
  const grab = Math.min(pane.top + pane.ph - 5, Math.max(pane.top + 5, line));
  return (
    <>
      {value === null && <div class="plotgrab" title="Drag to set the voltage" style={`left:${L}px;width:${w}px;top:${grab - 5}px`}
        onPointerDown={e => {
          if (e.button) return;
          e.stopPropagation(); e.preventDefault(); setWin.value = null;
          ((e.currentTarget as HTMLElement).ownerDocument.activeElement as HTMLElement | null)?.blur?.(); // Enter is for this voltage now
          const from = e.clientY, box = { top: pane.top, ph: pane.ph, w };
          setAt(box);
          const move = (ev: PointerEvent) => setDrag(toVbox(ev, box));
          const toVbox = (ev: PointerEvent, b: { top: number; ph: number }) => Math.round(Math.min(1, Math.max(0, 1 - (ev.clientY - cv.getBoundingClientRect().top - b.top - 8) / (b.ph - 16))) * V_MAX * 100) / 100;
          const up = (ev: PointerEvent) => {
            removeEventListener('pointermove', move); removeEventListener('pointerup', up);
            const v = toVbox(ev, box); setDrag(null);
            if (Math.abs(ev.clientY - from) < 3) { setAt(null); return; }
            proposal.value = { k: 'V', v, at: 'plot' };
          };
          addEventListener('pointermove', move); addEventListener('pointerup', up);
        }} />}
      {value !== null && (
        <div class="plotdrag" style={`top:${geo.top}px;height:${geo.ph}px;width:${geo.w + L + R}px`} onPointerDown={e => e.stopPropagation()} onDblClick={e => e.stopPropagation()}>
          <svg width={geo.w + L + R} height={geo.ph}>
            {[0, 5, 10, 15].map(q => <g key={q}><line class="g" x1={L} x2={L + geo.w} y1={y(q) - geo.top} y2={y(q) - geo.top} /><text x={L - 6} y={y(q) - geo.top + 4} text-anchor="end">{q} V</text></g>)}
            <line class="now" x1={L} x2={L + geo.w} y1={y(u.setV) - geo.top} y2={y(u.setV) - geo.top} />
            <line class="new" x1={L} x2={L + geo.w} y1={y(value) - geo.top} y2={y(value) - geo.top} />
          </svg>
          {p ? <Confirm k="V" v={p.v} style={`right:16px;top:${Math.min(geo.ph - 36, Math.max(0, y(p.v) - geo.top - 17))}px`} />
            : <div class="vconfirm" style={`right:16px;top:${Math.min(geo.ph - 36, Math.max(0, y(value) - geo.top - 17))}px`}><span class="arr">↕</span><b>{value.toFixed(4)} V</b></div>}
        </div>
      )}
    </>
  );
}
