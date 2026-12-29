// Canvas plotting, drawn the way BetterSPICE's WaveView draws (ui/src/panels/analysis/WaveView.tsx): Barlow 500 10 px
// labels in --muted, a 1 px --rule grid inside each pane, a pane header above each pane, ticks at round values of the
// time as shown, labels with one prefix per axis and the decimals the step needs, traces as one filled min/max band
// per pixel column (min height 1.5 px), a dashed crosshair with a value card under the pointer.
// Every series is a per-column min/max; a line joins samples further apart than a pixel. Over a
// gap the stream marked (samples lost, or a time the unit has no current for) the join is thin and dashed, so the
// drawing never breaks and the join never looks measured (owner 12-22). The mark at the top stays: lost, skipped or not measured (state/gapkind.ts).
import { fadeAt, strength, topShare } from '@/state/plotmath';
import { clearOf, cutPeaks, peakDigits, peakLine, PeakMemory } from '@/state/peakmath';
import { drawLabels, drawWindows, noteBars, windowsHeight, type PeakBar, type PeakPane } from './peakdraw';
import { rangeRuns } from '@/state/rangeruns';
import { winOf } from '@/state/popout';
import { GlTraces } from './gltrace';
import { signal } from '@preact/signals';
import { useEffect, useState } from 'preact/hooks';
import { PREFIX, tickLabels, axisLabels, placeLabels, logTicks, type AxisText } from './axisLabels';
import { I_DIV } from '@/state/ymath';
import { KIND_NAME, LOST, NO_CURRENT } from '@/state/gapkind';
import { OWN_NAME, type Own } from '@/state/ownspan';
import { relayRoom, relayText, type Relays } from '@/state/relays';
import { clockDigits, clockText, clockTicks } from '@/state/clocktext';

export const css = (n: string) => getComputedStyle(document.documentElement).getPropertyValue(n).trim();

/** Bumped when the web fonts finish loading: a canvas drawn before that used a fallback font and is drawn again. */
export const fontTick = signal(0);
if (typeof document !== 'undefined' && document.fonts) {
  void document.fonts.ready.then(() => fontTick.value++);
  document.fonts.addEventListener?.('loadingdone', () => fontTick.value++);
}
const FONT = '500 10px Barlow, sans-serif', FONT_B = '600 10px Barlow, sans-serif';

/** The CSS size of a canvas and the screen scale, as state: a resize or a move to another screen draws it again at once
 *  (a canvas left at its old size is stretched like a picture). */
export function useCanvasSize(ref: { current: HTMLCanvasElement | null }) {
  const [s, setS] = useState({ w: 0, h: 0, k: 1 });
  useEffect(() => {
    const cv = ref.current; if (!cv) return;
    const W = winOf(cv);
    const read = () => setS(o => {
      const n = { w: cv.clientWidth, h: cv.clientHeight, k: W.devicePixelRatio || 1 };
      return n.w === o.w && n.h === o.h && n.k === o.k ? o : n;
    });
    const ro = new W.ResizeObserver(read); ro.observe(cv); read();
    let mq: MediaQueryList | null = null;
    const watchScale = () => { mq?.removeEventListener('change', onScale); mq = W.matchMedia(`(resolution: ${W.devicePixelRatio}dppx)`); mq.addEventListener('change', onScale); };
    const onScale = () => { read(); watchScale(); };
    watchScale();
    return () => { ro.disconnect(); mq?.removeEventListener('change', onScale); };
  }, [ref.current]);
  return s;
}

/** Per-column data of one series: min and max per pixel column, NaN where the column has no valid point. */
/** `av`: the mean of each column's samples, for how strong its parts are drawn. */
export interface Cols { mn: Float64Array; mx: Float64Array; av?: Float64Array }

/** `overlay`: another recording's trace, a dashed line through each column's min and max, no fill. `gaps`: its own. */
export interface Series { c: string; cols: Cols; w?: number; dash?: number[]; name?: string; overlay?: boolean; gaps?: Uint8Array }
export interface Pane {
  unit: string; log?: boolean; min: number; max: number; h?: number; ticks?: number[];
  fmt?: (v: number) => string; series: Series[]; label?: string;
  /** Fixed limits: a trace outside them is marked at the edge. */
  edge?: boolean;
  /** Values or windows for the peaks past the scale, from the samples of the picked rate. */
  peaks?: PeakPane;
}
export interface PlotOpts {
  t0: number; t1: number; panes: Pane[];
  /** Shown time = t - xoff (live: the newest sample is 0; review: from the start or the trigger). */
  xoff?: number;
  /** PC time of t0, ms: the axis and the card show time of day (state/clock.ts). */
  wall0?: number;
  /** false: no time axis labels (the overview strip). */
  xlabels?: boolean;
  /** Highest current range per column (0 LOW, 1 MID, 2 HIGH, -1 none); draws the RANGE strip. */
  range?: Int8Array;
  /** Height of the RANGE strip, px. Default 12. */
  rangeH?: number;
  /** The strip of the logic port under the range: its height, the names of its rows, and what draws it. */
  bus?: { h: number; names: string[]; draw: (g: CanvasRenderingContext2D, x: number, y: number, w: number) => void };
  /** Range of the last row before `t0`, -1 none, and the length of a row, seconds. */
  rangeAt?: [number, number];
  /** Gap marks per column (1 = a gap in the column). */
  gaps?: Uint8Array;
  /** Times with only the unit's own capacitor on the output. */
  own?: Own;
  /** Switchings of the relays. */
  relays?: Relays; relaysOff?: boolean;
  /** They are switched off: the legend still names them, to switch them on. */
  ownOff?: boolean;
  now?: string | null;
  /** Cursor times A and B (review). */
  cursors?: [number | null, number | null];
  /** Shaded span (overview: the part shown in the main plot). */
  sel?: [number, number];
  /** Pointer x in CSS px over the plot: crosshair, dots and the value card. */
  hover?: number | null;
  /** Pointer y: the row of the pane under it is the hot row of the card. */
  hoverY?: number | null;
  /** Least height of a pane body in px (track heights): a pane never gets less. Default 12. */
  minPane?: number;
}

/** What the HTML hover card shows (renderTip): the time and each trace's min to max in the pointer's column. */
export interface HoverInfo { x: number; y: number; flip: boolean; time: string; rows: { c: string; name: string; v: string; hot: boolean }[] }

/** Plot area inside the canvas. */
export const L = 64, R = 14, T = 4, B = 22;
const HEAD = 16, GAP = 6;
/** Time at pixel x of a plot drawn from t0 to t1 on a canvas `w` wide. */
export const timeAt = (px: number, w: number, t0: number, t1: number) => t0 + (px - L) / (w - L - R) * (t1 - t0);

