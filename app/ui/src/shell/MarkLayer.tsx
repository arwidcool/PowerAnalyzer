// Marks over a plot: a line and its text. Double-click the text to edit it.
import { marks, markEdit, removeMark, renameMark, marksOf, type Mark } from '@/state/marks';
import { pointerAt } from '@/state/pointer';
import { tagRows } from '@/state/markmath';
import { L as PL, R as PR, paneGeo } from './plot';
import { css } from './plot';

const focusIn = (e: HTMLInputElement | null) => { if (e && e.ownerDocument.activeElement !== e && !e.dataset.on) { e.dataset.on = '1'; e.focus(); e.select(); } };
/** The text of a mark, or its field while it is edited. */
export function MarkText({ m, at }: { m: Mark; at: 'plot' | 'list' }) {
  const e = markEdit.value;
  if (!e || e.id !== m.id || e.at !== at) return <b>{m.text}</b>;
  const end = (el: HTMLInputElement, keep: boolean) => { if (markEdit.peek() !== e) return; markEdit.value = null; if (keep) renameMark(m.id, el.value); };
  return <input class="rn" ref={focusIn} defaultValue={m.text} aria-label="Mark text" maxLength={80} onPointerDown={x => x.stopPropagation()} onClick={x => x.stopPropagation()} onBlur={x => end(x.currentTarget, true)}
    onKeyDown={x => { if (x.key === 'Enter') x.currentTarget.blur(); if (x.key === 'Escape') { x.preventDefault(); x.stopPropagation(); end(x.currentTarget, false); } }} />;
}

const ROWS = 3;
const place = (cv: HTMLCanvasElement, tab: number, t0: number, t1: number) => {
  const geo = paneGeo(cv), pw = cv.clientWidth - PL - PR, list = marksOf(tab).filter(m => m.t >= t0 && m.t <= t1);
  const x = list.map(m => PL + (m.t - t0) / (t1 - t0) * pw), rows = tagRows(x, list.map(m => m.text.length * 6.5 + 36), ROWS);
  return { top: geo[0]?.top ?? 0, bot: geo.length ? geo[geo.length - 1].top + geo[geo.length - 1].ph : cv.clientHeight, list: list.map((m, i) => ({ m, x: x[i], y: 26 + rows[i] * 23, left: x[i] > PL + pw - 60 })) };
};

/** The time pointed at in the logic lines. */
function LinesAt({ cv, tab }: { cv: HTMLCanvasElement | null; tab: number }) {
  const p = pointerAt.value; if (!cv || !p?.lines || p.tab !== tab) return null;
  return <div class="linesat" style={`left:${PL + p.f * (cv.clientWidth - PL - PR)}px`}></div>;
}
export const MarkLayer = (p: Parameters<typeof Marks>[0]) => <><LinesAt cv={p.cv} tab={p.tab} /><Marks {...p} /></>;
function Marks({ cv, tab, t0, t1 }: { cv: HTMLCanvasElement | null; tab: number; t0: number; t1: number }) {
  if (!cv || !(t1 > t0) || !marks.value.some(m => m.tab === tab)) return null;
  const { top, bot, list } = place(cv, tab, t0, t1);
  return (
    <div class="selayer marklayer">
      {list.map(({ m, x, y, left }) => (
        <div key={m.id} class="logmark mk" style={`left:${x}px;top:${top}px;height:${bot - top}px;bottom:auto`}>
          <span class="seltag" style={`top:${y}px;${left ? 'left:auto;right:4px' : ''}`} onPointerDown={e => e.stopPropagation()} onDblClick={e => { e.stopPropagation(); markEdit.value = { id: m.id, at: 'plot' }; }}>
            <MarkText m={m} at="plot" /><span class="x" title="Delete" onClick={e => { e.stopPropagation(); removeMark(m.id); }}>x</span></span>
        </div>))}
    </div>
  );
}

/** The marks on a saved picture of the plot, which holds only the canvas. */
export function paintMarks(g: CanvasRenderingContext2D, cv: HTMLCanvasElement, tab: number, t0: number, t1: number, dy: number) {
  const { top, bot, list } = place(cv, tab, t0, t1), c = css('--text'), on = css('--scope-bg');
  g.save(); g.font = '700 11px Barlow, sans-serif'; g.textBaseline = 'middle'; g.textAlign = 'left';
  for (const { m, x, y, left } of list) {
    const w = g.measureText(m.text).width + 12, a = left ? x - 4 - w : x + 4;
    g.strokeStyle = c; g.lineWidth = 1; g.setLineDash([3, 3]); g.beginPath(); g.moveTo(Math.round(x) + 0.5, dy + top); g.lineTo(Math.round(x) + 0.5, dy + bot); g.stroke(); g.setLineDash([]);
    g.fillStyle = c; g.fillRect(a, dy + top + y, w, 18); g.fillStyle = on; g.fillText(m.text, a + 6, dy + top + y + 9.5);
  }
  g.restore();
}
