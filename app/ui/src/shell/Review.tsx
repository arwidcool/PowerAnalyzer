// Review of one capture, from the approved mockup screen 02 (review): main plot with cursors A and B, the whole
// record as an overview strip under it, and the right pane with the cursors, the span between them and the record.
// Every value comes from the capture's rows, which the engine made from every raw sample (min, max and mean per
// block); totals over the whole record come from the engine itself.
import { samplesOf } from '../state/samplecount';
import { AxisHandles } from './YScale';
import { useEffect, useMemo, useRef, useState } from 'preact/hooks';
import type { ComponentChildren } from 'preact';
import { withPulse } from './pulseTip';
import { drawPlot, prep, plotFixed, gapYs, paneTops, columns, css, timeAt, L, R, useCanvasSize, fontTick, renderTip, logRange, plotCached, hoverPlot } from './plot';
import { weights, minPx, floorPx, plotNeed, rangeOn, rangeSize, RANGE_PX } from '@/state/trackh';
import { TrackHandles } from './Tracks';
import { PlotMarks, checkLevels } from './PlotMarks';
import { dock } from '@/state/view';
import { checks } from '@/state/analysis';
import { themeId, openMenu, showToast } from '@/state/ui';
import { clickClears } from '@/state/units';
import { PlotMenu } from './PlotMenu';
import { eng, engParts, span, fmtT, parseSpan } from './format';
import { setView, type Tab } from '@/state/capture';
import { SPS, type windowCols } from '@/state/stream';
import { checkViews } from '@/state/pyramid';
import { tracks } from '@/state/view';
import { mainSel, toolSel, activeSel, selAt } from '@/state/sel';
import { refKey, refTick, refList, refsFor, refSeries, refsHidden, withRefs, logWith, alignDrag, dragRef, moveRef } from '@/state/refs';
import { yScale, yKey, yRange, yShown, isFixed } from '@/state/yscale';
import { clockOn, plotClock, timeText, zeroOf } from '@/state/clock';
import { startedOf } from '@/state/clocktext';
import { MarkLayer } from './MarkLayer';
import { leastOf, pointer, setWindow } from './plotNav';
import { SNAP_PX, snapper } from '@/state/snap';
import { RefPanel, RefChips } from './Refs';
import { SelPanel, SelLayer, BatteryPanel } from './Selections';
import { inColumn } from './Arrange';
import { Part } from './Part';
import { rawRev } from '@/state/rawzoom';
import { layPicked } from '@/state/recview';
import { liveAvg, liveRate } from '@/state/stream';
import { Glide } from '@/state/glide';
import { AutoScale } from '@/state/autoscale';
import { fitScale, leastHeight, inside, isDrag, NO_DATA, scaleSpan, wheelK, zoomAbout } from '@/state/plotmath';
import { ViewLists } from './LiveView';
import { withRaw } from '@/state/peakmath';
import { peakMode } from '@/state/peaks';
import { PeakBars } from './PeakBar';
import { CursorRead, WinButtons } from './PlotBar';
import { cursorMode, gapsOn, ownOn, relaysOn } from '@/state/view';
import { shownGaps } from '@/state/gapkind';
import { useLab } from '@/engine/lab/client';
import { inTurn } from '@/state/turns';
import { recName } from '@/state/recname';

const RANGES = ['LOW', 'MID', 'HIGH'];

/** Main plot draws and the last one's time in ms (columns and canvas), read by the timing checks. */
export const plotTimes: { draws: number; ms: number; own?: number[][]; mem?: { rows: number; pyramid: number }; win?: { t0: number; t1: number; w: ReturnType<Tab['cap']['cols']> }; verify?: (views: number) => ReturnType<typeof checkViews> } = { draws: 0, ms: 0 };
(globalThis as { __paPlot?: typeof plotTimes }).__paPlot = plotTimes;

/** Cursors per tab, kept while the tab is open. */
const cursorsOf = new Map<number, [number | null, number | null]>();