export function prep(cv: HTMLCanvasElement): [CanvasRenderingContext2D, number, number] {
  const w = cv.clientWidth, h = cv.clientHeight, k = winOf(cv).devicePixelRatio || 1;
  if (cv.width !== Math.round(w * k) || cv.height !== Math.round(h * k)) { cv.width = Math.round(w * k); cv.height = Math.round(h * k); }
  const g = cv.getContext('2d')!; g.setTransform(k, 0, 0, k, 0, 0); return [g, w, h];
}

/** Range of a log current pane from the columns: whole decades from the lowest value (1 nA at the lowest) up to the
 *  highest (10 A at the highest). Zero and negative readings cannot be drawn on a log axis: `hidden` says some exist. */
export function logRange(c: Cols): { min: number; max: number; hidden: boolean } {
  let lo = Infinity, hi = 0, hidden = false;
  for (let i = 0; i < c.mn.length; i++) {
    const a = c.mn[i], b = c.mx[i];
    if (!(a === a)) continue;
    if (a <= 0) hidden = true; else if (a < lo) lo = a;
    if (b > hi) hi = b;
  }
  const min = Math.max(I_DIV, Math.min(1e-6, Math.pow(10, Math.floor(Math.log10(isFinite(lo) ? lo : 1e-6)))));
  return { min, max: hi > 3 ? 10 : hi > 0.3 ? 3 : 0.3, hidden };
}

/** Pixels of a plot that are not track bodies: top and bottom margin, a header and gap per pane, the range strip. */
export function plotFixed(panes: number, withRange: boolean, xlabels = true, rangeH = 12, busH = 0): number {
  return T + (xlabels ? B : 2) + HEAD * panes + GAP * Math.max(0, panes - 1) + (withRange ? rangeH + GAP : 0) + (busH ? busH + GAP : 0);
}

/** Y of the middle of each gap between neighbouring panes (the lines to drag), for panes `ppw` px per weight tall. */
export function gapYs(ws: number[], ppw: number): number[] {
  const out: number[] = []; let y = T;
  ws.forEach((w, i) => { const bottom = y + HEAD + w * ppw; if (i < ws.length - 1) out.push(bottom + GAP / 2); y = bottom + GAP; });
  return out;
}

/** Top and height of each pane's body, as gapYs. */
export function paneTops(ws: number[], ppw: number): [number, number][] {
  let y = T; return ws.map(w => { const top = y + HEAD, h = w * ppw; y = top + h + GAP; return [top, h]; });
}

/** Number of columns the plot area has on this canvas: one for each pixel of the screen, not of the page. With the browser at
 *  90 % a column of the page was 0.9 pixels: moved on by a frame it covered others, and noise shimmered. */
export const columns = (cv: HTMLCanvasElement) => Math.max(1, Math.floor((cv.clientWidth - L - R) * (winOf(cv).devicePixelRatio || 1) + 1e-6));
/** Width of a column of the canvas drawn now, in px of the page, and where column `c` starts. */
let cw = 1;
const X = (c: number) => L + c * cw;

export function niceTicks(a: number, b: number, n: number, min = 0): number[] {
  const span = b - a; if (!(span > 0)) return [a];
  const raw = Math.max(min, span / Math.max(1, n)), m = Math.pow(10, Math.floor(Math.log10(raw)));
  const st = [1, 2, 2.5, 5, 10].map(x => x * m).find(x => x >= raw * (1 - 1e-9)) || 10 * m;
  const out: number[] = []; for (let v = Math.ceil(a / st - 1e-9) * st; v <= b + st * 1e-9; v += st) out.push(+v.toPrecision(12)); return out;
}

export { tickLabels };
/** One value for the hover card, with the digits a reading has. */
export function valueLabel(v: number, unit: string, digits = 5): string {
  if (!isFinite(v)) return '-';
  const a = Math.abs(v), [m, p] = a === 0 ? [1, ''] : PREFIX.find(([m]) => a >= m * 0.9995) ?? PREFIX[PREFIX.length - 1];
  const x = v / m, d = Math.max(0, digits - String(Math.floor(Math.abs(x))).length);
  return `${x.toFixed(d).replace(/^-/, '−')} ${p}${unit}`;
}

interface Geo { p: Pane; top: number; ph: number; yv: (v: number) => number }

/** The static layer of a plot (grid, labels, traces, range strip, gap marks, cursors) kept per canvas as a picture, so a
 *  pointer move only copies it and draws the crosshair and the card (BetterSPICE WaveView baseCv). `key` names what
 *  was drawn: the caller builds it from everything the static layer depends on. */
interface Static { key: string; o: PlotOpts; geo: Geo[]; img: HTMLCanvasElement; pw: number; ph: number; top: number; bot: number }
const statics = new WeakMap<HTMLCanvasElement, Static>();

/** True when the static layer for `key` is ready at the canvas's present size: the caller may then call hoverPlot and
 *  skip building the columns again. */
export function plotCached(cv: HTMLCanvasElement, key: string): boolean {
  const s = statics.get(cv), k = winOf(cv).devicePixelRatio || 1;
  return !!s && s.key === key && s.pw === Math.round(cv.clientWidth * k) && s.ph === Math.round(cv.clientHeight * k);
}
/** The cached static layer again with the pointer's crosshair and card on top. */
export function hoverPlot(cv: HTMLCanvasElement, hover: number | null | undefined, hoverY: number | null | undefined): HoverInfo | null {
  const s = statics.get(cv); if (!s) return null;
  const [g, W] = prep(cv);
  g.save(); g.setTransform(1, 0, 0, 1, 0, 0); g.drawImage(s.img, 0, 0); g.restore();
  const o = { ...s.o, hover, hoverY }; cw = 1 / (winOf(cv).devicePixelRatio || 1);
  if (hover != null && hover >= L && hover < W - R) return hoverCard(g, o, s.geo, W, s.top, s.bot);
  return null;
}
/** Top and height of each pane of the last draw, in CSS px of the canvas (for overlays such as selection tags). */
export function paneGeo(cv: HTMLCanvasElement): { top: number; ph: number; label: string; min: number; max: number; yv: (v: number) => number }[] {
  return statics.get(cv)?.geo.map(g => ({ top: g.top, ph: g.ph, label: g.p.label ?? '', min: g.p.min, max: g.p.max, yv: g.yv })) ?? [];
}
/** The static layer as drawn, without the crosshair: what Save plot as PNG writes. */
export function staticImage(cv: HTMLCanvasElement): HTMLCanvasElement | null { return statics.get(cv)?.img ?? null; }

