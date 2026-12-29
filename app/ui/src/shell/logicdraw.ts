// Drawing of the logic lines with the decoded bytes under them, and of what the pointer shows. The lines of one result are
// drawn once on a canvas of their own, then put on screen every frame at the place the time now has.
import { css, niceTicks, prep, tickLabels } from './plot';
import { clockTicks } from '@/state/clocktext';
import { SPS } from '@/state/stream';
import { pulsed, snaps } from '@/state/logic';
import type { Proto } from '@/state/logicmath';
import { colLevel, gapText, pulseText, type Pulse } from '@/state/logicview';
import type { BusMsg } from '@/state/busmsg';
import { drawBus } from './busstrip';
import type { LogicOut } from '@/engine/lab/protocol';

export interface Row { label: string; /** Line drawn, or -1 for decoded bytes. */ pin: number; lane?: number; sub?: string }
export const AXIS = 20, RIGHT = 14;
const FONT = '500 10px Barlow, sans-serif';

export interface Look { rows: Row[]; hex: boolean; /** Row height at most. */ most: number; left: number; /** First and last sample of what is picked in the list. */ pick: [number, number] | null; bus: Proto; msgs: BusMsg[] }
export const rowHeight = (look: Look, H: number) => Math.min(look.most, (H - AXIS) / Math.max(1, look.rows.length));
/** Half the height of a trace. */
const half = (rh: number) => Math.min(26, rh * 0.62) / 2;
let img: HTMLCanvasElement | null = null, drawn: { v: object | null; key: string } = { v: null, key: '' };

