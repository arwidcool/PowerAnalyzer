// Marks on the plot for the pulses (screen 59) and the limit lines of the checks (screen 61). Positions come from the
// pane geometry of the last draw.
import { winOf, nextFrame, cancelFrame } from '@/state/popout';
import { useEffect, useRef, useState } from 'preact/hooks';
import { analysis, checks, pulsesUsed } from '@/state/analysis';
import { dock } from '@/state/view';
import { paneGeo, L as PL, R as PR } from './plot';
import { colorOf } from './Budget';
import type { Pulse } from '@/state/pulses';
import { limitText } from './Checks';

/** The pulse marks on one strip: an hour of pulses is thousands, too many for an element each. */
function Marks({ list, left, top, width, t0, t1 }: { list: Pulse[]; left: number; top: number; width: number; t0: number; t1: number }) {
  const ref = useRef<HTMLCanvasElement>(null);
  useEffect(() => {
    const cv = ref.current; if (!cv) return;
    const k = winOf(cv).devicePixelRatio || 1;
    cv.width = Math.round(width * k); cv.height = Math.round(5 * k);
    const c = cv.getContext('2d')!; c.setTransform(k, 0, 0, k, 0, 0);
    for (const p of list) {
      const a = (p.t0 - t0) / (t1 - t0) * width - 1, w = Math.max(4, (p.t1 - p.t0) / (t1 - t0) * width);
      c.fillStyle = colorOf(p.group); c.fillRect(Math.max(0, a), 0, w, 5);
    }
  });
  return <canvas ref={ref} class="pmarks" style={`left:${left}px;top:${top}px;width:${width}px`}></canvas>;
}

/** Levels the plot must reach so a check line can be drawn: peak current and lowest voltage, with the Checks tab open. */
export function checkLevels(): { a: number[]; v: number[] } {
  const on = dock.value === 'Checks' ? checks.value : [];
  return { a: on.filter(c => c.kind === 'peak').map(c => c.limit), v: on.filter(c => c.kind === 'vmin').map(c => c.limit) };
}

export function PlotMarks({ cv, tab, t0, t1 }: { cv: HTMLCanvasElement | null; tab: number; t0: number; t1: number }) {
  const [, redraw] = useState(0);
  // the pane geometry is of the last draw: render once more after the plot has drawn what changed
  useEffect(() => { const id = nextFrame(() => redraw(n => n + 1)); return () => cancelFrame(id); },
    [cv, tab, t0, t1, dock.value, checks.value, analysis.value, cv?.clientWidth, cv?.clientHeight]);
  if (!cv || !(t1 > t0)) return null;
  const geo = paneGeo(cv), pw = cv.clientWidth - PL - PR;
  if (!(pw > 10)) return null;
  const amps = geo.find(g => g.label === 'CURRENT'), volts = geo.find(g => g.label === 'VOLTAGE');
  const a = analysis.value;
  const marks = pulsesUsed.value && dock.value !== 'Checks' && a && a.tab === tab && amps
    ? a.found.pulses.filter(p => p.group >= 0 && p.t1 >= t0 && p.t0 <= t1) : [];
  const lines = dock.value === 'Checks' ? checks.value.flatMap(c => {
    const g = c.kind === 'peak' ? amps : c.kind === 'vmin' ? volts : undefined;
    if (!g) return [];
    const y = g.yv(c.limit);
    return y >= g.top - 0.5 && y <= g.top + g.ph + 0.5 ? [{ c, y }] : [];
  }) : [];
  if (!marks.length && !lines.length) return null;
  return (
    <div class="plotmarks">
      {marks.length > 0 && <Marks list={marks} left={PL} top={amps!.top + 1} width={pw} t0={t0} t1={t1} />}
      {lines.map(({ c, y }) => <div key={c.id} class={`cline ${c.kind === 'vmin' ? 'min' : ''}`} style={`top:${Math.round(y) - 1}px;left:${PL}px;width:${pw}px`}><span>{limitText(c)}</span></div>)}
    </div>
  );
}