const RANGE_NAMES = ['LOW', 'MID', 'HIGH'], RANGE_VARS = ['--range-low', '--range-mid', '--range-high'];
/** A pause of the unit's converter up to this long, s, stays in the range before it. */
const BRIDGE_S = 0.005;
const memories = new WeakMap<HTMLCanvasElement, Map<string, PeakMemory>>();
function memoryOf(cv: HTMLCanvasElement, unit: string): PeakMemory {
  let m = memories.get(cv); if (!m) memories.set(cv, m = new Map());
  let k = m.get(unit); if (!k) m.set(unit, k = new PeakMemory());
  return k;
}

/** The filled traces go to the graphics card where the page has one (gltrace.ts), else onto the canvas as paths. */
const card = new GlTraces();
export function drawPlot(cv: HTMLCanvasElement, o: PlotOpts, key?: string): HoverInfo | null {
  const [g, W, H] = prep(cv);
  if (W < 2 || H < 2) return null;
  const heads = o.panes.some(p => p.label);
  const head = heads ? HEAD : 0;
  const tot = o.panes.reduce((s, p) => s + (p.h || 1), 0);
  const strip = o.range ? o.rangeH ?? 12 : 0;
  const bottom = o.xlabels === false ? 2 : B;
  const avail = H - T - bottom - head * o.panes.length - GAP * (o.panes.length - 1) - (strip ? strip + GAP : 0) - (o.bus ? o.bus.h + GAP : 0);
  const rule = css('--rule'), muted = css('--muted'), text = css('--text'), bg = css('--scope-bg');
  const cols = columns(cv), pw = W - L - R; cw = 1 / (winOf(cv).devicePixelRatio || 1);
  g.fillStyle = bg; g.fillRect(0, 0, W, H);
  g.font = FONT; g.textBaseline = 'middle';
  const x = (t: number) => L + (t - o.t0) / (o.t1 - o.t0) * pw;
  const off = o.xoff ?? 0;
  // time ticks: round values of the time as shown, one per ~110 px
  const ck = o.wall0 === undefined ? null : clockTicks(o.t0, o.t1, Math.max(2, Math.floor(pw / 110)), o.wall0);
  const xt = ck ? ck.t : niceTicks(o.t0 - off, o.t1 - off, Math.max(2, Math.floor(pw / 110))).map(t => t + off);

  const geo: Geo[] = [], bars: PeakBar[] = [];
  // `over`: what lies over the filled traces, `again`: those as paths, if the card failed, `late`: the values on the peaks.
  const dk = g.getTransform().a || 1, gl = card.begin() ? card : null, over: (() => void)[] = [], again: (() => void)[] = [], late: (() => void)[] = [];
  let y0 = T;
  for (const p of o.panes) {
    let ph = Math.max(o.minPane ?? 12, avail * (p.h || 1) / tot);
    if (p.label) { g.font = FONT_B; g.fillStyle = muted; g.textAlign = 'left'; g.fillText(p.label, L, y0 + head / 2 + 1); g.font = FONT; }
    let top = y0 + head;
    // peaks past the scale, from the columns drawn; their windows take the top of the track
    const pk = p.peaks, main = p.series[0], n0 = pk ? Math.min(cols, pk.cols.mn.length) : 0;
    const past = (c: Cols) => { for (let i = 0; i < n0; i++) if (c.mx[i] > p.max || (!p.log && c.mn[i] < p.min)) return true; return false; };
    const colT = (o.t1 - o.t0) / cols, mem = pk ? memoryOf(cv, p.unit) : null;
    const clear = pk && past(pk.cols) ? clearOf(pk.cols, null, n0, colT * 400_000, mem!.held(o.t0, colT, n0)) : null;
    const peaks = clear ? cutPeaks(clear, n0, p.log ? -Infinity : p.min, p.max, Math.max(4, Math.ceil(40 * cols / ((o.t1 - o.t0) * 400_000)) + 1)) : [];
    const was = mem?.take(peaks, o.t0, colT);
    const wh = pk?.mode === 'windows' && pk.detail && peaks.some(q => q.side > 0) ? windowsHeight(ph) : 0, winTop = top;
    if (wh) { top += wh + 8; ph -= wh + 8; }
    const lo = p.log ? Math.log10(p.min) : p.min, hi = p.log ? Math.log10(p.max) : p.max;
    const yv = (v: number) => { const a = p.log ? Math.log10(Math.max(v, 1e-12)) : v; return top + ph - (a - lo) / (hi - lo || 1) * ph; };
    geo.push({ p, top, ph, yv });
    // grid: time lines and value lines inside the pane, then its frame
    const inPane = (yy: number) => yy > top + 4 && yy < top + ph - 4;
    let yt: number[], logText: string[] | null = null;
    if (p.ticks) yt = [...p.ticks];
    else if (p.log) { const lt = logTicks(p.min, p.max, p.unit); yt = lt.ticks; logText = lt.labels; }
    else {
      yt = niceTicks(p.min, p.max, Math.max(2, Math.floor(ph / 36)), p.unit === 'A' ? I_DIV : 0);
      for (let m = 3; yt.filter(t => inPane(yv(t))).length < 3 && m <= 12; m++) yt = niceTicks(p.min, p.max, m, p.unit === 'A' ? I_DIV : 0);
    }
    g.strokeStyle = rule; g.lineWidth = 1; g.beginPath();
    for (const t of xt) { const xx = Math.round(x(t)) + 0.5; if (xx > L && xx < L + pw) { g.moveTo(xx, top); g.lineTo(xx, top + ph); } }
    for (const t of yt) { const yy = Math.round(yv(t)) + 0.5; if (yy > top && yy < top + ph) { g.moveTo(L, yy); g.lineTo(L + pw, yy); } }
    g.stroke();
    g.strokeRect(L + 0.5, top + 0.5, pw - 1, ph - 1);
    // value labels: the ticks inside the pane, never closer than a text line; the base of an offset axis above them
    const shown = yt.filter(t => inPane(yv(t))).sort((a, b) => yv(a) - yv(b));
    let ax: AxisText | null = null;
    if (!p.fmt && !logText) {
      g.font = FONT_B;
      ax = ph >= 30 && yt.length > 1 ? axisLabels(shown, Math.abs(yt[1] - yt[0]), p.unit, t => g.measureText(t).width <= L - 6) : null;
      g.font = FONT;
    }
    const labs = p.fmt ? shown.map(p.fmt) : logText ? shown.map(t => logText![yt.indexOf(t)]) : ax?.base ? ax.labels : tickLabels(yt, p.unit).filter((_, i) => shown.includes(yt[i])).reverse();
    g.textAlign = 'right';
    if (ax?.base) { g.font = FONT_B; g.fillStyle = p.series[0]?.c ?? muted; g.fillText(ax.base, L - 4, top + 13, L - 6); g.font = FONT; }
    g.fillStyle = muted;
    placeLabels(shown.map(yv), ax?.base ? top + 13 : null, top + ph - 4).forEach((yy, i) => { if (yy !== null) g.fillText(labs[i], L - 6, yy); });
    // traces
    const inside = (f: () => void) => { g.save(); g.beginPath(); g.rect(L, top, pw, ph); g.clip(); f(); g.restore(); };
    inside(() => {
      for (const s of p.series) if (!s.overlay) {
        const n = Math.min(cols, s.cols.mn.length), per = (o.t1 - o.t0) / cols * 400_000;
        const sent = paintSeries(g, s, yv, n, o.gaps, s.name === 'V', gl ? { gl, clip: [top * dk, (top + ph) * dk], over: f => over.push(() => inside(f)) } : undefined, per);
        if (sent) again.push(() => inside(() => paintSeries(g, s, yv, n, o.gaps, s.name === 'V', undefined, per)));
      }
    });
    if (pk) late.push(() => {
      const far = (v: number) => Math.max(v - p.max, p.min - v, 0), text = (v: number) => valueLabel(v, p.unit, peakDigits(v, Math.max(p.max - p.min, far(v))));
      const look = { g, left: L, pw, top, ph, t0: o.t0, t1: o.t1, css, text, same: (v: number) => (p.log ? 0.1 * Math.abs(v) : Math.max(0.1 * (p.max - p.min), 0.05 * far(v))), trace: (c: Cols, f: (v: number) => number, n: number) => { const was = cw; cw = 1; paintSeries(g, { c: main.c, cols: c }, f, n); cw = was; } };
      const at = peaks.map(q => ({ ...q, at: q.at * cw, a: q.a * cw, b: q.b * cw })); // in px of the page
      const cards = wh ? drawWindows(look, at, pk.detail!, winTop, wh) : [];
      mem!.labelled(wh ? (drawLabels(look, at.filter(q => q.side < 0)), new Map()) : drawLabels(look, at, was));
      let max = -Infinity; for (let i = 0; i < n0; i++) if (pk.cols.mx[i] > max) max = pk.cols.mx[i];
      if (pk.button) bars.push({ top: winTop - head, right: R, unit: p.unit, text: peakLine(peaks, pk.mode, isFinite(max) ? max : NaN, text, p.max), cards });
      g.font = FONT;
    });
    y0 = top + ph + GAP;
  }
  if (gl) (gl.put(g, cv.width, cv.height) ? over : again).forEach(f => f());
  late.forEach(f => f());
  noteBars(cv, bars);
  overlays(cv, g, geo, cols, pw);
  if (strip && o.range) { /* current range used, per column */
    const sy = y0, shades = RANGE_VARS.map(css);
    g.font = FONT_B; g.textAlign = 'center';
    for (const q of rangeRuns(o.range, cols, o.gaps, BRIDGE_S / (o.t1 - o.t0) * cols, o.rangeAt?.[0], (o.rangeAt?.[1] ?? 0) / (o.t1 - o.t0) * cols)) {
      g.fillStyle = shades[q.r]; g.fillRect(X(q.a), sy, (q.b - q.a) * cw, strip);
      const name = RANGE_NAMES[q.r];
      if (strip >= 10 && (q.b - q.a) * cw >= g.measureText(name).width + 8) { g.fillStyle = '#FFFFFF'; g.fillText(name, X((q.a + q.b) / 2), sy + strip / 2 + 0.5); }
    }
    g.font = FONT;
    g.strokeStyle = rule; g.lineWidth = 1; g.strokeRect(L + 0.5, sy + 0.5, pw - 1, strip - 1);
    g.fillStyle = muted; g.textAlign = 'right'; g.fillText('RANGE', L - 6, sy + strip / 2);
    y0 += strip + GAP;
  }
  if (o.bus) {
    const h = o.bus.h, n = o.bus.names;
    o.bus.draw(g, L, y0, pw);
    g.font = FONT; g.textBaseline = 'middle'; g.strokeStyle = rule; g.lineWidth = 1; g.strokeRect(L + 0.5, y0 + 0.5, pw - 1, h - 1);
    g.fillStyle = muted; g.textAlign = 'right';
    n.forEach((s, i) => g.fillText(s, L - 6, y0 + (i + 0.5) * h / n.length));
  }
  if (o.own) ownMarks(g, o, geo, pw);
  if (o.relays) relayMarks(g, o, geo, pw);
  if (o.gaps) gapMarks(g, o, geo, cols);
  if (o.sel) { /* the part shown above, on the overview */
    const a = Math.max(L, x(o.sel[0])), b = Math.min(W - R, Math.max(x(o.sel[1]), a + 2));
    g.fillStyle = css('--accent'); g.globalAlpha = 0.18; g.fillRect(a, T, b - a, H - T - bottom); g.globalAlpha = 1;
    g.strokeStyle = css('--accent'); g.lineWidth = 1; g.strokeRect(a + 0.5, T + 0.5, b - a - 1, H - T - bottom - 1);
  }
  const plotTop = geo.length ? geo[0].top : T, plotBot = geo.length ? geo[geo.length - 1].top + geo[geo.length - 1].ph : H - bottom;
  if (o.cursors) { /* cursors A and B */
    g.font = '700 10px Barlow, sans-serif'; g.textBaseline = 'top'; g.textAlign = 'center';
    o.cursors.forEach((c, k) => {
      if (c === null || c < o.t0 || c > o.t1) return;
      const xx = Math.round(x(c)) + 0.5, col = css(k ? '--tr4' : '--accent');
      g.strokeStyle = col; g.lineWidth = 1; g.setLineDash(k ? [4, 3] : []); g.beginPath(); g.moveTo(xx, plotTop); g.lineTo(xx, plotBot); g.stroke(); g.setLineDash([]);
      g.fillStyle = col; g.fillRect(xx - 7, plotTop - 13, 14, 13); g.fillStyle = css('--on-accent'); g.fillText(k ? 'B' : 'A', xx, plotTop - 11);
    });
    g.textBaseline = 'middle'; g.font = FONT;
  }
  /* time axis: labels clamped inside the plot, never over each other or the "now" time */
  if (o.xlabels !== false) {
    const by = H - B / 2;
    g.font = FONT; g.textBaseline = 'middle';
    const now = o.now ?? '';
    const nowLeft = now ? L + pw - g.measureText(now).width : Infinity;
    const labs = ck ? ck.labels : tickLabels(xt.map(t => t - off), 's');
    let lastRight = -Infinity;
    g.fillStyle = muted; g.textAlign = 'center';
    xt.forEach((t, i) => {
      const w = g.measureText(labs[i]).width;
      const lx = Math.min(Math.max(x(t), L + w / 2), L + pw - w / 2);
      if (lx - w / 2 < lastRight + 8 || lx + w / 2 > nowLeft - 8) return;
      g.fillText(labs[i], lx, by); lastRight = lx + w / 2;
    });
    if (now) { g.fillStyle = text; g.textAlign = 'right'; g.fillText(now, L + pw, by); }
  }
  if (key !== undefined && cv.width && cv.height) {
    let st = statics.get(cv);
    if (!st) { st = { key, o, geo, img: document.createElement('canvas'), pw: 0, ph: 0, top: plotTop, bot: plotBot }; statics.set(cv, st); }
    if (st.img.width !== cv.width || st.img.height !== cv.height) { st.img.width = cv.width; st.img.height = cv.height; }
    const ig = st.img.getContext('2d')!;
    ig.setTransform(1, 0, 0, 1, 0, 0); ig.clearRect(0, 0, cv.width, cv.height); ig.drawImage(cv, 0, 0);
    Object.assign(st, { key, o, geo, pw: cv.width, ph: cv.height, top: plotTop, bot: plotBot });
  }
  if (o.hover != null && o.hover >= L && o.hover < L + pw) return hoverCard(g, o, geo, W, plotTop, plotBot);
  return null;
}