function render(o: LogicOut, look: Look, rh: number, k: number, key: string) {
  const v = o.view!, n = v.high.length, h = Math.round(rh * look.rows.length * k);
  img ??= document.createElement('canvas');
  if (img.width !== n || img.height !== h) { img.width = n; img.height = h; }
  const g = img.getContext('2d')!; g.setTransform(1, 0, 0, 1, 0, 0); g.clearRect(0, 0, n, h);
  const line = css('--text'), acc = css('--accent'), bad = css('--danger');
  look.rows.forEach((r, i) => {
    const mid = (i + 0.5) * rh * k;
    if (r.pin >= 0) {
      if (!(o.mask >> r.pin & 1)) return;
      const a = half(rh) * k, yh = Math.round(mid - a) + 0.5, yl = Math.round(mid + a) + 0.5, b = 1 << r.pin;
      // The time a line is high is filled: high and low read without the other one in sight.
      g.fillStyle = line; g.globalAlpha = 0.16;
      for (let c = 0; c < n;) { if (v.flag[c] || !(v.high[c] & b)) { c++; continue; } const c0 = c; while (c < n && !v.flag[c] && v.high[c] & b) c++; g.fillRect(c0, yh, c - c0, yl - yh); }
      g.globalAlpha = 1;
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
    if (v.items) return;
    // too many to draw one by one: where data is
    const bh = (rh - 6) * k, top = Math.round(mid - bh / 2), band = v.bands[r.lane ?? 0]; if (!band) return;
    for (let c = 0; c < n; c++) if (band[c]) { g.fillStyle = band[c] > 1 ? bad : acc; g.globalAlpha = 0.55; g.fillRect(c, top, 1, bh); }
    g.globalAlpha = 1;
  });
  drawn = { v, key };
}

/** `t0` to `t1` across the plot. `off`: shown time is t - off. `now`: said at the right end of the axis. `sel`: the selection. */
export function drawLines(cv: HTMLCanvasElement, look: Look, res: LogicOut | null, t0: number, t1: number, off: number, now: string | null, live: boolean, skin: string, wall0: number | undefined, sel: [number, number] | null) {
  const [g, W, H] = prep(cv), L = look.left, R = RIGHT, pw = W - L - R, n = look.rows.length, k = cv.width / Math.max(1, W);
  g.fillStyle = css('--scope-bg'); g.fillRect(0, 0, W, H);
  if (pw < 20 || H < AXIS + 10 || !(t1 > t0)) return;
  const rh = rowHeight(look, H), x = (t: number) => L + (t - t0) / (t1 - t0) * pw, rule = css('--rule'), muted = css('--muted');
  g.font = FONT; g.textBaseline = 'middle'; g.lineWidth = 1;
  const ck = wall0 === undefined ? null : clockTicks(t0, t1, Math.max(2, Math.floor(pw / 110)), wall0);
  const xt = ck ? ck.t.map(t => t - off) : niceTicks(t0 - off, t1 - off, Math.max(2, Math.floor(pw / 110)));
  if (sel && sel[1] > t0 && sel[0] < t1) { const a = Math.max(L, x(sel[0])), b = Math.min(L + pw, x(sel[1])); g.fillStyle = css('--accent'); g.globalAlpha = 0.18; g.fillRect(a, 0, Math.max(1, b - a), rh * n); g.globalAlpha = 1; }
  g.strokeStyle = rule; g.beginPath();
  for (const t of xt) { const xx = Math.round(x(t + off)) + 0.5; g.moveTo(xx, 0); g.lineTo(xx, rh * n); }
  look.rows.forEach((r, i) => { if (i && !(r.pin < 0)) { const y = Math.round(rh * i) - 0.5; g.moveTo(0, y); g.lineTo(W - R, y); } });
  g.moveTo(L, Math.round(rh * n) - 0.5); g.lineTo(W - R, Math.round(rh * n) - 0.5);
  g.stroke();
  look.rows.forEach((r, i) => {
    const y = (i + 0.5) * rh;
    g.textAlign = 'left'; g.fillStyle = r.pin < 0 ? muted : css('--text'); g.fillText(r.label, 8, y);
    if (r.sub) { const w = g.measureText(r.label).width; g.fillStyle = muted; g.fillText(r.sub, 14 + w, y, Math.max(1, L - w - 20)); }
  });
  const sampled = res?.mask ?? 0;
  g.save(); g.beginPath(); g.rect(L, 0, pw, rh * n); g.clip();
  // Lines read by command: a step at each reading that differs.
  if (live && snaps.t.length) {
    const c = css('--tr4'), a = half(rh);
    g.lineWidth = 1.5;
    look.rows.forEach((r, i) => {
      if (r.pin < 0 || sampled >> r.pin & 1) return;
      const mid = (i + 0.5) * rh;
      let from = NaN, last = NaN, was = 0;
      const draw = (to: number) => {   // one stretch at one level
        if (isNaN(from)) return;
        const y = was ? mid - a : mid + a, x0 = x(from), x1 = x(to);
        if (was) { g.fillStyle = c; g.globalAlpha = 0.14; g.fillRect(x0, mid - a, x1 - x0, 2 * a); g.globalAlpha = 1; }
        g.strokeStyle = c; g.beginPath(); g.moveTo(x0, y); g.lineTo(x1, y); g.stroke();
      };
      for (let j = 0; j < snaps.t.length; j++) {
        const t = snaps.t[j]; if (t < t0 - 1 || t > t1 + 1) continue;
        const v = snaps.v[j] >> r.pin & 1;
        if (!(t - last < 1.5)) { draw(last); from = t; was = v; }
        else if (v !== was) { draw(t); g.strokeStyle = c; g.beginPath(); g.moveTo(x(t), mid - a); g.lineTo(x(t), mid + a); g.stroke(); from = t; was = v; }
        last = t;
      }
      draw(Math.min(t1, last + 0.6));
      for (const p of pulsed) {
        if (p.pin !== r.pin || p.t < t0 - 1 || p.t > t1) continue;
        const x0 = x(p.t), wide = Math.max(2, p.us / 1e6 / (t1 - t0) * pw);
        g.fillStyle = css('--accent'); g.fillRect(x0, mid - a, wide, 2 * a);
        g.font = '600 10px Barlow, sans-serif'; g.textAlign = 'left'; g.fillStyle = css('--text'); g.fillText(gapText(p.us / 1e6), x0 + wide + 4, mid + 0.5);
      }
    });
  }
  if (res?.view) {
    const key = `${rh}|${k}|${skin}|${look.rows.map(r => `${r.pin}${r.lane}`).join()}`;
    if (drawn.v !== res.view || drawn.key !== key) render(res, look, rh, k, key);
    const v = res.view, a = x(v.from / SPS), w = v.high.length * v.per / SPS / (t1 - t0) * pw;
    g.imageSmoothingEnabled = false;
    // One column is one screen dot when the size has not changed since: then it sits on whole dots.
    const same = Math.abs(w * k - v.high.length) < 2;
    if (!img!.width || !img!.height) { /* no line is shown: a canvas of size 0 cannot be copied */ }
    else if (same) g.drawImage(img!, Math.round(a * k) / k, 0, v.high.length / k, img!.height / k); else g.drawImage(img!, a, 0, w, img!.height / k);
    if (v.items) look.rows.forEach((r, i) => {
      if (r.pin < 0) drawBus(g, look.msgs, { names: [''], first: { [look.bus]: 0 } }, t0, t1, L, i * rh + 2, pw, look.hex, { lane: r.lane ?? 0, h: rh - 4, pick: look.pick });
    });
    // Samples lost: the same red tick as on the plot.
    g.fillStyle = css('--danger');
    for (let c = 0; c < v.flag.length; c++) if (v.flag[c] & 1) g.fillRect(a + (c / v.flag.length) * w, 0, 1.5, 4);
  }
  g.restore();
  g.font = FONT; g.textBaseline = 'middle'; g.fillStyle = css('--faint'); g.textAlign = 'left';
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

/** Level of a line at `t`: from the samples, else from the readings by command. Null: not known. */
export function levelAt(res: LogicOut | null, pin: number, t: number, live: boolean): boolean | null {
  if (res?.view && res.mask >> pin & 1) { const l = colLevel(res.view, pin, Math.floor((t * SPS - res.view.from) / res.view.per)); return l < 0 || l === 2 ? null : l === 1; }
  if (!live) return null;
  let a = 0, b = snaps.t.length; while (a < b) { const m = (a + b) >> 1; if (snaps.t[m] <= t) a = m + 1; else b = m; }
  return a && t - snaps.t[a - 1] < 1.5 ? !!(snaps.v[a - 1] >> pin & 1) : null;
}
/** The pointer: a line through every row with the level there, and the length of the pulse under it. `row` -1: pointed at in the plot. */
export function drawPointer(cv: HTMLCanvasElement, look: Look, res: LogicOut | null, t0: number, t1: number, t: number | null, row: number, p: Pulse | null, live: boolean, time: string) {
  const [g, W, H] = prep(cv), L = look.left, pw = W - L - RIGHT, n = look.rows.length;
  g.clearRect(0, 0, W, H);
  if (t === null || t < t0 || t > t1 || pw < 20) return;
  const rh = rowHeight(look, H), x = (s: number) => L + (s - t0) / (t1 - t0) * pw, px = Math.round(x(t)) + 0.5, bg = css('--raised'), text = css('--text'), muted = css('--muted');
  g.strokeStyle = muted; g.lineWidth = 1; g.setLineDash([3, 3]); g.beginPath(); g.moveTo(px, 0); g.lineTo(px, rh * n); g.stroke(); g.setLineDash([]);
  g.font = '600 11px Barlow, sans-serif'; g.textBaseline = 'middle'; g.textAlign = 'left';
  const tag = (s: string, y: number, c: string, solid: boolean) => {
    const w = g.measureText(s).width + 10, h = Math.min(18, rh - 2), at = Math.max(L, px + 6 + w <= W - RIGHT ? px + 6 : px - 6 - w >= L ? px - 6 - w : W - RIGHT - w);
    if (solid) { g.fillStyle = bg; g.fillRect(at, y - h / 2, w, h); g.strokeStyle = css('--rule'); g.strokeRect(at + 0.5, y - h / 2 + 0.5, w - 1, h - 1); }
    g.fillStyle = c; g.fillText(s, at + 5, y + 0.5);
  };
  look.rows.forEach((r, i) => {
    if (r.pin < 0) return;
    const l = levelAt(res, r.pin, t, live), y = (i + 0.5) * rh;
    if (i !== row) { if (l !== null) tag(l ? 'High' : 'Low', y, muted, true); return; }
    if (p && p.pin === r.pin && p.a !== null && p.b !== null) {
      const a = Math.max(L, x(p.a / SPS)), b = Math.min(L + pw, x(p.b / SPS)), top = i * rh + 1, h = rh - 3;
      g.strokeStyle = css('--accent'); g.lineWidth = 1.5; g.strokeRect(a, top, Math.max(2, b - a), h); g.lineWidth = 1;
    }
    const s = p && p.pin === r.pin ? pulseText(p) : l === null ? '' : l ? 'High' : 'Low';
    if (s) tag(s, y, text, true);
  });
  g.font = FONT; const w = g.measureText(time).width + 8, ax = Math.min(Math.max(px - w / 2, L), L + pw - w), by = Math.min(H, rh * n + AXIS) - AXIS / 2;
  g.fillStyle = bg; g.fillRect(ax, by - 8, w, 16); g.fillStyle = text; g.textAlign = 'center'; g.fillText(time, ax + w / 2, by);
}
