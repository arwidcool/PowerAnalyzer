// The peaks of one track on the canvas: a value on each cut peak, or a window with the shape of the tallest ones. The
// line over the track and the clicks on the windows are HTML (PeakBar.tsx), from what is noted here.
import { signal } from '@preact/signals';
import { halfWidth, pickWindows, placeLabels, timeLabel, type Peak, type PeakMode } from '@/state/peakmath';

interface Cols { mn: Float64Array; mx: Float64Array; av?: Float64Array }
/** `raw`: the columns of the raw samples. `means`: the trace shows means, not those. `button`: the track has the Peaks button. `detail`: raw columns of another
 *  span, for the windows. */
export interface PeakPane { raw: Cols; means: boolean; mode: PeakMode; button: boolean; detail?: (a: number, b: number, n: number) => Cols }

/** One track's line and windows, in CSS px of the canvas. */
export interface PeakBar { top: number; right: number; unit: string; text: string; cards: { x: number; y: number; w: number; h: number; t0: number; t1: number }[] }
/** Counts up when a line or a window changes on any canvas. */
export const peakRev = signal(0);
const bars = new WeakMap<HTMLCanvasElement, { key: string; list: PeakBar[] }>();
export const peakBars = (cv: HTMLCanvasElement): PeakBar[] => bars.get(cv)?.list ?? [];
export function noteBars(cv: HTMLCanvasElement, list: PeakBar[]) {
  const key = JSON.stringify(list, (k, v) => (k === 't0' || k === 't1' ? undefined : v));
  const was = bars.get(cv);
  bars.set(cv, { key, list });
  if (was?.key !== key) queueMicrotask(() => { peakRev.value++; });
}

export interface PeakLook {
  g: CanvasRenderingContext2D; left: number; pw: number; top: number; ph: number; t0: number; t1: number;
  css: (n: string) => string; text: (v: number) => string;
  /** Heights this close to `v` count as the same. */
  same: (v: number) => number;
  /** Draws raw columns as a trace, `n` of them from the left of the plot, `yv` their height. */
  trace: (cols: Cols, yv: (v: number) => number, n: number) => void;
}
const FONT_V = '700 11px Barlow, sans-serif';

/** Height the windows take at the top of a track `ph` high, 0: no room for them. */
export const windowsHeight = (ph: number) => (ph >= 80 ? Math.round(Math.min(128, Math.max(44, ph * 0.45))) : 0);

/** Values on the peaks, from the top edge down and the bottom edge up. */
/** A dip under zero has none (owner): the line shows it. */
/** `was`: the row each peak's value had the frame before. Returns the rows now, by peak. */
export function drawLabels(k: PeakLook, peaks: Peak[], was: (number | undefined)[] = []): Map<number, number> {
  const now = new Map<number, number>();
  if (!peaks.length) return now;
  const { g } = k;
  g.save(); g.font = FONT_V; g.textAlign = 'left'; g.textBaseline = 'middle';
  const rows = k.ph >= 90 ? 3 : 1, bg = k.css('--scope-bg'), ink = k.css('--text');
  for (const side of [1, -1] as const) {
    const ids = peaks.map((_, i) => i).filter(i => peaks[i].side === side && !(side < 0 && peaks[i].v < 0)), list = ids.map(i => peaks[i]);
    if (!list.length || k.ph < (side > 0 ? 36 : 72)) continue;
    const texts = list.map(p => k.text(p.v)), width = texts.map(t => g.measureText(t).width);
    for (const l of placeLabels(list, width, k.pw, rows, k.same, ids.map(i => was[i]))) {
      now.set(ids[l.peak], l.row);
      const x = k.left + l.x, y = side > 0 ? k.top + 22 + l.row * 16 : k.top + k.ph - 22 - l.row * 16;
      g.fillStyle = bg; g.globalAlpha = 0.85; g.fillRect(x - 3, y - 7, width[l.peak] + 6, 14); g.globalAlpha = 1;
      g.fillStyle = ink; g.fillText(texts[l.peak], x, y);
    }
  }
  g.restore();
  return now;
}

/** Windows in the `h` px above the track: value, width at half height and shape of the tallest peaks. */
export function drawWindows(k: PeakLook, peaks: Peak[], detail: NonNullable<PeakPane['detail']>, y0: number, h: number): PeakBar['cards'] {
  const { g, pw, left } = k, gap = 8;
  const most = Math.max(1, Math.min(4, Math.floor((pw + gap) / 230)));
  const pick = pickWindows(peaks.filter(p => p.side > 0), most);
  const w = Math.floor(Math.min(320, (pw - gap * (most - 1)) / most)), colT = (k.t1 - k.t0) / pw, cw = Math.max(16, w - 2);
  const cards: PeakBar['cards'] = [];
  pick.forEach((p, i) => {
    const x = Math.round(left + i * (w + gap));
    // the peak's exact time first, then a window around it, wider while the peak does not fit
    const run = Math.max((p.b - p.a + 1) * colT, 2e-4), from = k.t0 + p.at * colT + colT / 2 - run / 2;
    const fine = detail(from, from + run, cw);
    let m = 0; for (let j = 0; j < cw; j++) if (fine.mx[j] > fine.mx[m] || !(fine.mx[m] === fine.mx[m])) m = j;
    const at = from + (m + 0.5) / cw * run;
    let span = 0.002, c = detail(at - span / 2, at + span / 2, cw), [a, b] = halfWidth(c.mx, cw);
    for (let pass = 0; pass < 2 && (a === 0 || b === cw - 1); pass++) { span *= 4; c = detail(at - span / 2, at + span / 2, cw); [a, b] = halfWidth(c.mx, cw); }
    let top = p.v, low = 0; for (let j = 0; j < cw; j++) { if (c.mx[j] > top) top = c.mx[j]; if (c.mn[j] < low) low = c.mn[j]; }
    const bodyTop = y0 + 19, bodyH = h - 22, yv = (v: number) => bodyTop + bodyH - (v - low) / ((top - low) * 1.06 || 1) * bodyH;
    g.fillStyle = k.css('--muted'); g.globalAlpha = 0.09; g.fillRect(x, y0, w, h); g.globalAlpha = 1;
    g.strokeStyle = k.css('--rule'); g.lineWidth = 1; g.strokeRect(x + 0.5, y0 + 0.5, w - 1, h - 1);
    g.save(); g.beginPath(); g.rect(x + 1, bodyTop - 2, w - 2, bodyH + 3); g.clip(); g.translate(x + 1 - left, 0); k.trace(c, yv, cw); g.restore();
    g.save(); g.textBaseline = 'middle';
    g.font = '700 13px Barlow, sans-serif'; g.fillStyle = k.css('--text'); g.textAlign = 'left'; g.fillText(k.text(p.v), x + 7, y0 + 11);
    g.font = '500 10px Barlow, sans-serif'; g.fillStyle = k.css('--muted'); g.textAlign = 'right';
    if (w >= 140) g.fillText(`${timeLabel((b - a + 1) / cw * span)} wide`, x + w - 7, y0 + 11);
    g.strokeStyle = k.css('--muted'); g.lineWidth = 1; g.beginPath(); g.moveTo(x + w / 2, y0 + h); g.lineTo(left + p.at + 0.5, y0 + h + 7); g.stroke();
    g.restore();
    cards.push({ x, y: y0, w, h, t0: at - span / 2, t1: at + span / 2 });
  });
  return cards;
}