/** The dashed traces, as a picture of their own per canvas: painted when they or the scale change, else only copied. */
interface Layer { img: HTMLCanvasElement; key: unknown[] }
const layers = new WeakMap<HTMLCanvasElement, Layer>();
/** Times the dashed traces were painted, read by the timing checks. */
export const overlayPaints = { n: 0 };
(globalThis as { __paOver?: typeof overlayPaints }).__paOver = overlayPaints;
function overlays(cv: HTMLCanvasElement, g: CanvasRenderingContext2D, geo: Geo[], cols: number, pw: number) {
  const key: unknown[] = [cv.width, cv.height];
  for (const q of geo) for (const s of q.p.series) if (s.overlay) key.push(s.cols, s.c, s.w, q.top, q.ph, q.p.min, q.p.max, q.p.log, q.p.edge);
  if (key.length === 2 || !cv.width || !cv.height) { layers.delete(cv); return; }
  let l = layers.get(cv);
  if (!l) { l = { img: document.createElement('canvas'), key: [] }; layers.set(cv, l); }
  if (l.key.length !== key.length || l.key.some((x, i) => x !== key[i])) {
    l.key = key; l.img.width = cv.width; l.img.height = cv.height; overlayPaints.n++;
    const d = l.img.getContext('2d')!; d.setTransform(g.getTransform());
    for (const { p, top, ph, yv } of geo) {
      d.save(); d.beginPath(); d.rect(L, top, pw, ph); d.clip();
      let row = 0;
      for (const s of p.series) if (s.overlay) { row++; const n = Math.min(cols, s.cols.mn.length); paintDashed(d, s, yv, n, s.w ?? 1.5, row * 2); }
      d.restore();
    }
  }
  g.save(); g.setTransform(1, 0, 0, 1, 0, 0); g.drawImage(l.img, 0, 0); g.restore();
}

