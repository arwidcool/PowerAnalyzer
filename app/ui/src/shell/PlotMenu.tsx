// Right-click menu of the live plot and of a recording: follow, hold, fit, log, zoom out, copy the column's values, save the plot as PNG
// and the shown window as CSV. Rows are commands, so the menu looks and works like the menu bar.
import { winOf } from '@/state/popout';
import { useLayoutEffect, useRef } from 'preact/hooks';
import { copyText } from '@/state/clip';
import { openMenu, showToast } from '@/state/ui';
import { hold, logI, win, clampWin } from '@/state/view';
import { saveBytes, textWriter } from '@/link/desktop';
import type { windowCols } from '@/state/stream';
import { MenuItems } from './MenuBar';
import type { Command } from './commands';
import { L, R, staticImage, css, paneGeo } from './plot';
import { sels, mainSel, selAt, tabName } from '@/state/sel';
import { selCmds } from './SelTool';
import { allFit, toggleFit } from '@/state/yscale';
import { refList, refVar } from '@/state/refs';
import { csvTime, stamp, timeText } from '@/state/clock';
import { when } from '@/state/clocktext';
import { addMark, marksOf } from '@/state/marks';
import { markCells } from '@/state/markmath';
import { paintMarks } from './MarkLayer';
import { KIND_NAME } from '@/state/gapkind';
import { tabs, setView } from '@/state/capture';
import { zoomBy } from './plotNav';
import { liveAvg, liveRate } from '@/state/stream';
import { ofRate } from '@/state/drawn';
import { Avg } from '@/engine/types';

/** Asked at the click: the live plot fills the same columns again. */
type View = () => { t0: number; t1: number; w: ReturnType<typeof windowCols> } | null;

/** The selection bands and their names, as the plot shows them (they are not part of the canvas). */
function bands(g: CanvasRenderingContext2D, cv: HTMLCanvasElement, tab: number, t0: number, t1: number, dy: number) {
  const geo = paneGeo(cv); if (!geo.length || !(t1 > t0)) return;
  const pw = cv.clientWidth - L - R, main = mainSel.peek();
  const list = [...sels.peek().filter(s => s.tab === tab), ...(main?.tab === tab ? [{ name: '', color: '', t0: main.t0, t1: main.t1 }] : [])];
  const top = dy + geo[0].top, h = geo[geo.length - 1].top + geo[geo.length - 1].ph - geo[0].top;
  g.font = '700 11px Barlow, sans-serif'; g.textBaseline = 'middle';
  list.forEach((s, i) => {
    if (s.t1 <= t0 || s.t0 >= t1) return;
    const x = (t: number) => L + Math.min(1, Math.max(0, (t - t0) / (t1 - t0))) * pw;
    const a = x(s.t0), w = Math.max(1, x(s.t1) - a), c = s.color && !s.color.startsWith('var') ? s.color : css('--accent');
    g.globalAlpha = 0.16; g.fillStyle = c; g.fillRect(a, top, w, h); g.globalAlpha = 1;
    g.fillStyle = c; g.fillRect(a, top, 1, h); g.fillRect(a + w - 1, top, 1, h);
    if (!s.name) return;
    const tw = g.measureText(s.name).width, ty = top + 3 + (i % 3) * 16;
    g.fillRect(a, ty, tw + 12, 15); g.fillStyle = '#111'; g.fillText(s.name, a + 6, ty + 8);
  });
}

/** Keeps a menu inside its window and gives it the focus. */
function usePlaced(x: number, y: number) {
  const ref = useRef<HTMLDivElement>(null);
  useLayoutEffect(() => {
    const d = ref.current; if (!d) return;
    const r = d.getBoundingClientRect();
    if (r.right > winOf(d).innerWidth - 8) d.style.left = `${Math.max(8, x - r.width)}px`;
    if (r.bottom > winOf(d).innerHeight - 8) d.style.top = `${Math.max(8, y - r.height)}px`;
    d.querySelector<HTMLButtonElement>('button:not(:disabled)')?.focus();
  }, []);
  return ref;
}

