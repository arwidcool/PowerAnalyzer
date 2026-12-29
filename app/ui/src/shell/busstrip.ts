// The strip for the logic port in the plot: what was said on it, at its time, under the traces. Close in every byte has its
// box, further out a message is one box with its text, or a mark with the text beside it.
import { css } from './plot';
import type { BusMsg } from '@/state/busmsg';
import { charText, hex2, ERR_BITS, K, LOGIC_SPS, PROTOS, type Proto } from '@/state/logicmath';

/** Height of a row. Each bus that said something has its own rows. */
const ROW = 17;
const LANES: Record<Proto, string[]> = { UART: ['TX', 'RX'], SPI: ['MOSI', 'MISO'], I2C: ['I2C'] };
export type BusRows = { names: string[]; first: Partial<Record<Proto, number>> };
export function busRows(m: BusMsg[], now?: Proto): BusRows {
  const names: string[] = [], first: Partial<Record<Proto, number>> = {};
  for (const p of PROTOS) if (p === now || m.some(q => q.bus === p)) { first[p] = names.length; names.push(...LANES[p]); }
  return { names, first };
}
export const busHeight = (r: BusRows) => Math.max(1, r.names.length) * ROW;
/** Messages are in order of their start: the first that begins at sample `s` or later. */
function firstAt(m: BusMsg[], s: number): number {
  let a = 0, b = m.length;
  while (a < b) { const c = (a + b) >> 1; if (m[c].t0 < s) a = c + 1; else b = c; }
  return a;
}
const boxText = (k: number, v: number, hex: boolean) => (k === K.Data ? (hex ? hex2(v) : charText(v)) : k === K.AddrW ? `${hex2(v)} W` : k === K.AddrR ? `${hex2(v)} R` : k === K.Break ? 'Break' : k === K.Fault ? '?' : '');