/** A dashed trace. A level part shows each column's min to max as a band, on for 6 px and off for 4. A step or a spike is
 *  a dashed line drawn over its whole height, so none falls into an off part.
 *  `phase` moves the dashes, so traces on top of each other all show. */
function paintDashed(g: CanvasRenderingContext2D, s: Series, yv: (v: number) => number, n: number, w: number, phase: number) {
  const tall = new Path2D();
  let px = NaN, py = NaN;
  g.save(); g.fillStyle = g.strokeStyle = s.c; g.lineWidth = w; g.lineJoin = 'round';
  for (let c = 0; c < n; c++) {
    const mn = s.cols.mn[c], mx = s.cols.mx[c];
    if (!(mn === mn) || !(mx === mx)) continue;   // no sample in this column: the line goes on to the next one
    const x = X(c + 0.5), a = yv(mn), b = yv(mx), first = !(px === px);
    if (first || (x - px < 1.5 && a - b <= 6 && Math.abs(a - py) <= 6)) {
      const y0 = Math.min(b, first ? b : py), y1 = Math.max(a, first ? a : py);
      if ((c + phase) % 10 < 6 || first) g.fillRect(X(c), (y0 + y1) / 2 - Math.max(w, y1 - y0) / 2, cw, Math.max(w, y1 - y0));
    } else { tall.moveTo(px, py); tall.lineTo(x, a); if (b !== a) tall.lineTo(x, b); }
    px = x; py = a - b <= 6 ? (a + b) / 2 : b;
  }
  g.setLineDash(s.dash ?? [5, 3]); g.lineDashOffset = phase; g.stroke(tall); g.restore();
}

/** One series: a filled band per run of columns (top edge left to right, bottom edge back), each column at least 1.5 px
 *  high and stretched to meet its left neighbour, as the line through the samples would. Empty columns between two
 *  filled ones get a line, dashed over a gap mark. */
/** What is missing, at the top of every pane. Lost: a red bar and a red ground over the whole pane. Skipped: a thin
 *  line. Not measured: a low grey bar, not over the voltage when only the current has none. */
