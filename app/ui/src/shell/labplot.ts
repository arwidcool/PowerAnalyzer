// Drawing shared by the small plots of the Math and Spectrum tabs: a frame with four labelled lines and one trace of
// min to max per column. A column without a value stays empty.
export interface Scale { lo: number; hi: number; log: boolean; y(v: number): number; ticks: number[] }
export interface Box { x: number; y: number; w: number; h: number }

/** Log when asked. The trace keeps a small distance from the frame. */
export function scale(lo: number, hi: number, log: boolean, b: Box): Scale {
  if (log) {
    const a = Math.log10(lo), z = Math.log10(hi), pad = Math.max(0.02, (z - a) * 0.05), l = a - pad, h = z + pad;
    return { lo, hi, log, y: v => b.y + b.h - (Math.log10(v) - l) / (h - l) * b.h, ticks: [0, 1, 2, 3].map(k => 10 ** (l + (h - l) * k / 3)) };
  }
  if (!(hi > lo)) { const p = Math.abs(hi) * 0.05 || 1; lo -= p; hi += p; }
  const pad = (hi - lo) * 0.05, l = lo >= 0 && lo < (hi - lo) * 0.2 ? 0 : lo - pad, h = hi + pad;
  return { lo, hi, log, y: v => b.y + b.h - (v - l) / (h - l) * b.h, ticks: [0, 1, 2, 3].map(k => l + (h - l) * k / 3) };
}
export function frame(g: CanvasRenderingContext2D, b: Box, s: Scale, label: (v: number) => string, rule: string, muted: string) {
  g.strokeStyle = rule; g.lineWidth = 1; g.strokeRect(b.x + 0.5, b.y + 0.5, b.w - 1, b.h - 1);
  g.fillStyle = muted; g.textAlign = 'right'; g.textBaseline = 'middle';
  for (const v of s.ticks) {
    const y = Math.min(b.y + b.h - 1, Math.round(s.y(v))) + 0.5;
    g.beginPath(); g.moveTo(b.x, y); g.lineTo(b.x + b.w, y); g.stroke();
    g.fillText(label(v), b.x - 8, y);
  }
}
/** `mn`, `mx`: columns over the whole width. */
export function trace(g: CanvasRenderingContext2D, b: Box, s: Scale, mn: ArrayLike<number>, mx: ArrayLike<number>, color: string) {
  const n = mn.length, floor = b.y + b.h;
  const y = (v: number) => Math.max(b.y, Math.min(floor, s.y(v)));
  g.save(); g.beginPath(); g.rect(b.x, b.y, b.w, b.h); g.clip();
  g.strokeStyle = color; g.lineWidth = 1.5; g.lineJoin = 'round'; g.beginPath();
  let on = false, last = 0;
  for (let i = 0; i < n; i++) {
    if (!(mx[i] >= mn[i])) { on = false; continue; }
    const x = b.x + (i + 0.5) / n * b.w, a = y(mn[i]), c = y(mx[i]);
    // Nearest end first, so the joining line does not cross the column.
    const first = on && Math.abs(last - c) < Math.abs(last - a) ? c : a, second = first === a ? c : a;
    if (on) g.lineTo(x, first); else g.moveTo(x, first);
    if (second !== first) g.lineTo(x, second); else if (!on) g.lineTo(x + 0.01, first);
    last = second; on = true;
  }
  g.stroke(); g.restore();
}
