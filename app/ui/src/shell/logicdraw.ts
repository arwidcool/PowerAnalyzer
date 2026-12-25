// Drawing of the logic lines and the decoded boxes. The traces and boxes of one result are drawn once on a canvas of
// their own, then put on screen every frame at the place the time now has.
import { css, niceTicks, prep, tickLabels } from './plot';
import { clockTicks } from '@/state/clocktext';
import { SPS } from '@/state/stream';
import { snaps } from '@/state/logic';
import { charText, hex2, ERR_BITS, K } from '@/state/logicmath';
import type { LogicOut } from '@/engine/lab/protocol';

export interface Row { label: string; /** Line drawn, or -1 for decoded boxes. */ pin: number; lane?: number; sub?: string }
export const AXIS = 20;
const FONT = '500 10px Barlow, sans-serif';

/** Text in a box, short. */
const boxText = (kind: number, val: number, hex: boolean) => (kind === K.Data ? (hex ? hex2(val) : charText(val)) : kind === K.Start ? 'S' : kind === K.Restart ? 'Sr' : kind === K.Stop ? 'P'
  : kind === K.AddrW ? `${hex2(val)} W` : kind === K.AddrR ? `${hex2(val)} R` : kind === K.Break ? 'Break' : '?');

export interface Look { rows: Row[]; hex: boolean; /** Row height at most. */ most: number; left: number; /** Sample of the item picked in the list. */ pick: number | null }
let img: HTMLCanvasElement | null = null, drawn: { v: object | null; key: string } = { v: null, key: '' };

function render(o: LogicOut, look: Look, rh: number, k: number, key: string) {
  const v = o.view!, n = v.high.length, h = Math.round(rh * look.rows.length * k);
  img ??= document.createElement('canvas');
  if (img.width !== n || img.height !== h) { img.width = n; img.height = h; }
  const g = img.getContext('2d')!; g.setTransform(1, 0, 0, 1, 0, 0); g.clearRect(0, 0, n, h);
  const line = css('--text'), acc = css('--accent'), bad = css('--danger'), mut = css('--muted');
  g.textAlign = 'center'; g.textBaseline = 'middle';
  look.rows.forEach((r, i) => {
    const mid = (i + 0.5) * rh * k;
    if (r.pin >= 0) {
      if (!(o.mask >> r.pin & 1)) return;
      const a = Math.min(28, rh * 0.62) * k / 2, yh = Math.round(mid - a) + 0.5, yl = Math.round(mid + a) + 0.5, b = 1 << r.pin;
      g.strokeStyle = line; g.lineWidth = Math.max(1, Math.round(k)); g.beginPath();
      let y = NaN;
      for (let c = 0; c < n; c++) {
        const hi = v.high[c] & b, lo = v.low[c] & b;
        if (v.flag[c] || !(hi || lo)) { y = NaN; continue; }
        if (hi && lo) { if (isNaN(y)) g.moveTo(c + 0.5, yh); g.lineTo(c + 0.5, y === yh ? yl : yh); y = y === yh ? yl : yh; g.lineTo(c + 0.5, y === yh ? yl : yh); y = y === yh ? yl : yh; continue; }
        const to = hi ? yh : yl;
        if (isNaN(y)) g.moveTo(c, to); else if (y !== to) g.lineTo(c + 0.5, to);
        g.lineTo(c + 1, to); y = to;
      }
      g.stroke(); return;
    }
    const bh = Math.min(30, rh - 6) * k, top = Math.round(mid - bh / 2);
    if (!v.items) {   // too many to draw one by one: where data is
      const band = v.bands[r.lane ?? 0]; if (!band) return;
      for (let c = 0; c < n; c++) if (band[c]) { g.fillStyle = band[c] > 1 ? bad : acc; g.globalAlpha = 0.55; g.fillRect(c, top, 1, bh); }
      g.globalAlpha = 1; return;
    }
    for (let j = 0; j < v.items.length; j += 6) {
      const kind = v.items[j + 2];
      if (r.lane !== undefined && v.items[j + 3] !== r.lane) continue;
      const wrong = (v.items[j + 5] & ERR_BITS) !== 0 || kind === K.Fault, data = kind === K.Data || kind === K.AddrW || kind === K.AddrR || kind === K.Break || kind === K.Fault;
      const x0 = (v.items[j] - v.from) / v.per, x1 = Math.max(x0 + 1, (v.items[j + 1] - v.from) / v.per), w = x1 - x0;
      const on = look.pick !== null && look.pick === v.items[j], col = wrong ? bad : acc;
      const t = boxText(kind, v.items[j + 4], look.hex);
      g.font = `600 ${11 * k}px Barlow, sans-serif`;
      if (!data) {   // start and stop: a mark with a letter
        g.fillStyle = on ? line : mut; g.fillRect(Math.round(x0), top, Math.max(1, Math.round(k)), bh);
        if (w > 12 * k) g.fillText(t, x0 + w / 2, mid);
        continue;
      }
      if (w < 4 * k) { g.globalAlpha = on ? 1 : 0.65; g.fillStyle = on ? line : col; g.fillRect(Math.floor(x0), top, Math.max(1, Math.round(w)), bh); g.globalAlpha = 1; continue; }
      const gap = w > 12 * k ? k : 0, lw = Math.max(1, Math.round((w > 14 * k ? 2 : 1) * k));
      if (on) { g.globalAlpha = 0.28; g.fillStyle = col; g.fillRect(x0 + gap, top, w - 2 * gap, bh); g.globalAlpha = 1; }
      g.globalAlpha = on || wrong ? 1 : 0.62; g.strokeStyle = col; g.lineWidth = lw;
      g.strokeRect(Math.round(x0 + gap) + lw / 2, top + lw / 2, Math.max(1, Math.round(w - 2 * gap) - lw), bh - lw); g.globalAlpha = 1;
      if (g.measureText(t).width <= w - 7 * k) { g.fillStyle = wrong ? bad : line; g.fillText(t, x0 + w / 2, mid + 0.5 * k); }
    }
  });
  drawn = { v, key };
}