function gapMarks(g: CanvasRenderingContext2D, o: PlotOpts, geo: Geo[], cols: number) {
  const n = Math.min(cols, o.gaps!.length), gaps = o.gaps!, col = ['', css('--danger'), css('--warn'), css('--muted'), css('--muted')], tall = [0, 5, 2, 3, 3];
  const has = (c: number) => geo.some(q => q.p.series.some(s => !s.overlay && s.cols.mn[c] === s.cols.mn[c]));
  let seen = 0;
  for (let c = 0; c < n;) {
    const k = gaps[c]; if (!k) { c++; continue; }
    // One run: the next mark of the same kind, over the empty columns between two rows of a close view.
    let e = c + 1;
    for (let j = e; j < n; j++) { if (gaps[j] === k) e = j + 1; else if (gaps[j] || has(j)) break; }
    seen |= 1 << k; g.fillStyle = col[k];
    for (const q of geo) {
      if (k === NO_CURRENT && q.p.series.some(s => s.name === 'V')) continue;
      g.fillRect(X(c), q.top, (e - c) * cw, tall[k]);
      if (k === LOST) { g.globalAlpha = 0.14; g.fillRect(X(c), q.top, (e - c) * cw, q.ph); g.globalAlpha = 1; }
    }
    c = e;
  }
  if (seen !== gapsSeen.peek()) { nowSeen = seen; queueMicrotask(() => { gapsSeen.value = nowSeen; }); }
}
let nowSeen = 0;
/** Where the unit charges its own capacitor: a blue ground over every pane, named where there is room. */
function ownMarks(g: CanvasRenderingContext2D, o: PlotOpts, geo: Geo[], pw: number) {
  let seen = false; const c = css('--info'), k = pw / (o.t1 - o.t0);
  for (let i = o.own!.length - 1; i >= 0; i--) {
    const [t0, t1] = o.own![i];
    if (t0 > o.t1) continue; if (t1 < o.t0) break;
    seen = true; if (o.ownOff) break;
    const a = Math.max(L, L + (t0 - o.t0) * k), b = Math.min(L + pw, Math.max(L + (t1 - o.t0) * k, a + 2));
    for (const q of geo) {
      g.fillStyle = c; g.globalAlpha = 0.16; g.fillRect(a, q.top, b - a, q.ph); g.globalAlpha = 1; g.fillRect(a, q.top, b - a, 3);
    }
    g.font = FONT;
    if (geo[0] && b - a > g.measureText(OWN_NAME).width + 12) { g.fillStyle = css('--info-text'); g.textAlign = 'center'; g.textBaseline = 'middle'; g.fillText(OWN_NAME, (a + b) / 2, geo[0].top + 14); }
  }
  if (seen !== ownSeen.peek()) queueMicrotask(() => { ownSeen.value = seen; });
}
/** The shown part has one: the legend names it. */
export const ownSeen = signal(false);
export const relaysSeen = signal(false);
/** Where the unit switches a relay: a line through every pane, its name at the top of the first one, under that of the internal capacitor. Where they crowd: relayRoom(). */
function relayMarks(g: CanvasRenderingContext2D, o: PlotOpts, geo: Geo[], pw: number) {
  const all = o.relays!, k = pw / (o.t1 - o.t0), l = all.filter(r => r[0] >= o.t0 && r[0] <= o.t1);
  if (!o.relaysOff && geo[0] && all.length) {
    const first = geo[0].top + (!o.ownOff && o.own ? 30 : 13);   // the row over it is the capacitor's, also while none is in view
    g.font = FONT; g.textAlign = 'left'; g.textBaseline = 'middle';
    const wide = new Map<string, number>();
    const w = all.map(r => { const s = relayText(r); let q = wide.get(s); if (q === undefined) wide.set(s, q = g.measureText(s).width + 8); return q; });
    const { room, row } = relayRoom(all.map(r => r[0] * k), w);
    g.save(); g.beginPath(); g.rect(L, geo[0].top, pw, geo[geo.length - 1].top + geo[geo.length - 1].ph - geo[0].top); g.clip();   // a name slides in and out at the edge
    for (const [i, r] of all.entries()) {
      const x = Math.round(L + (r[0] - o.t0) * k) + 0.5;
      if (x + w[i] < L || x > L + pw + 1) continue;
      g.strokeStyle = css('--muted'); g.lineWidth = 1; g.setLineDash([2, 2]);
      for (const q of geo) { g.beginPath(); g.moveTo(x, q.top); g.lineTo(x, q.top + (room[i] ? q.ph : 6)); g.stroke(); }
      g.setLineDash([]);
      const y = first + row[i] * 16; if (room[i] < 2 || y > geo[0].top + geo[0].ph - 8) continue;
      g.fillStyle = css('--scope-bg'); g.globalAlpha = 0.85; g.fillRect(x + 1, y - 8, w[i] - 1, 15); g.globalAlpha = 1; g.fillStyle = css('--text'); g.fillText(relayText(r), x + 4, y);
    }
    g.restore();
  }
  const seen = l.length > 0;
  if (seen !== relaysSeen.peek()) queueMicrotask(() => { relaysSeen.value = seen; });
}
/** The kinds in the plot shown now, a bit each: the legend names them. */
export const gapsSeen = signal(0);

const inGap = (gaps: Uint8Array | undefined, a: number, b: number) => { if (gaps) for (let c = a + 1; c < b; c++) if (gaps[c]) return true; return false; };
/** The joins over gaps, 4 numbers each (x, y, x, y): thin, dashed, 3 px on and 3 px off. Filled as the traces are, not
 *  stroked: the first stroked line of its own made the browser build a new graphics program, one frame of 120 ms. */
function paintJoins(g: CanvasRenderingContext2D, color: string, joins: number[]) {
  if (!joins.length) return;
  g.save(); g.fillStyle = color; g.globalAlpha = 0.75; g.beginPath();
  for (let i = 0; i < joins.length; i += 4) {
    const x = joins[i], y = joins[i + 1], w = joins[i + 2] - x, h = joins[i + 3] - y, len = Math.hypot(w, h);
    if (!(len > 0)) continue;
    const ux = w / len, uy = h / len, nx = -uy / 2, ny = ux / 2;
    for (let a = 0; a < len; a += 6) {
      const b = Math.min(a + 3, len), ax = x + ux * a, ay = y + uy * a, bx = x + ux * b, by = y + uy * b;
      g.moveTo(ax + nx, ay + ny); g.lineTo(bx + nx, by + ny); g.lineTo(bx - nx, by - ny); g.lineTo(ax - nx, ay - ny); g.closePath();
    }
  }
  g.fill(); g.restore();
}
/** The card, the pane on it in pixels of the screen, and who draws what lies over the filled part. */
interface Card { gl: GlTraces; clip: [number, number]; over: (f: () => void) => void }
/** True: its filled part went to the card. */
function paintSeries(g: CanvasRenderingContext2D, s: Series, yv: (v: number) => number, n: number, gaps?: Uint8Array, volts = false, to?: Card, per = Infinity): boolean {
  if (volts && gaps) gaps = gaps.map(x => (x === NO_CURRENT ? 0 : x)); // only the current has no value there
  const minH = s.w ?? 1.5;
  if (sparse(s.cols, n)) { paintLine(g, s, yv, n, minH, gaps); return false; }
  const top = new Float64Array(n), bot = new Float64Array(n);
  let prevLo = NaN, prevHi = NaN;
  for (let c = 0; c < n; c++) {
    const mn = s.cols.mn[c], mx = s.cols.mx[c];
    if (!(mn === mn) || !(mx === mx)) { top[c] = NaN; continue; }
    let lo = mn, hi = mx;
    if (c > 0 && top[c - 1] === top[c - 1]) { if (lo > prevHi) lo = prevHi; if (hi < prevLo) hi = prevLo; }
    const a = yv(hi), b = yv(lo), mid = (a + b) / 2, hh = Math.max(minH, b - a) / 2;
    top[c] = mid - hh; bot[c] = mid + hh; prevLo = mn; prevHi = mx;
  }
  const fade = s.cols.av ? fadeAt(top, bot, n, per) : null;
  if (to) to.gl.trace(s.c, to.clip);
  if (fade) paintTime(g, s, yv, n, top, bot, minH, fade, to?.gl);
  else if (to) { const k = g.getTransform().a || 1; for (let c = 0; c < n; c++) if (top[c] === top[c]) to.gl.box(Math.round(X(c) * k), Math.round(X(c + 1) * k), top[c] * k, bot[c] * k, 1); }
  else { g.fillStyle = s.c; g.beginPath();
  for (let c = 0; c < n; c++) {
    if (!(top[c] === top[c])) continue;
    let end = c;
    while (end + 1 < n && top[end + 1] === top[end + 1]) end++;
    for (let k = c; k <= end; k++) { k === c ? g.moveTo(X(k), top[k]) : g.lineTo(X(k), top[k]); g.lineTo(X(k + 1), top[k]); }
    for (let k = end; k >= c; k--) { g.lineTo(X(k + 1), bot[k]); g.lineTo(X(k), bot[k]); }
    g.closePath();
    c = end;
  }
  g.fill(); }
  if (to) to.over(() => paintGaps(g, s, n, top, bot, minH, gaps)); else paintGaps(g, s, n, top, bot, minH, gaps);
  return !!to;
}
/** The lines over empty columns between samples. */
function paintGaps(g: CanvasRenderingContext2D, s: Series, n: number, top: Float64Array, bot: Float64Array, minH: number, gaps?: Uint8Array) {
  const joins: number[] = [];
  g.strokeStyle = s.c; g.lineWidth = minH; if (s.dash) g.setLineDash(s.dash);
  g.beginPath();
  let lastC = -1;
  for (let c = 0; c < n; c++) {
    if (!(top[c] === top[c])) continue;
    if (lastC >= 0 && c - lastC > 1) {
      const y0 = (top[lastC] + bot[lastC]) / 2, y1 = (top[c] + bot[c]) / 2;
      if (inGap(gaps, lastC, c)) joins.push(X(lastC + 0.5), y0, X(c + 0.5), y1);
      else { g.moveTo(X(lastC + 0.5), y0); g.lineTo(X(c + 0.5), y1); }
    }
    lastC = c;
  }
  g.stroke(); g.setLineDash([]); paintJoins(g, s.c, joins);
}