const newGlides = (id: number, key: string) => ({ id, key, auto: {} as Record<string, AutoScale>, I: new Glide(), L: new Glide(), V: new Glide(), P: new Glide() });
export function ReviewCenter({ tab, logI, onLogI, chip }: { tab: Tab; logI: boolean; onLogI: () => void; chip?: ComponentChildren }) {
  const main = useRef<HTMLCanvasElement>(null), over = useRef<HTMLCanvasElement>(null);
  const cap = tab.cap, [v0, v1] = tab.view;
  const start = (): [number | null, number | null] => cursorsOf.get(tab.id) ?? [tab.mark, null];
  const [menu, setMenu] = useState<{ x: number; y: number; px: number } | null>(null);
  const [box, setBox] = useState<[number, number, number, number] | null>(null), [txt, setTxt] = useState('');
  /** What the plot shows, for its menu. */
  const shownRef = useRef<{ t0: number; t1: number; w: ReturnType<typeof windowCols> } | null>(null);
  const [cur, setCur] = useState<[number | null, number | null]>(start());
  const size = useCanvasSize(main), osize = useCanvasSize(over), overOf = useRef<object | null>(null), mainOf = useRef(0);
  /** The recording the plot shows: marks and bands wait for it. */
  const [drawn, setDrawn] = useState(0);
  // Track heights as in the live view: the plot scrolls when the tracks need more than its box
  const plotEl = useRef<HTMLDivElement>(null);
  const psize = useCanvasSize(plotEl as never);
  const wt = weights.value, shownTr = (['I', 'V', 'P'] as const).filter(k => tracks.value[k]);
  const rangeH = RANGE_PX[rangeSize.value];
  const fixedH = plotFixed(shownTr.length, rangeOn.value, true, rangeH), lowest = psize.h > 0 ? floorPx(psize.h, fixedH, shownTr.map(k => wt[k]), minPx.value) : minPx.value;
  const need = psize.h > 0 ? plotNeed(psize.h, fixedH, shownTr.map(k => wt[k]), lowest) : null;
  const [hov, setHov] = useState<[number, number] | null>(null);
  // the scale on its way: one frame after the other until it is there. Another recording starts at its own scale.
  const glide = useRef(newGlides(-1, '')), [glideAt, setGlideAt] = useState(0);
  const tip = useRef<HTMLDivElement>(null);
  useEffect(() => useLab(), []); // reads the raw samples of a zoom
  useEffect(() => { setCur(start()); }, [tab.id]);
  // The cursor button clears both, as over the live plot.
  const was = useRef(cursorMode.value);
  useEffect(() => { if (was.current && !cursorMode.value) { cursorsOf.clear(); setCur([null, null]); } was.current = cursorMode.value; }, [cursorMode.value]);
  const cursorAt = (side: 0 | 1, t: number) => { cursorMode.value = true; setCur(c => (side ? [c[0], t] : [t, c[1]])); };
  useEffect(() => { cursorsOf.set(tab.id, cur); reviewCursors.value = { id: tab.id, c: cur }; }, [cur, tab.id]);

  useEffect(() => {
    const cv = main.current; if (!cv || !cap.n || !size.w) return; // no size yet: the next pass draws it once
    // static layer cached: a pointer move copies it and draws only the crosshair and the card
    const tr = tracks.value;
    const gk = `${yKey.value}|${logI}|${refKey()}|${peakMode.value}`;
    if (glide.current.id !== tab.id) glide.current = newGlides(tab.id, gk); else if (glide.current.key !== gk) { glide.current.key = gk; glide.current.auto = {}; }
    const gl = glide.current, key = [glideAt, peakMode.value, ownOn.value, relaysOn.value, gapsOn.value, liveRate.value, liveAvg.value, clockOn.value, rawRev.value, tab.id, v0, v1, cur[0], cur[1], logI, cap.n, fontTick.value, themeId.value, refKey(), refTick.value, yKey.value, tr.I, tr.V, tr.P, weights.value.I, weights.value.V, weights.value.P, minPx.value, rangeOn.value, rangeH, dock.value, checks.value.map(c => `${c.kind}${c.limit}`)].join('|');
    if (plotCached(cv, key)) { renderTip(tip.current, withPulse(hoverPlot(cv, hov?.[0], hov?.[1]), tab.id, v0, v1, cv)); return; }
    const draw = () => {
      const t0 = performance.now();
      const w = cap.cols(v0, v1, columns(cv));
      // the rows hold the lowest and highest raw sample; kept before means are laid over them
      const rows = (c: typeof w.amps) => ({ mn: c.mn.slice(), mx: c.mx.slice() }), raw = { amps: rows(w.amps), volts: rows(w.volts), watts: rows(w.watts) };
      const means = layPicked(tab, v0, v1, columns(cv), w); shownRef.current = { t0: v0, t1: v1, w: w as never };
      const rd = refsFor(tab.id, v0, v1, columns(cv));
      const fit = (part: 'amps' | 'volts' | 'watts', none: [number, number]): [number, number] => {
        const k = part === 'amps' ? 'I' : part === 'volts' ? 'V' : 'P', all = yScale.value[k].mode === 'max' || peakMode.value === 'scale';
        const sp = scaleSpan(w[part], w.gaps, all), [a, b] = withRefs(rd, part, ...(all ? withRaw(sp, raw[part]) : sp));
        const mv = w.stats.v[0];
        if (!isFinite(a)) return none;
        const want = fitScale(a, b, none, leastHeight(k, a, b, w.range, (part === 'volts' ? means.volts : means.amps) ? SPS / liveRate.value : 1, isFinite(mv) ? mv : 0), !all);
        return (gl.auto[k] ??= new AutoScale()).step([a, b], want, v1 - v0, false);
      };
      let [alo, ahi] = logI ? [0, 3] : yRange(tab.id, 'I', false, () => fit('amps', NO_DATA.I)), [vlo, vhi] = yRange(tab.id, 'V', false, () => fit('volts', NO_DATA.V));
      let [plo, phi] = yRange(tab.id, 'P', false, () => { const [a, b] = fit('watts', NO_DATA.P); return [Math.min(0, a), b]; });
      const lr = logWith(rd, logRange(w.amps)), fx = { I: isFixed('I', logI), V: isFixed('V') };
      if (logI) [lr.min, lr.max] = yRange(tab.id, 'I', true, () => [lr.min, lr.max]);
      // a check's limit line stays on the plot
      const lim = checkLevels();
      let amax = ahi, vmin = vlo;
      if (!fx.I) for (const v of lim.a) { if (v > amax) amax = v * 1.08; lr.max = Math.max(lr.max, v * 1.3); }
      if (!fx.V) for (const v of lim.v) if (v < vmin) vmin = v - (vhi - v) * 0.08;
      let vtop = vhi;
      const tg = performance.now() / 1000, tw = v1 - v0;
      if (logI) { const [a, b] = gl.L.step([Math.log10(lr.min), Math.log10(lr.max)], tg, tw, fx.I); lr.min = 10 ** a; lr.max = 10 ** b; } else [alo, amax] = gl.I.step([alo, amax], tg, tw, fx.I);
      [vmin, vtop] = gl.V.step([vmin, vhi], tg, tw, fx.V); [plo, phi] = gl.P.step([plo, phi], tg, tw, isFixed('P'));
      if (gl.I.moving || gl.L.moving || gl.V.moving || gl.P.moving) requestAnimationFrame(() => setGlideAt(x => x + 1));
      yShown.I = logI ? [lr.min, lr.max] : [alo, amax]; yShown.V = [vmin, vtop]; yShown.P = [plo, phi];
      const ia = [{ c: css('--tr2'), cols: w.amps, name: 'I' }, ...refSeries(rd, 'amps')];
      const peaks = (part: 'amps' | 'volts' | 'watts') => ({ raw: raw[part], means: part === 'volts' ? means.volts : means.amps, mode: part === 'volts' ? 'labels' as const : peakMode.value, button: part !== 'volts', detail: (a: number, b: number, c: number) => cap.cols(a, b, c)[part] });
      const info = drawPlot(cv, {
        t0: v0, t1: v1, range: rangeOn.value ? w.range : undefined, rangeAt: (w as { before?: [number, number] }).before ?? cap.rangeBefore(v0), rangeH, gaps: shownGaps(w.gaps, gapsOn.value), own: cap.own, ownOff: !ownOn.value, relays: cap.relays, relaysOff: !relaysOn.value, cursors: cur, minPane: lowest,
        xoff: zeroOf(tab), wall0: plotClock(tab.id, v0), hover: hov?.[0], hoverY: hov?.[1],
        panes: [
          tr.I ? (logI ? { unit: 'A', log: true, min: lr.min, max: lr.max, edge: true, peaks: peaks('amps'), h: weights.value.I, series: ia, label: 'CURRENT' }
            : { unit: 'A', min: alo, max: amax, edge: true, peaks: peaks('amps'), h: weights.value.I, series: ia, label: 'CURRENT' }) : null,
          tr.V ? { unit: 'V', min: vmin, max: vtop, edge: true, peaks: peaks('volts'), h: weights.value.V, series: [{ c: css('--tr1'), cols: w.volts, name: 'V' }, ...refSeries(rd, 'volts')], label: 'VOLTAGE' } : null,
          tr.P ? { unit: 'W', min: plo, max: phi, edge: true, peaks: peaks('watts'), h: weights.value.P, series: [{ c: css('--tr3'), cols: w.watts, name: 'P' }, ...refSeries(rd, 'watts')], label: 'POWER' } : null,
        ].filter((x): x is NonNullable<typeof x> => !!x),
      }, key);
      renderTip(tip.current, withPulse(info, tab.id, v0, v1, cv));
      plotTimes.draws++; plotTimes.ms = performance.now() - t0;
      plotTimes.win = { t0: v0, t1: v1, w }; plotTimes.own = cap.own.map(x => [x[0] - cap.t0, x[1] - cap.t0]); plotTimes.mem = cap.memory(); plotTimes.verify = k => checkViews(cap, (a, b, n) => cap.cols(a, b, n), k, SPS);
    };
    if (mainOf.current === tab.id) { draw(); return; }
    // another recording: a task of its own, before the panels, never the old plot meanwhile
    prep(cv)[0].clearRect(0, 0, size.w, size.h);
    return inTurn(() => { mainOf.current = tab.id; draw(); setDrawn(tab.id); }, true);
  }, [glideAt, tab, cur, logI, size, cap.n, fontTick.value, hov, themeId.value, refList.value, refTick.value, yKey.value, tracks.value, weights.value, minPx.value, psize, rangeOn.value, rangeSize.value, dock.value, checks.value, clockOn.value, rawRev.value, liveRate.value, liveAvg.value, ownOn.value, relaysOn.value, gapsOn.value, peakMode.value]);

  useEffect(() => {
    const cv = over.current; if (!cv || !cap.n || !osize.w) return;
    const draw = () => {
      const w = cap.cols(cap.t0, cap.t1, columns(cv));
      drawPlot(cv, { t0: cap.t0, t1: cap.t1, xlabels: false, sel: [v0, v1],
        panes: [{ unit: 'A', log: true, ...logRange(w.amps), ticks: [], fmt: () => '', series: [{ c: css('--muted'), w: 1, cols: w.amps }] }] });
      overOf.current = cap;
    };
    if (overOf.current === cap) { draw(); return; }
    // another recording: the strip after the main plot, in a task of its own, never the old one meanwhile
    prep(cv)[0].clearRect(0, 0, osize.w, osize.h);
    return inTurn(draw);
  }, [tab, osize, cap.n, fontTick.value, themeId.value]);

  const clampView = (a: number, b: number): [number, number] => {
    [a, b] = zoomAbout(a, b - a, 0.5, 1, leastOf(cap));
    return inside(a, b, cap.t0, cap.t1);
  };
  const tAt = (e: MouseEvent, cv: HTMLCanvasElement, t0: number, t1: number) => {
    const r = cv.getBoundingClientRect();
    return timeAt(e.clientX - r.left, r.width, t0, t1);
  };
  const wheel = (e: WheelEvent) => {
    e.preventDefault();
    const r = main.current!.getBoundingClientRect(), f = Math.min(1, Math.max(0, (e.clientX - r.left - L) / (r.width - L - R)));
    setView(tab.id, inside(...zoomAbout(v0, v1 - v0, f, wheelK(e.deltaY), leastOf(cap), cap.t1 - cap.t0), cap.t0, cap.t1));
  };
  const down = (e: PointerEvent) => {
    const cv = main.current!, r = cv.getBoundingClientRect(), x0 = e.clientX, a0 = v0, b0 = v1, pw = r.width - L - R;
    const pan = e.shiftKey || e.ctrlKey || e.button === 1 || e.button === 2;
    const zoom = !pan && e.altKey;
    const dr = !pan && !zoom && alignDrag.value ? dragRef(tab.id) : undefined, align = !!dr;
    const off0 = dr?.off ?? 0;
    const tAtX = (cx: number) => a0 + Math.min(1, Math.max(0, (cx - r.left - L) / pw)) * (b0 - a0);
    let moved = false;
    const tol = SNAP_PX * (b0 - a0) / pw, ends = [0, 0];
    const snapA = snapper(tab.id, t => { ends[0] = t; }), snapB = snapper(tab.id, t => { ends[1] = t; });
    const mv = (m: PointerEvent) => {
      const dx = m.clientX - x0; if (isDrag(dx, m.clientY - e.clientY)) moved = true;
      if (!moved) return;
      if (pan) { const step = (b0 - a0) / columns(main.current!), dt = Math.round(-dx / pw * (b0 - a0) / step) * step; /* whole columns: a pulse stays in its own */ setView(tab.id, clampView(a0 + dt, b0 + dt)); }
      else if (align) moveRef(dr!.tab, off0 + dx / pw * (b0 - a0));
      else if (zoom) setBox([x0 - r.left, e.clientY - r.top, m.clientX - r.left, m.clientY - r.top]);
      else { snapA(tAtX(x0), tol); snapB(tAtX(m.clientX), tol); const [a, b] = ends; mainSel.value = { tab: tab.id, t0: Math.min(a, b), t1: Math.max(a, b), o: cap.t0 }; }
    };
    const up = (u: PointerEvent) => {
      removeEventListener('pointermove', mv); removeEventListener('pointerup', up);
      setBox(null);
      if (moved) {
        if (zoom) { if (Math.abs(u.clientX - x0) >= 6) setView(tab.id, clampView(Math.min(tAtX(x0), tAtX(u.clientX)), Math.max(tAtX(x0), tAtX(u.clientX)))); }
        else if (!pan && !align && Math.abs(u.clientX - x0) < 6) mainSel.value = null;
        return;
      }
      const t = tAt(u, cv, v0, v1);
      if (t < v0 || t > v1) return;
      const hit = selAt(tab.id, t, 5 * (v1 - v0) / pw);
      if (u.button === 2) { setMenu({ x: u.clientX, y: u.clientY, px: u.clientX - r.left }); openMenu.value = '__ctx'; return; }
      if (u.button !== 0) return;
      if (cursorMode.value) { snapper(tab.id, x => setCur(c => (u.shiftKey ? [c[0], x] : [x, c[1]])))(t, tol); return; }
      if (!u.shiftKey && !u.altKey) {
        if (typeof hit === 'number') { toolSel.value = hit; activeSel.value = hit; }
        else { if (toolSel.value !== 'main') toolSel.value = null; if (clickClears.value && mainSel.peek()?.tab === tab.id) mainSel.value = null; }
      }
    };
    addEventListener('pointermove', mv); addEventListener('pointerup', up);
  };
  const goTo = () => { const s = parseSpan(txt), w = v1 - v0; if (!(s >= 0)) { showToast('Type a time, like 30 s.', 3000, { kind: 'error' }); return; } setView(tab.id, clampView(cap.t0 + s - w / 2, cap.t0 + s + w / 2)); };
  const overDown = (e: PointerEvent) => {
    const cv = over.current!, go = (m: PointerEvent) => {
      const t = tAt(m, cv, cap.t0, cap.t1), w = v1 - v0;
      setView(tab.id, clampView(t - w / 2, t + w / 2));
    };
    go(e);
    const up = () => { removeEventListener('pointermove', go); removeEventListener('pointerup', up); };
    addEventListener('pointermove', go); addEventListener('pointerup', up);
  };

  // The legend means the part shown: counted again when the view moves, not only when the capture changes.
  const st = useMemo(() => cap.cols(v0, v1, 1).stats, [cap, cap.n, v0, v1]);
  const hiddenLog = useMemo(() => logI && cap.n > 0 && logRange(cap.cols(v0, v1, 400).amps).hidden, [cap, cap.n, v0, v1, logI]);
  const nm = recName(cap.name).replace(/^capture-/, 'Capture ');
  return (
    <div class="plotwrap">
      <div class="legend"><span class="eyebrow" style="margin-right:6px">{nm.toUpperCase()}</span>{chip}
        {cap.means && <span class="lg meansmk" title={cap.means.what}>Means, {cap.means.rate >= 1000 ? `${cap.means.rate / 1000} k` : cap.means.rate} per second</span>}
        <TraceChips avg={{ I: st.a[0], V: st.v[0], P: st.p[0] }} fine={[-1, st.fine]} />
        {cursorMode.value && <CursorRead c={cur} stats={(a, b) => cap.cols(a, b, 1).stats} live={false} />}
        <RefChips shown={tab.id} />
        <span class="lright">
          {(hiddenLog || (logI && refsHidden(tab.id))) && <span class="lg" style="color:var(--danger)" title="A log axis cannot show them. Turn Log I off.">Zero or below not shown</span>}
          <span class={`chip ${logI ? 'on' : ''}`} onClick={onLogI}>Log I</span>
          <ViewLists />
          <WinButtons w={v1 - v0} set={setWindow} />
          <span class="chip" onClick={() => setView(tab.id, [cap.t0, cap.t1])}>Whole record</span>
          {cur[0] !== null && cur[1] !== null && <span class="chip" onClick={() => setView(tab.id, clampView(Math.min(cur[0]!, cur[1]!), Math.max(cur[0]!, cur[1]!)))}>A to B</span>}
        </span>
      </div>
      <div class="plot scroll" style="flex:1" ref={plotEl} onWheel={e => { if (e.altKey) { e.preventDefault(); (e.currentTarget as HTMLElement).scrollTop += e.deltaY; } else wheel(e as unknown as WheelEvent); }} onPointerDown={e => { if (e.button === 1) e.preventDefault(); down(e as unknown as PointerEvent); }} onContextMenu={e => e.preventDefault()}
        onDblClick={() => setView(tab.id, [cap.t0, cap.t1])}
        onPointerMove={e => { const r = (main.current ?? e.currentTarget as HTMLElement).getBoundingClientRect(); setHov(e.buttons ? null : [e.clientX - r.left, e.clientY - r.top]); const f = (e.clientX - r.left - L) / (r.width - L - R); pointer.at = f >= 0 && f <= 1 ? { tab: tab.id, f } : null; }} onPointerLeave={() => { setHov(null); pointer.at = null; }}>
        <div class="plot-in" style={need && need.height > psize.h + 0.5 ? `height:${Math.round(need.height)}px` : 'height:100%'}>
          <canvas ref={main} style="cursor:crosshair"></canvas>
          {drawn === tab.id && <><SelLayer cv={main.current} tab={tab.id} t0={v0} t1={v1} />
          <MarkLayer cv={main.current} tab={tab.id} t0={v0} t1={v1} />
          <PlotMarks cv={main.current} tab={tab.id} t0={v0} t1={v1} />
          <PeakBars cv={main.current} onWindow={(a, b) => setView(tab.id, clampView(a, b))} /></>}
          <div class="wave-tip" ref={tip} style="display:none"></div>
          {box && <div class="zoombox" style={`left:${Math.min(box[0], box[2])}px;top:${Math.min(box[1], box[3])}px;width:${Math.abs(box[2] - box[0])}px;height:${Math.abs(box[3] - box[1])}px`}></div>}
          {need && <AxisHandles keys={shownTr} tops={paneTops(shownTr.map(k => wt[k]), need.ppw)} />}
            {need && shownTr.length > 1 && <TrackHandles ys={gapYs(shownTr.map(k => wt[k]), need.ppw)} keys={shownTr} ppw={need.ppw} />}
        </div>
      </div>
      <div class="lstrip">
        <div class="plot" onPointerDown={e => overDown(e as unknown as PointerEvent)}><canvas ref={over} style="cursor:pointer"></canvas></div>
        <div class="lsr"><span>Length <b>{span(cap.t1 - cap.t0)}</b></span>
          <label>Go to <input value={txt} placeholder="30 s" aria-label="Go to" onInput={e => setTxt((e.target as HTMLInputElement).value)} onKeyDown={e => { if (e.key === 'Enter') goTo(); }} /></label></div>
      </div>
      {menu && openMenu.value === '__ctx' && <PlotMenu {...menu} tab={tab.id} canvas={main.current} view={() => shownRef.current} cursor={cursorAt} />}
    </div>
  );
}