/** `t0` to `t1` across the plot. `off`: shown time is t - off. `now`: said at the right end of the axis. */
export function drawLines(cv: HTMLCanvasElement, look: Look, res: LogicOut | null, t0: number, t1: number, off: number, now: string | null, live: boolean, skin: string, wall0?: number) {
  const [g, W, H] = prep(cv), L = look.left, R = 14, pw = W - L - R, n = look.rows.length, k = cv.width / Math.max(1, W);
  g.fillStyle = css('--scope-bg'); g.fillRect(0, 0, W, H);
  if (pw < 20 || H < AXIS + 10 || !(t1 > t0)) return;
  const rh = Math.min(look.most, (H - AXIS) / n), x = (t: number) => L + (t - t0) / (t1 - t0) * pw, rule = css('--rule'), muted = css('--muted');
  g.font = FONT; g.textBaseline = 'middle'; g.lineWidth = 1;
  const ck = wall0 === undefined ? null : clockTicks(t0, t1, Math.max(2, Math.floor(pw / 110)), wall0);
  const xt = ck ? ck.t.map(t => t - off) : niceTicks(t0 - off, t1 - off, Math.max(2, Math.floor(pw / 110)));
  g.strokeStyle = rule; g.beginPath();
  for (const t of xt) { const xx = Math.round(x(t + off)) + 0.5; g.moveTo(xx, 0); g.lineTo(xx, rh * n); }
  for (let i = 1; i <= n; i++) if (i === n || look.most < 40) { const y = Math.round(rh * i) - 0.5; g.moveTo(L, y); g.lineTo(W - R, y); }
  g.stroke();
  look.rows.forEach((r, i) => {
    const y = (i + 0.5) * rh, two = !!r.sub && rh > 24;
    g.textAlign = 'left'; g.fillStyle = muted; g.fillText(r.label, 14, two ? y - 6 : y, L - 18);
    if (two) { g.fillStyle = css('--faint'); g.fillText(r.sub!, 14, y + 7, L - 18); }
  });
  // Lines read by command: a step at each reading that differs.
  const sampled = res?.mask ?? 0;
  g.save(); g.beginPath(); g.rect(L, 0, pw, rh * n); g.clip();
  if (live && snaps.t.length) {
    g.strokeStyle = css('--tr4'); g.lineWidth = 1.5; g.beginPath();
    look.rows.forEach((r, i) => {
      if (r.pin < 0 || sampled >> r.pin & 1) return;
      const mid = (i + 0.5) * rh, a = Math.min(28, rh * 0.62) / 2;
      let y = NaN, last = NaN;
      for (let j = 0; j < snaps.t.length; j++) {
        const t = snaps.t[j]; if (t < t0 - 1 || t > t1 + 1) continue;
        const to = snaps.v[j] >> r.pin & 1 ? mid - a : mid + a;
        if (!(t - last < 1)) { g.moveTo(x(t), to); } else if (to !== y) { g.lineTo(x(t), y); g.lineTo(x(t), to); }
        else if (j === snaps.t.length - 1 || snaps.t[j + 1] - t >= 1) g.lineTo(x(t), y);
        y = to; last = t;
      }
    });
    g.stroke();
  }
  if (res?.view) {
    const key = `${rh}|${k}|${look.hex}|${look.pick}|${skin}|${look.rows.map(r => `${r.pin}${r.lane}`).join()}`;
    if (drawn.v !== res.view || drawn.key !== key) render(res, look, rh, k, key);
    const v = res.view, a = x(v.from / SPS), w = v.high.length * v.per / SPS / (t1 - t0) * pw;
    g.imageSmoothingEnabled = false;
    // One column is one screen dot when the size has not changed since: then it sits on whole dots.
    const same = Math.abs(w * k - v.high.length) < 2;
    if (!img!.width || !img!.height) { /* no line is shown: a canvas of size 0 cannot be copied */ }
    else if (same) g.drawImage(img!, Math.round(a * k) / k, 0, v.high.length / k, img!.height / k); else g.drawImage(img!, a, 0, w, img!.height / k);
    // Samples lost: the same red tick as on the plot.
    g.fillStyle = css('--danger');
    for (let c = 0; c < v.flag.length; c++) if (v.flag[c] & 1) g.fillRect(a + (c / v.flag.length) * w, 0, 1.5, 4);
  }
  g.restore();
  g.fillStyle = css('--faint'); g.textAlign = 'left';
  if (res && (!live || res.mask)) look.rows.forEach((r, i) => { if (r.pin >= 0 && !(sampled >> r.pin & 1) && !(live && snaps.t.length && snaps.t[snaps.t.length - 1] > t0)) g.fillText('Not sampled', L + 8, (i + 0.5) * rh); });
  const by = Math.min(H, rh * n + AXIS) - AXIS / 2, labs = ck ? ck.labels : tickLabels(xt, 's'), nl = now ? L + pw - g.measureText(now).width : Infinity;
  let end = -Infinity; g.textAlign = 'center'; g.fillStyle = muted;
  xt.forEach((t, i) => {
    const w = g.measureText(labs[i]).width, lx = Math.min(Math.max(x(t + off), L + w / 2), L + pw - w / 2);
    if (lx - w / 2 < end + 8 || lx + w / 2 > nl - 8) return;
    g.fillText(labs[i], lx, by); end = lx + w / 2;
  });
  if (now) { g.fillStyle = css('--text'); g.textAlign = 'right'; g.fillText(now, L + pw, by); }
}