/** Zoomed out: each column split at its mean, both parts as strong as the time spent there. Short peaks stay visible but
 *  faint, the level held most is solid. As far as it fades, `AROUND` columns to each side count too: a pulse in every other column is
 *  an even tone, not bright and dark lines that come and go with the zoom. */
const AROUND = 2, SMOOTH = 6, WEIGHT = Float64Array.from({ length: SMOOTH + 1 }, (_, i) => 1 + Math.cos(Math.PI * i / (SMOOTH + 1)));
function paintTime(g: CanvasRenderingContext2D, s: Series, yv: (v: number) => number, n: number, top: Float64Array, bot: Float64Array, minH: number, { fade, mix }: { fade: Float64Array; mix: Float64Array }, gl?: GlTraces) {
  const STEPS = 48, paths: (Path2D | undefined)[] = [], k = g.getTransform().a || 1, px = (x: number) => Math.round(x * k) / k;
  const put = (a: number, x0: number, x1: number, y0: number, y1: number) => { const q = Math.round(a * STEPS); if (!q || !(y1 > y0)) return; if (gl) gl.box(Math.round(x0 * k), Math.round(x1 * k), Math.round(y0 * k), Math.round(y1 * k), q / STEPS); else (paths[q] ??= new Path2D()).rect(x0, y0, x1 - x0, y1 - y0); };
  const { mn, mx } = s.cols, av = s.cols.av!, mean = new Float64Array(n), to = (a: number, b: number, f: number) => a + (b - a) * f;
  // A column with one point, or none of its own, has no mean: its middle is it.
  for (let c = 0; c < n; c++) mean[c] = av[c] === av[c] ? av[c] : (mn[c] + mx[c]) / 2;
  for (let c = 0; c < n; c++) {
    if (!(top[c] === top[c])) continue;
    const F = fade[c], M = mix[c], x0 = px(X(c)), x1 = px(X(c + 1)), f = topShare(mn[c], mx[c], av[c]);
    let y = f === 0.5 ? (top[c] + bot[c]) / 2 : yv(Math.min(mx[c], Math.max(mn[c], mean[c]))), up = top[c], down = bot[c], over = strength(f, F), under = strength(1 - f, F);
    if (F > 0) {
      let sum = 0, m = 0, lo = mn[c], hi = mx[c];
      for (let i = Math.max(0, c - SMOOTH); i <= Math.min(n - 1, c + SMOOTH); i++) if (top[i] === top[i]) {
        const d = Math.abs(i - c), w = WEIGHT[d]; sum += mean[i] * w; m += w;
        if (d <= AROUND) { lo = Math.min(lo, mn[i]); hi = Math.max(hi, mx[i]); up = Math.min(up, top[i]); down = Math.max(down, bot[i]); }
      }
      const wide = topShare(lo, hi, sum / m);
      y = to(y, yv(sum / m), F); over = to(over, strength(wide, F), M); under = to(under, strength(1 - wide, F), M);
    }
    if (down - up > minH) y = f < 0.5 || F > 0 ? Math.max(up, Math.min(y, down - minH)) : Math.min(down, Math.max(y, up + minH)); // the solid part is at least a line
    const t = px(top[c]), b = px(bot[c]), u = px(up), e = px(down), z = px(Math.min(down, Math.max(up, y)));
    put(over, x0, x1, t, Math.min(z, b)); put(under, x0, x1, Math.max(z, t), b);
    if (M > 0) { put(over * M, x0, x1, u, Math.min(z, t)); put(under * M, x0, x1, Math.max(z, u), t); put(over * M, x0, x1, b, Math.min(z, e)); put(under * M, x0, x1, Math.max(z, b), e); }
  }
  g.fillStyle = s.c; const was = g.globalAlpha;
  paths.forEach((p, i) => { if (p) { g.globalAlpha = was * i / STEPS; g.fill(p); } });
  g.globalAlpha = was;
}

/** Zoomed in past about one sample per 2.2 columns (BetterSPICE decimation switch): the filled columns are far apart
 *  compared with the span they cover. */
function sparse(c: Cols, n: number): boolean {
  let first = -1, last = -1, k = 0;
  for (let i = 0; i < n; i++) if (c.mn[i] === c.mn[i]) { if (first < 0) first = i; last = i; k++; }
  return k >= 2 && (last - first + 1) >= k * 2.2;
}

/** Zoomed in: a 1.5 px polyline through the samples with round joins: miter joins reached 7 px past a noisy sample, so the
 *  wave looked bigger than its axis (owner 12-29). A column holding more than one value is drawn
 *  from its min to its max (never a mean), the line goes to the nearer end first. Over a gap mark the line is dashed. A
 *  sample with no neighbour on the line gets a 3.5 px dot, so a lone sample is never lost. */
