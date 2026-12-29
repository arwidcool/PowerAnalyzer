// The logic lines on screen, on the time of the plot above. Pointed at: the level of every line and the length of the pulse
// under the pointer. Wheel, drag and double-click as in the plot; a click selects the pulse, or picks what was decoded.
import { useEffect, useRef } from 'preact/hooks';
import { effect } from '@preact/signals';
import type { Tab } from '@/state/capture';
import { setView } from '@/state/capture';
import { hold, liveJump } from '@/state/view';
import { frameTick, nowS, SPS } from '@/state/stream';
import { themeId } from '@/state/ui';
import { pointerAt } from '@/state/pointer';
import { mainSel, originOf } from '@/state/sel';
import { isDrag, wheelK } from '@/state/plotmath';
import { inTurn } from '@/state/turns';
import { clockOn, liveClock, plotClock, timeText, zeroOf } from '@/state/clock';
import { clockText } from '@/state/clocktext';
import { dec, port } from '@/state/logic';
import { fineCols, newest, shown, useLogic } from '@/state/logicrun';
import { messages, type BusMsg } from '@/state/busmsg';
import { pulseAt, type Pulse } from '@/state/logicview';
import { drawLines, drawPointer, rowHeight, RIGHT, type Look, type Row } from './logicdraw';
import { fontTick, prep, useCanvasSize } from './plot';
import { zoomBy } from './plotNav';
import { showSpan } from './SelTool';
import { dropStretch, selectStretch } from './stretch';

export interface Where { span: () => [number, number] | null; tab: Tab | null; follow: boolean }
const NONE: BusMsg[] = [];
/** How often an end that is not in sight yet is looked for again, ms. */
const AGAIN = 300;

/** The messages of the list, and what was read since the list was made. */
let kept: { res: unknown; msgs: unknown; out: BusMsg[] } = { res: null, msgs: null, out: NONE };
function withNewest(msgs: BusMsg[]): BusMsg[] {
  const res = newest.res; if (kept.res === res && kept.msgs === msgs) return kept.out;
  const it = res?.out.view?.items, hex = dec.peek().show === 'hex', bus = dec.peek().proto;
  let out = msgs;
  if (it?.length) {
    if (!msgs.length || it[0] < msgs[0].t0 - 1) out = messages(bus, it, res!.out.last, hex);   // older than the list goes back
    else {
      const end = msgs.reduce((m, q) => Math.max(m, q.z), 0); let i = 0; while (i < it.length && it[i] <= end) i += 6;
      if (i < it.length) out = [...msgs, ...messages(bus, it.subarray(i), res!.out.last, hex)];
    }
  }
  kept = { res, msgs, out };
  return out;
}