/** `tab`: 0 the live plot, else a recording. `cursor` sets cursor A or B. */
export function PlotMenu({ x, y, px, canvas, view: at, tab = 0, cursor }: { x: number; y: number; px: number; canvas: HTMLCanvasElement | null; view: View; tab?: number; cursor: (side: 0 | 1, t: number) => void }) {
  const cap = tabs.peek().find(t => t.id === tab)?.cap;
  const ref = usePlaced(x, y);
  const view = at();
  const tw = view && canvas ? (view.t1 - view.t0) / Math.max(1, canvas.clientWidth - L - R) : 0, hit = view ? selAt(tab, view.t0 + (px - L) * tw, 5 * tw) : null;
  const col = view && canvas ? Math.floor(px - L) : -1;
  /** The plot is of means: said in the text and the file. */
  const means = () => ofRate(liveRate.peek(), liveAvg.peek()) && liveAvg.peek() === Avg.Mean;
  const copy = () => {
    const view = at(); if (!view || col < 0) return;
    const { w } = view, real = !means(), f = (c: { mn: Float64Array; mx: Float64Array }, u: string) => (c.mn[col] === c.mn[col] ? `${c.mn[col]} to ${c.mx[col]} ${u}` : w.gaps[col] ? KIND_NAME[w.gaps[col]] : 'No data');
    const t = view.t0 + (px - L) / Math.max(1, (canvas!.clientWidth - L - R)) * (view.t1 - view.t0);
    void copyText(`t ${timeText(tab, t, x => `${x.toFixed(6)} s`, tw)}\tI ${f(w.amps, 'A')}\tV ${f(w.volts, 'V')}\tP ${f(w.watts, 'W')}${real ? '' : '\tmeans'}`).then(ok => ok && showToast('Values copied.', 1500, { kind: 'ok' }));
  };
  const png = () => {
    if (!canvas) return;
    // the plot as drawn, without the crosshair and card under the pointer, under a legend strip (gap 7)
    const img = staticImage(canvas) ?? canvas, k = img.width / Math.max(1, canvas.clientWidth), sh = Math.round(26 * k);
    const out = document.createElement('canvas'); out.width = img.width; out.height = img.height + sh;
    const g = out.getContext('2d')!;
    g.fillStyle = css('--scope-bg'); g.fillRect(0, 0, out.width, out.height);
    g.drawImage(img, 0, sh);
    g.setTransform(k, 0, 0, k, 0, 0);
    if (view) { bands(g, canvas, tab, view.t0, view.t1, sh / k); paintMarks(g, canvas, tab, view.t0, view.t1, sh / k); }
    g.font = '600 12px Barlow, sans-serif'; g.textBaseline = 'middle';
    let x = L;
    const items: [string, string][] = [['--tr2', 'Current'], ['--tr1', 'Voltage'], ['--tr3', 'Power'], ...refList.value.filter(r => r.on && r.tab !== tab).map(r => [refVar(r), tabName(r.tab)] as [string, string])];
    for (const [c, n] of items) { g.fillStyle = css(c); g.fillRect(x, 12, 14, 2); g.fillStyle = css('--text'); g.fillText(n, x + 20, 13); x += 20 + g.measureText(n).width + 18; }
    if (view) { g.fillStyle = css('--muted'); g.fillText(`${(view.t1 - view.t0).toPrecision(4)} s shown, saved ${when(Date.now())}`, x + 8, 13); }
    out.toBlob(async b => {
      if (!b) { showToast('Plot image failed.', 4000, { kind: 'error' }); return; }
      try { const n = await saveBytes(new Uint8Array(await b.arrayBuffer()), `${cap ? cap.name : 'plot'}-${stamp()}.png`, { name: 'PNG image', ext: 'png' }); if (n) showToast(`Saved ${n.split(/[\\/]/).pop()}.`, 2500, { kind: 'ok' }); }
      catch (e) { showToast(`Plot not saved: ${(e as Error).message}`, 5000, { kind: 'error' }); }
    }, 'image/png');
  };
  const csv = async () => {
    const view = at(); if (!view) return;
    const { w } = view, real = !means(), mm = real ? '' : ' mean', n = w.amps.mn.length, dt = (view.t1 - view.t0) / n;
    try {
      const tc = csvTime(tab, view.t0), ml = marksOf(tab).filter(m => m.t >= view.t0 && m.t < view.t1), mc = ml.length ? markCells(ml) : null;
      const out = await textWriter(`${cap ? cap.name : 'live'}-${stamp()}.csv`, `${tc.head === 'Time s' ? 'Column start s' : 'Column start'},Current${mm} min A,Current${mm} max A,Voltage${mm} min V,Voltage${mm} max V,Power${mm} min W,Power${mm} max W,Range,Gap${mc ? ',Mark' : ''}\n`);
      if (!out) return;
      let s = '';
      const v = (x: number) => (x === x ? x.toPrecision(7) : '');
      for (let c = 0; c < n; c++) s += `${tc.cell(view.t0 + c * dt)},${v(w.amps.mn[c])},${v(w.amps.mx[c])},${v(w.volts.mn[c])},${v(w.volts.mx[c])},${v(w.watts.mn[c])},${v(w.watts.mx[c])},${w.range[c] < 0 ? '' : w.range[c]},${w.gaps[c]}${mc ? ',' + mc.upTo(view.t0 + (c + 1) * dt) : ''}\n`;
      await out.append(s);
      const where = await out.end();
      showToast(`Saved ${n} columns${where ? ` to ${where.split(/[\\/]/).pop()}` : ''}.`, 3000, { kind: 'ok' });
    } catch (e) { showToast(`CSV not saved: ${(e as Error).message}`, 5000, { kind: 'error' }); }
  };
  const c = (id: string, label: string, group: number, run: () => void, extra: Partial<Command> = {}): Command => ({ id: 'plot.' + id, label, group, run, menuPath: 'Plot/' + label, ...extra });
  const cmds: Command[] = [
    ...(hit === null ? [] : selCmds(hit)),
    ...(cap ? [c('whole', 'Whole recording', 0, () => setView(tab, [cap.t0, cap.t1])), c('zoomOut', 'Zoom out', 0, () => zoomBy(2))]
      : [c('follow', 'Live', 0, () => { hold.value = false; }, { checked: () => !hold.value }),
        c('hold', 'Pause', 0, () => { hold.value = true; }, { checked: () => hold.value }),
        c('zoomOut', 'Zoom out', 0, () => { win.value = clampWin(win.value * 2); })]),
    c('fitY', 'Fit Y', 1, toggleFit, { checked: () => allFit.value }),
    c('logI', 'Log current', 1, () => { logI.value = !logI.value; }, { checked: () => logI.value }),
    c('mark', 'Add mark', 2, () => { if (view) addMark(tab, view.t0 + (px - L) * tw); }, { enabled: () => !!view }),
    c('curA', 'Cursor A here', 2, () => { if (view) cursor(0, view.t0 + (px - L) * tw); }, { enabled: () => !!view }),
    c('curB', 'Cursor B here', 2, () => { if (view) cursor(1, view.t0 + (px - L) * tw); }, { enabled: () => !!view }),
    c('copy', 'Copy values here', 2, copy, { enabled: () => col >= 0 }),
    c('png', 'Save plot as PNG', 2, png, { enabled: () => !!canvas }),
    c('csv', 'Save shown as CSV', 2, () => void csv(), { enabled: () => !!view }),
  ];
  return (
    <div ref={ref} class="drop ctxmenu" role="menu" aria-label="Plot" style={`position:fixed;left:${x}px;top:${y}px;z-index:60`}>
      <MenuItems cmds={cmds} onDone={() => { openMenu.value = null; }} />
    </div>
  );
}