function paintLine(g: CanvasRenderingContext2D, s: Series, yv: (v: number) => number, n: number, w: number, gaps?: Uint8Array) {
  g.strokeStyle = s.c; g.fillStyle = s.c; g.lineWidth = w; g.lineJoin = 'round'; if (s.dash) g.setLineDash(s.dash);
  g.beginPath();
  const joins: number[] = []; let lastC = -1;
  let prevY = NaN, run = 0, lone: [number, number][] = [], runStart: [number, number] | null = null;
  const endRun = () => { if (run === 1 && runStart) lone.push(runStart); run = 0; runStart = null; };
  for (let c = 0; c < n; c++) {
    const mn = s.cols.mn[c], mx = s.cols.mx[c];
    if (!(mn === mn) || !(mx === mx)) continue;
    const x = X(c + 0.5), a = yv(mn), b = yv(mx);
    if (lastC >= 0 && inGap(gaps, lastC, c)) { joins.push(X(lastC + 0.5), prevY, x, Math.abs(prevY - b) < Math.abs(prevY - a) ? b : a); endRun(); prevY = NaN; }
    lastC = c;
    const [p, q] = prevY === prevY && Math.abs(prevY - b) < Math.abs(prevY - a) ? [b, a] : [a, b];
    if (prevY === prevY) g.lineTo(x, p); else { g.moveTo(x, p); runStart = [x, (a + b) / 2]; }
    if (q !== p) g.lineTo(x, q);
    if (Math.abs(a - b) >= 1) run = 2; else run++;
    prevY = q;
  }
  endRun();
  g.stroke(); g.setLineDash([]); paintJoins(g, s.c, joins);
  for (const [x, y] of lone) { g.beginPath(); g.arc(x, y, 1.75, 0, 6.2832); g.fill(); }
}

const NAMES: Record<string, string> = { I: 'Current', V: 'Voltage', P: 'Power' };
/** Dashed crosshair and a dot on each trace (canvas), and the card's content (HTML, renderTip). Owner rule: raw samples
 *  first, so a row is the column's min to max, never an average. One value only when min and max are the same sample
 *  value. A column without a value says why. */
function hoverCard(g: CanvasRenderingContext2D, o: PlotOpts, geo: Geo[], W: number, top: number, bot: number): HoverInfo | null {
  let px = o.hover!, c = Math.floor((px - L) / cw);
  const off = o.xoff ?? 0;
  // Zoomed in, samples are columns apart: an empty column with no gap snaps to the nearest sample (never across a gap)
  const filled = (k: number) => geo.some(q => q.p.series.some(s => s.name && s.cols.mn[k] === s.cols.mn[k]));
  if (!o.gaps?.[c] && !filled(c)) {
    const n = Math.floor((W - L - R) / cw);
    let l = c - 1, r = c + 1;
    while (l >= 0 && c - l <= 80 && !o.gaps?.[l] && !filled(l)) l--;
    while (r < n && r - c <= 80 && !o.gaps?.[r] && !filled(r)) r++;
    const okL = l >= 0 && c - l <= 80 && !o.gaps?.[l] && filled(l), okR = r < n && r - c <= 80 && !o.gaps?.[r] && filled(r);
    if (okL || okR) c = okL && (!okR || c - l <= r - c) ? l : r;
    if (okL || okR) px = X(c + 0.5);
  }
  const pw = W - L - R, t = o.t0 + (px - L) / pw * (o.t1 - o.t0);
  const muted = css('--muted'), bg = css('--scope-bg');
  g.strokeStyle = muted; g.lineWidth = 1; g.setLineDash([3, 3]);
  const xx = Math.round(px) + 0.5;
  g.beginPath(); g.moveTo(xx, top); g.lineTo(xx, bot); g.stroke(); g.setLineDash([]);
  const kind = o.gaps?.[c] ?? 0;
  const rows: HoverInfo['rows'] = [];
  for (const q of geo) for (const s of q.p.series) {
    if (!s.name) continue;
    const hot = o.hoverY != null && o.hoverY >= q.top && o.hoverY <= q.top + q.ph;
    const mn = s.cols.mn[c], mx = s.cols.mx[c];
    const name = NAMES[s.name] ?? s.name;
    if (!(mn === mn)) { rows.push({ c: s.c, name, v: kind ? KIND_NAME[kind] : 'No data', hot }); continue; }
    rows.push({ c: s.c, name, v: mn === mx ? valueLabel(mn, q.p.unit) : `${valueLabel(mn, q.p.unit)} to ${valueLabel(mx, q.p.unit)}`, hot });
    for (const v of mn === mx ? [mn] : [mn, mx]) {
      const yy = q.yv(v); if (yy < q.top || yy > q.top + q.ph) continue;   // outside fixed limits
      g.beginPath(); g.arc(px, yy, 3, 0, 6.2832); g.fillStyle = s.c; g.fill(); g.lineWidth = 1.5; g.strokeStyle = bg; g.stroke();
    }
  }
  if (!rows.length) return null;
  const colT = (o.t1 - o.t0) * cw / Math.max(1, pw);
  const time = (o.wall0 !== undefined ? clockText(o.wall0, clockDigits(colT), t - o.t0) : tickLabels([t - off, t - off + colT], 's')[0]) + (kind ? `, ${kind === LOST ? 'samples lost' : KIND_NAME[kind].toLowerCase()}` : '');
  return { x: px, y: top + 8, flip: px + 14 + 220 > W - R, time, rows };
}

/** The hover card as HTML over the plot (BetterSPICE .wave-tip): placed beside the pointer, flipped near the right
 *  edge. Written straight into its element, so the pointer never re-renders the app. */
const tips = new WeakMap<HTMLDivElement, string>();
export function renderTip(el: HTMLDivElement | null, h: HoverInfo | null) {
  if (!el) return;
  // The same card again: nothing is written, so nothing is laid out again.
  const key = h ? JSON.stringify([h, el.closest('.plot')?.scrollTop]) : '';
  if (tips.get(el) === key) return;
  tips.set(el, key);
  if (!h) { el.style.display = 'none'; return; }
  el.style.display = '';
  el.style.left = `${h.flip ? h.x - 14 : h.x + 14}px`; el.style.top = `${h.y + (el.closest('.plot')?.scrollTop ?? 0)}px`;   // the plot may be scrolled (track heights)
  el.classList.toggle('flip', h.flip);
  const esc = (x: string) => x.replace(/&/g, '&amp;').replace(/</g, '&lt;');
  el.innerHTML = `<div class="wt-x">${esc(h.time)}</div>` + h.rows.map(r =>
    `<div class="wt-row${r.hot ? ' hot' : ''}"><i style="background:${r.c}"></i><span>${esc(r.name)}</span><b${r.v === KIND_NAME[LOST] ? ' style="color:var(--danger)"' : ''}>${esc(r.v)}</b></div>`).join('');
}