import { signal } from '@preact/signals';
import { TraceChips } from './Legend';
import { calText, rmsOf } from '@/state/rechead';
import { openDialog } from '@/state/ui';
/** Cursors of the capture on screen, for the right pane. */
export const reviewCursors = signal<{ id: number; c: [number | null, number | null] }>({ id: 0, c: [null, null] });

const at = (tab: Tab, t: number | null) => {
  if (t === null) return null;
  const c = tab.cap, i = Math.min(c.n - 1, c.find(t));
  return i < 0 ? null : { a: c.a[i], v: c.v[i], r: c.range[i] };
};

export function ReviewRight({ tab, head, more }: { tab: Tab; head?: ComponentChildren; more?: ComponentChildren }) {
  return <div class="side">{head}<div class="sbody"><ReviewPanels tab={tab} />{more}</div></div>;
}

export function ReviewPanels({ tab, bare = false }: { tab: Tab; /** Without references and selections. */ bare?: boolean }) {
  const cap = tab.cap, cc = reviewCursors.value.id === tab.id ? reviewCursors.value.c : [null, null];
  const [A, B] = cc, pa = at(tab, A), pb = at(tab, B);
  const has = A !== null && B !== null;
  const lo = has ? Math.min(A!, B!) : cap.t0, hi = has ? Math.max(A!, B!) : cap.t1;
  // Charge and energy between A and B: the engine's exact sums over the span. Counted again only when the span or the capture changes.
  const { q, e, ranges, s } = useMemo(() => {
    const s = cap.cols(lo, hi, 1).stats;
    return { q: s.n ? s.q : 0, e: s.n ? s.e : 0, ranges: cap.rangeChanges(lo, hi), s };
  }, [cap, cap.n, lo, hi]);
  const f = (v: number | undefined, u: string, d: number, r?: number) => (v === undefined || !isFinite(v) ? '-' : eng(v, u, d, r));
  const [qn, qu] = engParts(q, 'C', 4), [en, eu] = engParts(e, 'J', 4);
  const c = cap.counters, tot = cap.totals, rms = rmsOf(tot);
  const lost = c[4], skip = c[8];
  return (
    <>
      {!bare && <Part name="refs" of={tab.id}>{() => <RefPanel shown={tab.id} />}</Part>}
      {!bare && inColumn('selections', 'right') && <Part name="sels" of={tab.id}>{() => <SelPanel shown={tab.id} />}</Part>}
      <Part name="cursors" of={tab.id}>{() => <div class="panel"><h2>Cursors<span class="r">{has ? 'A to B' : 'Click A, Shift+click B'}</span></h2>
        <table class="meas"><tbody>
          <tr><th>Cursor</th><th>A</th><th>B</th><th>Delta</th></tr>
          <tr><td class="mut">Time</td><td>{A === null ? '-' : timeText(tab.id, A, fmtT, 1e-5)}</td><td>{B === null ? '-' : timeText(tab.id, B, fmtT, 1e-5)}</td><td>{has ? fmtT(B! - A!) : '-'}</td></tr>
          <tr><td><i class="sw" style="background:var(--tr2)"></i>I</td><td>{f(pa?.a, 'A', 3, pa?.r)}</td><td>{f(pb?.a, 'A', 3, pb?.r)}</td><td>{pa && pb ? eng(pb.a - pa.a, 'A', 3, Math.max(pa.r, pb.r)) : '-'}</td></tr>
          <tr><td><i class="sw" style="background:var(--tr1)"></i>V</td><td>{f(pa?.v, 'V', 5)}</td><td>{f(pb?.v, 'V', 5)}</td><td>{pa && pb ? eng(pb.v - pa.v, 'V', 3) : '-'}</td></tr>
        </tbody></table>
      </div>}</Part>
      <Part name="between" of={tab.id}>{() => <div class="panel"><h2>{has ? 'Between A and B' : 'Whole record'}</h2>
        <div class="big2">
          <div class="stat" style="padding-left:0"><small>Charge</small><div class="big">{qn}<u>{qu}</u></div><div class="sub">{eng(q / 3600, 'Ah', 4)}</div></div>
          <div class="stat"><small>Energy</small><div class="big">{en}<u>{eu}</u></div><div class="sub">{eng(e / 3600, 'Wh', 4)}</div></div>
        </div>
        <table class="meas" style="margin-top:10px"><tbody>
          <tr><th></th><th>Mean</th>{!has && <th title="Every raw sample">RMS</th>}<th>Min</th><th>Max</th></tr>
          <tr><td><i class="sw" style="background:var(--tr2)"></i>I</td><td>{f(s.a[0], 'A', 4, s.fine)}</td>{!has && <td>{f(rms.a, 'A', 4, s.fine)}</td>}<td>{f(s.a[1], 'A', 3, s.fine)}</td><td>{f(s.a[2], 'A', 4, s.fine)}</td></tr>
          <tr><td><i class="sw" style="background:var(--tr1)"></i>V</td><td>{f(s.v[0], 'V', 5)}</td>{!has && <td>{f(rms.v, 'V', 5)}</td>}<td>{f(s.v[1], 'V', 5)}</td><td>{f(s.v[2], 'V', 5)}</td></tr>
          <tr><td><i class="sw" style="background:var(--tr3)"></i>P</td><td>{f(s.p[0], 'W', 4, s.fine)}</td>{!has && <td>{f(rms.p, 'W', 4, s.fine)}</td>}<td>{f(s.p[1], 'W', 3, s.fine)}</td><td>{f(s.p[2], 'W', 4, s.fine)}</td></tr>
        </tbody></table>
      </div>}</Part>
      <Part name="record" of={tab.id}>{() => <div class="panel"><h2>Record</h2>
        <div class="kv">
          <span>Length</span><b>{span(cap.t1 - cap.t0)}</b>
          <span>Samples</span><b>{samplesOf(cap)}</b>
          <span>Lost</span><b class={lost > 0 ? 'err' : lost === 0 ? 'ok' : ''}>{isFinite(lost) ? lost : '-'}</b><span>Skipped</span><b class={skip > 0 ? 'warn' : skip === 0 ? 'ok' : ''}>{isFinite(skip) ? skip : '-'}</b>
          <span>Range changes</span><b>{ranges}</b>
          <span>Faults during record</span><b class={cap.faults ? 'err' : cap.faults === 0 ? 'ok' : ''} title={cap.faults === null ? 'Not in the file.' : undefined}>{cap.faults === null ? '-' : cap.faults || 'None'}</b>
          <span>Charge, whole record</span><b>{eng(tot[5], 'C', 4)}</b>
          <span>Energy, whole record</span><b>{eng(tot[6], 'J', 4)}</b>
          <span>Unit</span><b>{cap.header?.unit || '-'}</b>
          <span>Firmware</span><b>{cap.header?.firmware ?? '-'}</b>
          <span>Calibration</span><b>{calText(cap.header)}</b>
          <span>Started</span><b>{cap.header ? new Date(startedOf(cap.header)!).toLocaleString('en-GB') : '-'}</b>
          {cap.means && <><span>Recorded</span><b>Means, no raw samples</b></>}
          <span>Plot blocks</span><b>{cap.rate >= SPS ? 'every sample' : `${Math.round(SPS / cap.rate)} samples, min/max kept`}</b>
        </div>
        <div style="margin-top:12px;display:flex;gap:8px"><button class="btn2 sm" onClick={() => openDialog('export')}>Export</button><button class="btn2 sm" onClick={() => openDialog('recreport')}>Add to report</button></div>
      </div>}</Part>
      {inColumn('battlife', 'right') && <Part name="battery" of={tab.id}>{() => <BatteryPanel shown={tab.id} />}</Part>}
    </>
  );
}

export { RANGES };