/** One lane by itself, `h` high: the logic lines draw it under its signal. `pick`: first and last sample of what is picked. */
export interface One { lane: number; h: number; pick: [number, number] | null }
/** `x`, `y`, `w`: the strip on the canvas. */
export function drawBus(g: CanvasRenderingContext2D, m: BusMsg[], rows: BusRows, t0: number, t1: number, x: number, y: number, w: number, hex: boolean, one?: One) {
  const s0 = t0 * LOGIC_SPS, per = (t1 - t0) * LOGIC_SPS / w, at = (s: number) => x + (s - s0) / per;
  const color = [css('--accent'), css('--tr4')], bad = css('--danger'), text = css('--text'), bg = css('--scope-bg');
  const h = one?.h ?? ROW, free = rows.names.map(() => x), last = rows.names.map(() => -9);   // per lane: where a text may begin, the last mark
  g.save(); g.beginPath(); g.rect(x, y, w, h * rows.names.length); g.clip(); g.textBaseline = 'middle'; g.font = `600 ${one ? 11 : 10}px Barlow, sans-serif`;
  /** Row of a lane, -1: not drawn here. */
  const rowOf = (r0: number, l: number) => (!one ? r0 + l : l === one.lane ? 0 : -1);
  const box = (a: number, b: number, r: number, l: number, name: string, wrong: boolean, on = false) => {
    const top = y + r * h + 1, hh = h - 2, ww = Math.max(2, b - a);
    g.fillStyle = g.strokeStyle = wrong ? bad : color[l];
    if (ww < 5) { g.fillRect(a, top, ww, hh); return; }
    g.globalAlpha = on ? 0.6 : 0.25; g.fillRect(a, top, ww, hh); g.globalAlpha = 1;
    g.lineWidth = 1; g.strokeRect(a + 0.5, top + 0.5, ww - 1, hh - 1);
    const from = Math.max(a, x), to = Math.min(a + ww, x + w);
    if (name && to - from >= g.measureText(name).width + 3) { g.fillStyle = text; g.textAlign = 'center'; g.fillText(name, (from + to) / 2, top + hh / 2 + 0.5); }
  };
  const cut = (s: string, room: number) => {
    if (g.measureText(s).width <= room) return s;
    let a = 0, b = Math.min(s.length, 400);
    while (a < b) { const c = (a + b + 1) >> 1; if (g.measureText(`${s.slice(0, c)}…`).width <= room) a = c; else b = c - 1; }
    return a ? `${s.slice(0, a)}…` : '';
  };
  // A long message can begin before the view: some before it are looked at too.
  for (let i = Math.max(0, firstAt(m, s0) - 200); i < m.length && m[i].t0 < s0 + per * w; i++) {
    const q = m[i]; if (q.t1 < s0) continue;
    const r0 = rows.first[q.bus]; if (r0 === undefined) continue;
    const a = at(q.t0), b = at(q.t1), n = q.b ? q.b.length / 6 / (q.bus === 'SPI' ? 2 : 1) : 0;
    if (q.b && n && (b - a) / n >= 12) {   // room for every byte
      for (let j = 0; j < q.b.length; j += 6) {
        const k = q.b[j + 2], l = q.bus === 'I2C' ? 0 : q.b[j + 3], u = at(q.b[j]), v = at(q.b[j + 1]);
        if (v < x || u > x + w) continue;
        const r = rowOf(r0, l); if (r < 0) continue;
        if (k === K.Start || k === K.Restart || k === K.Stop) {
          g.fillStyle = text; g.fillRect(Math.round(u), y + r * h + 1, 1, h - 2);
          if (one && v - u > 12) { g.textAlign = 'center'; g.fillText(k === K.Start ? 'S' : k === K.Restart ? 'Sr' : 'P', (u + v) / 2, y + r * h + h / 2 + 0.5); }
          continue;
        }
        box(u, v, r, l, boxText(k, q.b[j + 4], hex || (!one && q.bus !== 'UART')), (q.b[j + 5] & ERR_BITS) !== 0 || k === K.Fault, !!one?.pick && q.b[j] > one.pick[0] - 1 && q.b[j] < one.pick[1]);
      }
      for (const l of q.bus === 'UART' ? [q.lane] : q.bus === 'SPI' ? [0, 1] : [0]) { const r = rowOf(r0, l); if (r >= 0) free[r] = Math.max(free[r], b + 3); }
      continue;
    }
    const lanes: [number, string][] = q.bus === 'SPI' ? [[0, /MOSI ([0-9A-F? ]*)/.exec(q.text)?.[1].trim() ?? ''], [1, /MISO ([0-9A-F? ]*)/.exec(q.text)?.[1].trim() ?? '']] : [[q.bus === 'UART' ? q.lane : 0, q.text]];
    for (const [l, s] of lanes) {
      const r = rowOf(r0, l), on = !!one?.pick && one.pick[0] < q.t1 && one.pick[1] > q.t0;
      if (r < 0 || !s || (a - last[r] < 1 && b - a < 2)) continue;   // as many marks as there are pixels
      last[r] = a;
      const from = Math.max(a, x), to = Math.min(b, x + w);
      let next = x + w;   // beside it, up to the next message of this lane
      for (let j = i + 1; j < m.length && j < i + 50; j++) if (m[j].bus === q.bus && (q.bus !== 'UART' || m[j].lane === l)) { next = Math.min(next, at(m[j].t0)); break; }
      // Inside when all of it fits there or there is less room beside it.
      const p = Math.max(free[r], a + 5, b + 3), full = g.measureText(s).width, inside = to - from - 4;
      if (inside >= full || (inside >= 20 && inside >= next - p - 4)) { box(a, b, r, l, cut(s, inside), !!q.err, on); free[r] = b + 3; continue; }
      box(a, b, r, l, '', !!q.err, on);
      const t = next - p > 18 ? cut(s, next - p - 4) : '';
      if (!t) continue;
      const top = y + r * h, tw = g.measureText(t).width;
      g.globalAlpha = 0.7; g.fillStyle = bg; g.fillRect(p - 1, top + 1, tw + 2, h - 2); g.globalAlpha = 1;
      g.fillStyle = q.err ? bad : text; g.textAlign = 'left'; g.fillText(t, p, top + h / 2 + 0.5);
      free[r] = p + tw + 6;
    }
  }
  g.restore();
}