export function Traces({ w, rows, most, left, pick = null, msgs = NONE, onPick }: { w: Where; rows: Row[]; most: number; left: number; pick?: [number, number] | null; msgs?: BusMsg[]; onPick?: (sample: number, lane: number) => void }) {
  const cv = useRef<HTMLCanvasElement>(null), over = useRef<HTMLCanvasElement>(null), size = useCanvasSize(cv), tab = w.tab?.id ?? 0;
  useLogic(w.tab, w.span, w.follow, () => ((cv.current?.clientWidth || 600) - left - RIGHT) * (size.k || 1));
  const at = useRef<{ x: number; y: number } | null>(null), pulse = useRef<Pulse | null>(null), ask = useRef({ busy: false, at: 0, key: '' });
  const now = useRef(() => {}), point = useRef(() => {});
  const resNow = () => (newest.res?.tab === tab ? newest.res.out : null);
  const look = (): Look => ({ rows, hex: dec.peek().show === 'hex', most, left, pick, bus: dec.peek().proto, msgs: rows.some(r => r.pin < 0) ? withNewest(msgs) : NONE });
  now.current = () => {
    const v = w.span(); if (!cv.current || !v) return;
    const off = w.tab ? zeroOf(w.tab) : v[1], s = mainSel.peek();
    drawLines(cv.current, look(), resNow(), v[0], v[1], off, w.tab ? null : clockOn.value ? clockText(liveClock.at(v[1]), 2) : `${v[1].toFixed(2)} s`, !w.tab, `${themeId.peek()}${fontTick.peek()}`, plotClock(tab, v[0]), s && s.tab === tab ? [s.t0, s.t1] : null);
    point.current();
  };
  /** The time and the row pointed at, here or in the plot. */
  const spot = (): { t: number; row: number } | null => {
    const v = w.span(), c = cv.current; if (!v || !c) return null;
    if (at.current) { const f = (at.current.x - left) / (c.clientWidth - left - RIGHT); return f < 0 || f > 1 ? null : { t: v[0] + f * (v[1] - v[0]), row: Math.floor(at.current.y / rowHeight(look(), c.clientHeight)) }; }
    const p = pointerAt.peek(); return p && !p.lines && p.tab === tab ? { t: v[0] + p.f * (v[1] - v[0]), row: -1 } : null;
  };
  const measure = (s: number, pin: number) => {
    const v = resNow()?.view, p = pulse.current, open = !p || p.a === null || p.b === null || p.c === null;
    const same = p && p.pin === pin && (p.a === null || s >= p.a) && (p.b === null || s < p.b);
    if (!v || !(resNow()!.mask >> pin & 1)) { pulse.current = null; return; }
    if (!same) pulse.current = null;
    const t = performance.now(), key = `${pin}|${Math.floor(s)}|${v.from}|${v.per}`;
    // The same place in the same picture gives the same answer.
    if (ask.current.busy || (same && (!open || t - ask.current.at < AGAIN)) || key === ask.current.key) return;
    ask.current = { busy: true, at: t, key };
    pulseAt(v, pin, s, (from, n) => fineCols(w.tab, from, n)).then(r => { pulse.current = r; }, () => { pulse.current = null; }).finally(() => { ask.current.busy = false; setTimeout(() => point.current(), 30); });
  };
  point.current = () => {
    const v = w.span(), c = over.current; if (!v || !c) return;
    const p = spot(), l = look(), pin = p && p.row >= 0 ? rows[p.row]?.pin ?? -1 : -1;
    if (p && pin >= 0) measure(p.t * SPS, pin);
    drawPointer(c, l, resNow(), v[0], v[1], p?.t ?? null, p?.row ?? -1, pulse.current, !w.tab, p ? timeText(tab, p.t, s => `${s.toFixed(6)} s`, 1e-6) : '');
  };
  const on = useRef<number | null>(null);
  useEffect(() => {
    if (on.current === tab || !cv.current || !size.w) { now.current(); return; }
    // another recording: a task of its own, empty until then
    prep(cv.current)[0].clearRect(0, 0, size.w, size.h);
    return inTurn(() => { on.current = tab; now.current(); });
  });
  useEffect(() => { if (!w.follow) return; return effect(() => { frameTick.value; now.current(); }); }, [w.follow]);
  useEffect(() => { let first = true; return effect(() => { pointerAt.value; if (first) { first = false; return; } point.current(); }); }, []);
  useEffect(() => () => { if (pointerAt.peek()?.lines) pointerAt.value = null; }, []);
  void shown.value.res; void themeId.value; void fontTick.value; void port.value; void clockOn.value; void mainSel.value;

  const place = (e: MouseEvent) => { const r = cv.current!.getBoundingClientRect(); return { x: e.clientX - r.left, y: e.clientY - r.top, pw: r.width - left - RIGHT }; };
  const move = (e: PointerEvent) => {
    const p = place(e), f = (p.x - left) / p.pw;
    at.current = e.buttons ? null : p;
    pointerAt.value = f >= 0 && f <= 1 && !e.buttons ? { tab, f, lines: true } : null;
  };
  const leave = () => { at.current = null; pointerAt.value = null; point.current(); };
  const wheel = (e: WheelEvent) => { if (e.altKey) return; e.preventDefault(); move(e as unknown as PointerEvent); zoomBy(wheelK(e.deltaY)); };
  /** A click: the pulse under it becomes the selection. On decoded bytes: the item is picked. */
  const click = (e: PointerEvent) => {
    at.current = place(e); const p = spot(); if (!p) return;
    const r = rows[p.row], q = pulse.current;
    if (r && r.pin < 0) { onPick?.(p.t * SPS, r.lane ?? 0); return; }
    if (r && q && q.pin === r.pin && q.a !== null && q.b !== null && p.t * SPS >= q.a && p.t * SPS < q.b) selectStretch(tab, q.a / SPS, q.b / SPS); else dropStretch(tab);
  };
  const down = (e: PointerEvent) => {
    const v = w.span(), g = place(e); if (!v || g.x < left) return;
    if (e.button === 1) e.preventDefault();
    const pan = e.button === 1 || e.button === 2 || e.shiftKey || e.ctrlKey, len = v[1] - v[0], W = (e.currentTarget as HTMLElement).ownerDocument.defaultView!;
    const tAt = (x: number) => v[0] + Math.min(1, Math.max(0, (x - left) / g.pw)) * len;
    let moved = false;
    const mv = (m: PointerEvent) => {
      const n = place(m);
      if (!moved && !isDrag(n.x - g.x, n.y - g.y)) return;
      if (!moved && !pan && !w.tab && !hold.peek()) liveJump.value = { t1: v[1], w: len, pan: true };   // the view stays under the pointer
      moved = true;
      if (!pan) { const a = tAt(g.x), b = tAt(n.x); if (a !== b) mainSel.value = { tab, t0: Math.min(a, b), t1: Math.max(a, b), o: originOf(tab) }; return; }
      const t1 = v[1] - (n.x - g.x) / g.pw * len;
      if (w.tab) showSpan(tab, t1 - len, t1); else liveJump.value = { t1: Math.min(nowS(), t1), w: len, pan: true };
    };
    const up = (u: PointerEvent) => { W.removeEventListener('pointermove', mv); W.removeEventListener('pointerup', up); if (!moved && u.button === 0 && !pan) click(u); };
    W.addEventListener('pointermove', mv); W.addEventListener('pointerup', up);
  };
  const back = () => { if (w.tab) setView(w.tab.id, [w.tab.cap.t0, w.tab.cap.t1]); else hold.value = false; };
  return (
    <div class="plot lgcv"><canvas ref={cv}></canvas>
      <canvas ref={over} class="lgover" aria-label="Logic lines" onPointerMove={move as never} onPointerLeave={leave} onWheel={wheel as never} onPointerDown={down as never} onDblClick={back} onContextMenu={e => e.preventDefault()}></canvas></div>
  );
}
