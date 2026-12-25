// The Histogram tab's second view: the share of time the current is above a value. Both axes in decades. Every counted
// sample stands for one sample time, so shares of samples are shares of time.
import { PER_DEC, LO_DEC, NB, type Hist } from '@/engine/hist';
import { above, shareText } from '@/state/ccdf';
import { SPS } from '@/state/stream';
import { css, prep } from './plot';
import { span } from './format';

export function drawAbove(cv: HTMLCanvasElement, h: Hist | null, hover: number | null, amps: (v: number) => string): string | null {
  const [g, W, H] = prep(cv), L = 96, R = 22, T = 8, B = 26, pw = W - L - R, ph = H - T - B;
  const rule = css('--rule'), muted = css('--muted');
  g.fillStyle = css('--scope-bg'); g.fillRect(0, 0, W, H);
  g.font = '500 10px Barlow, sans-serif'; g.textBaseline = 'middle'; g.lineWidth = 1;
  g.strokeStyle = rule; g.strokeRect(L + 0.5, T + 0.5, pw - 1, ph - 1);
  if (!h || h.total - h.zeroOrBelow <= 0 || pw < 40 || ph < 20) return null;
  const up = above(h, NB);
  let lo = 0, hi = NB; while (up[lo + 1] === up[0]) lo++; while (!up[hi - 1]) hi--;
  const d0 = Math.floor(lo / PER_DEC), d1 = Math.max(d0 + 1, Math.ceil(hi / PER_DEC)), decPx = pw / (d1 - d0);
  const x = (i: number) => L + (i / PER_DEC - d0) * decPx;
  // down to the share of a single sample
  const down = Math.max(1, Math.ceil(Math.log10(h.total))), y = (n: number) => T + 4 + Math.min(1, -Math.log10(n / h.total) / down) * (ph - 4);
  g.fillStyle = muted; g.textAlign = 'right';
  const skip = Math.ceil(down / Math.max(1, Math.floor(ph / 16)));
  for (let k = 0; k <= down; k += skip) {
    const yy = Math.round(y(h.total / 10 ** k)) + 0.5;
    if (k && k < down) { g.strokeStyle = rule; g.beginPath(); g.moveTo(L, yy); g.lineTo(L + pw, yy); g.stroke(); }
    g.fillText(shareText(10 ** -k), L - 10, Math.min(yy, T + ph - 4));
  }
  g.textAlign = 'center';
  for (let d = d0; d <= d1; d++) {
    const xx = Math.round(x(d * PER_DEC)) + 0.5;
    if (d > d0 && d < d1) { g.strokeStyle = rule; g.beginPath(); g.moveTo(xx, T); g.lineTo(xx, T + ph); g.stroke(); }
    g.fillStyle = muted; g.fillText(amps(10 ** (d + LO_DEC)), Math.min(Math.max(xx, L + 16), L + pw - 16), H - B / 2);
  }
  g.strokeStyle = css('--tr2'); g.lineWidth = 1.5; g.beginPath(); g.moveTo(x(d0 * PER_DEC), y(up[d0 * PER_DEC]));
  for (let i = d0 * PER_DEC; i <= hi; i++) { if (!up[i]) { g.lineTo(x(i), T + ph); break; } g.lineTo(x(i), y(up[i])); }
  g.stroke();
  if (hover === null || hover < L || hover >= L + pw) return null;
  const i = Math.max(0, Math.min(NB, Math.round((d0 + (hover - L) / decPx) * PER_DEC))), xx = Math.round(x(i)) + 0.5;
  g.strokeStyle = muted; g.lineWidth = 1; g.setLineDash([3, 3]); g.beginPath(); g.moveTo(xx, T); g.lineTo(xx, T + ph); g.stroke(); g.setLineDash([]);
  if (up[i]) { g.fillStyle = css('--tr2'); g.beginPath(); g.arc(xx, y(up[i]), 3, 0, 6.2832); g.fill(); }
  return `Above ${amps(10 ** (i / PER_DEC + LO_DEC))}: ${shareText(up[i] / h.total)} of the time, ${up[i] ? span(up[i] / SPS) : '0 s'}`;
}
