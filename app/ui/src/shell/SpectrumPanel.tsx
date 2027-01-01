// Spectrum dock tab (mockup 70): RMS per line of current or voltage from raw samples, with a peak list and a cursor.
import { signal } from '@preact/signals';
import { useEffect, useLayoutEffect, useMemo, useRef, useState } from 'preact/hooks';
import { specOf, specTo, specLog, specLogF, specDens, specWin, specHold, specDf, type SpecTo } from '@/state/labset';
import { segments, wants, hz, WINDOWS, DFS } from '@/state/specmath';
import { engx } from '@/state/formula';
import { useRun, notes, spanText, type Span } from '@/state/lab';
import type { Tab } from '@/state/capture';
import { themeId } from '@/state/ui';
import { css, prep, fontTick, useCanvasSize } from './plot';
import { scale, frame, trace, type Box } from './labplot';

const TO: [SpecTo, string][] = [[50, '50 Hz'], [1000, '1 kHz'], [200_000, '200 kHz']];
/** Seconds used at most: a live view is counted again and again, a still one once. */
const MOST_LIVE = 12, MOST_STILL = 60;

const HOLDS = ['Average', 'Highest', 'Lowest'];
const picking = signal(false);
/** The cursor stays at its frequency, also when the data goes on. */
const cursor = signal<number | null>(null);

export function spectrumRight() {
  const flip = () => { specLog.value = !specLog.value; };
  return <>
    <div class="seg sm">{(['Current', 'Voltage'] as const).map((n, i) => <button key={n} class={specOf.value === i ? 'on' : ''} aria-pressed={specOf.value === i} onClick={() => (specOf.value = i as 0 | 1)}>{n}</button>)}</div>
    <span class="lab" style="margin-left:8px">To</span>
    <div class="seg sm">{TO.map(([v, n]) => <button key={v} class={specTo.value === v ? 'on' : ''} aria-pressed={specTo.value === v} onClick={() => { specTo.value = v; if (!DFS(v).includes(specDf.peek())) specDf.value = 0; if ((cursor.peek() ?? 0) > v) cursor.value = null; }}>{n}</button>)}</div>
    <span class={`chip ${specLog.value ? 'on' : ''}`} style="margin-left:6px" role="checkbox" aria-checked={specLog.value} tabIndex={0} onClick={flip} onKeyDown={e => { if (e.key === ' ') { e.preventDefault(); flip(); } }}>Log</span>
    <button class={`btn2 sm ${specWin.value || specHold.value || specDens.value || specLogF.value || specDf.value ? 'on' : ''}`} style="margin-left:6px" aria-expanded={picking.value} data-choose onClick={() => (picking.value = !picking.value)}>Options</button>
  </>;
}

export function SpectrumPanel({ span, tab, follow }: { span: () => Span | null; tab: Tab | null; follow: boolean }) {
  const of = specOf.value, to = specTo.value, unit = of ? 'V' : 'A', name = TO.find(t => t[0] === to)![1];
  const win = specWin.value, hold = specHold.value, wantDf = specDf.value, logF = specLogF.value, dens = specDens.value;
  const run = useRun('spectrum', tab, span, follow, `${of}|${to}|${win}|${hold}|${wantDf}|${logF && to > 1000}`, () => ({
    before: 0, rawOnly: true, most: follow ? MOST_LIVE : MOST_STILL,
    // A selection is taken as it is. The part shown may be shorter than one segment: the samples before it help.
    least: span()?.how === 'shown' ? Math.min(follow ? MOST_LIVE : MOST_STILL, wants(to, wantDf, logF)) : undefined,
    make: r => { const lens = segments(to, r.hi - r.lo, wantDf, logF); return lens.length ? { what: 'spectrum', channel: of, lens, hz: to, win, hold } : `Too short for ${name}.`; },
  }));
  const r = run.res, sp = r?.out.spectrum, good = !!sp && sp.segments > 0;
  const cv = useRef<HTMLCanvasElement>(null), size = useCanvasSize(cv);
  const [hov, setHov] = useState<number | null>(null), [tip, setTip] = useState('');
  const list = useRef<HTMLDivElement>(null), [fit, setFit] = useState(5);
  useEffect(() => { if (list.current) setFit(Math.max(3, Math.floor((list.current.clientHeight - 24) / 33))); }, [size]);
  const top = useMemo(() => (good ? sp!.peaks.slice(0, fit).sort((p, q) => p.f - q.f) : []), [sp, fit]);
  /** From RMS per line to what the axis shows. */
  const per = good && dens ? 1 / Math.sqrt(sp!.noise * sp!.df) : 1, unitY = dens ? `${unit}/√Hz` : unit;
  /** The strongest line within 2 pixels of a place on the plot. */
  const lineAt = useRef<(x: number) => number | null>(() => null);
  const cur = cursor.value, curK = good && cur !== null ? Math.min(sp!.rms.length - 1, Math.max(1, Math.round(cur / sp!.df))) : null;
  useEffect(() => {
    if (!cv.current) return;
    const [g, W, H] = prep(cv.current), b: Box = { x: 70, y: 6, w: W - 70 - 20, h: H - 6 - 24 };
    g.fillStyle = css('--scope-bg'); g.fillRect(0, 0, W, H);
    g.font = '500 10px Barlow, sans-serif';
    if (b.w < 40 || b.h < 20) return;
    const rule = css('--rule'), muted = css('--muted');
    if (!good) { g.strokeStyle = rule; g.strokeRect(b.x + 0.5, b.y + 0.5, b.w - 1, b.h - 1); setTip(''); return; }
    const p = sp!.rms, df = sp!.df, n = p.length, dec = Math.log10(to / df);
    const xOf = (f: number) => b.x + (logF ? Math.log10(f / df) / dec : f / to) * b.w, fOf = (x: number) => (logF ? df * 10 ** ((x - b.x) / b.w * dec) : (x - b.x) / b.w * to);
    let lo = Infinity, hi = 0;
    for (let k = 1; k < n; k++) { if (p[k] > hi) hi = p[k]; if (p[k] > 0 && p[k] < lo) lo = p[k]; }
    // One column per pixel at most, with the smallest and largest line in it: no line is left out.
    const cols = Math.min(n - 1, Math.max(1, Math.floor(b.w))), many = cols < n - 1;
    const s = scale(specLog.value ? Math.max(lo, hi * 1e-7) : 0, hi, specLog.value && hi > 0, b);
    frame(g, b, s, v => engx(v * per, unitY, 3).replace('/√Hz', ''), rule, muted);
    g.textBaseline = 'middle';
    if (logF) {
      const end = b.x + b.w - 50; // the last label stands at the right edge
      const put = (f: number, major: boolean) => {
        const x = Math.round(xOf(f)) + 0.5;
        g.globalAlpha = major ? 1 : 0.4; g.strokeStyle = rule; g.beginPath(); g.moveTo(x, b.y); g.lineTo(x, b.y + b.h); g.stroke(); g.globalAlpha = 1;
        if (major && x < end - 16) { g.fillStyle = muted; g.textAlign = x < b.x + 14 ? 'left' : 'center'; g.fillText(engx(f, 'Hz', 1), x, H - 10); }
      };
      for (let e = Math.floor(Math.log10(df)); 10 ** e < to; e++) for (let m = 1; m < 10; m++) { const f = m * 10 ** e; if (f >= df * 0.999 && f < to) put(f, m === 1 || dec < 1.5 && (m === 2 || m === 5)); }
      g.fillStyle = muted; g.textAlign = 'right'; g.fillText(engx(to, 'Hz', 3).replace(/\.0+ /, ' '), b.x + b.w, H - 10);
    } else for (let i = 1; i <= 5; i++) {
      const x = Math.round(xOf(to * i / 5)) - (i === 5 ? 1 : 0) + 0.5;
      if (i < 5) { g.strokeStyle = rule; g.beginPath(); g.moveTo(x, b.y); g.lineTo(x, b.y + b.h); g.stroke(); }
      if (i < 5 && (b.w < 270 || i > 3 && b.w < 330)) continue;
      g.fillStyle = muted; g.textAlign = i === 5 ? 'right' : 'center'; g.fillText(engx(to * i / 5, 'Hz', 4).replace(/\.0+ /, ' '), i === 5 ? b.x + b.w : x, H - 10);
    }
    const color = css(of ? '--tr1' : '--tr2');
    if (logF) {
      // Lines that share a pixel: their lowest and highest. Where a line has more than a pixel it is joined to the next.
      g.save(); g.beginPath(); g.rect(b.x, b.y, b.w, b.h); g.clip();
      g.strokeStyle = color; g.lineWidth = 1.5; g.lineJoin = 'round'; g.beginPath();
      const y = (v: number) => (s.log && !(v > 0) ? b.y + b.h : Math.min(b.y + b.h, s.y(v)));
      for (let k = 1; k < n;) {
        const x = Math.floor(xOf(k * df)), z = Math.min(n, Math.max(k + 1, Math.ceil(fOf(x + 1) / df)));
        let a = p[k], c = p[k]; for (let j = k + 1; j < z; j++) { if (p[j] < a) a = p[j]; if (p[j] > c) c = p[j]; }
        const at = z === k + 1 ? xOf(k * df) : x + 0.5;
        if (k === 1) g.moveTo(at, y(a)); else g.lineTo(at, y(a));
        if (c !== a) g.lineTo(at, y(c));
        k = z;
      }
      g.stroke(); g.restore();
    } else if (many) {
      const mn = new Float64Array(cols).fill(Infinity), mx = new Float64Array(cols).fill(-Infinity);
      for (let k = 1; k < n; k++) { const c = Math.min(cols - 1, Math.floor(k * df / to * cols)); if (p[k] < mn[c]) mn[c] = p[k]; if (p[k] > mx[c]) mx[c] = p[k]; }
      trace(g, b, s, mn, mx, color);
    } else {
      g.save(); g.beginPath(); g.rect(b.x, b.y, b.w, b.h); g.clip();
      g.strokeStyle = color; g.lineWidth = 1.5; g.lineJoin = 'round'; g.beginPath();
      for (let k = 1; k < n; k++) { const y = s.log && !(p[k] > 0) ? b.y + b.h : Math.min(b.y + b.h, s.y(p[k])); if (k === 1) g.moveTo(xOf(df), y); else g.lineTo(xOf(k * df), y); }
      g.stroke(); g.restore();
    }
    lineAt.current = at => {
      if (at < b.x || at > b.x + b.w) return null;
      const a = Math.min(n - 1, Math.max(1, Math.round(fOf(at - 2) / df))), z = Math.min(n - 1, Math.max(a, Math.round(fOf(at + 2) / df)));
      let k = a; for (let j = a; j <= z; j++) if (p[j] > p[k]) k = j;
      return k;
    };
    if (curK !== null) {
      const x = Math.round(xOf(curK * df)) + 0.5;
      g.strokeStyle = css('--accent'); g.lineWidth = 1; g.beginPath(); g.moveTo(x, b.y); g.lineTo(x, b.y + b.h); g.stroke();
    }
    let t = '';
    const k = hov === null ? null : lineAt.current(hov);
    if (k !== null) {
      const x = Math.round(xOf(k * df)) + 0.5;
      g.strokeStyle = muted; g.setLineDash([3, 3]); g.beginPath(); g.moveTo(x, b.y); g.lineTo(x, b.y + b.h); g.stroke(); g.setLineDash([]);
      t = `${hz(k * df, df)}: ${engx(p[k] * per, unitY, 4)}`;
      if (curK !== null && p[k] > 0 && p[curK] > 0) t += `, ${(20 * Math.log10(p[k] / p[curK])).toFixed(1)} dB from cursor`;
    }
    setTip(t);
  }, [sp, hov, size, specLog.value, themeId.value, fontTick.value, unit, to, logF, per, curK]);
  return (
    <div class="lab-spec">
      <div class="sleft">
        <div class="labnote sinfo" role="status">
          {good && <span>{dens ? 'RMS per √Hz' : 'RMS per line'}, {spanText(sp!.seconds)} of data, {spanHz(sp!.df)} per line, {HOLDS[hold].toLowerCase()} of {sp!.segments}</span>}
          {curK !== null && <span class="scur">{hz(curK * sp!.df, sp!.df)}: {engx(sp!.rms[curK] * per, unitY, 4)}<button title="Remove cursor" aria-label="Remove cursor" onClick={() => (cursor.value = null)}>×</button></span>}
          {good && sp!.filled > 0 && <span>{sp!.filled.toLocaleString('en')} single samples filled from their neighbours</span>}
          {run.error && <span class="warn">{run.error}</span>}
          {sp && !good && <span class="warn">No gap-free stretch is long enough.</span>}
          {notes(r).map(x => <span key={x.text} class={x.warn ? 'warn' : ''}>{x.text}</span>)}
          {run.busy && run.part !== null && <span>Reading {Math.round(run.part * 100)} %</span>}
          {tip && <span class="stip">{tip}</span>}
        </div>
        <div class="plot" onPointerMove={e => setHov(e.clientX - e.currentTarget.getBoundingClientRect().left)} onPointerLeave={() => setHov(null)}
          onClick={e => { const k = lineAt.current(e.clientX - e.currentTarget.getBoundingClientRect().left); if (k !== null && good) cursor.value = k * sp!.df; }}><canvas ref={cv} data-testid="spectrum"></canvas></div>
      </div>
      <div class="speaks" ref={list}><div class="lab">Peaks{dens ? ', RMS' : ''}</div>
        {top.map(p => <button key={p.k} class={`spk ${p.k === curK ? 'on' : ''}`} title="Cursor here" onClick={() => (cursor.value = p.k * sp!.df)}><span>{hz(p.f, sp!.df)}</span><b>{engx(p.a, unit, 4)}</b></button>)}
        {good && !top.length && <div class="spk"><span>No line stands out.</span></div>}</div>
      {picking.value && <Options to={to} />}
    </div>
  );
}

function Options({ to }: { to: SpecTo }) {
  const box = useRef<HTMLDivElement>(null);
  // over the whole window: a low dock would cut it. Under its button, above it when there is no room.
  useLayoutEffect(() => {
    const el = box.current!, win = el.ownerDocument.defaultView!;
    const put = () => {
      const b = el.ownerDocument.querySelector('[data-choose]')?.getBoundingClientRect(); if (!b) return;
      const h = el.offsetHeight, under = b.bottom + 4 + h <= win.innerHeight - 8;
      el.style.top = `${Math.max(8, under ? b.bottom + 4 : b.top - 4 - h)}px`; el.style.left = `${Math.max(8, b.right - el.offsetWidth)}px`;
    };
    el.showPopover(); put(); win.addEventListener('resize', put);
    return () => win.removeEventListener('resize', put);
  }, []);
  useEffect(() => {
    const doc = box.current!.ownerDocument;
    const down = (e: Event) => { const t = e.target as Element; if (!box.current?.contains(t) && !t.closest?.('[data-choose]')) picking.value = false; };
    const key = (e: KeyboardEvent) => { if (e.key === 'Escape') { e.stopPropagation(); picking.value = false; } };
    doc.addEventListener('mousedown', down); doc.addEventListener('keydown', key, true);
    return () => { doc.removeEventListener('mousedown', down); doc.removeEventListener('keydown', key, true); };
  }, []);
  const seg = (name: string, opts: string[], on: number, set: (i: number) => void) => (
    <div class="sopt"><span>{name}</span><div class="seg sm">{opts.map((o, i) => <button key={o} class={i === on ? 'on' : ''} aria-pressed={i === on} onClick={() => set(i)}>{o}</button>)}</div></div>);
  return <div ref={box} popover="manual" class="mchoose sopts" role="dialog" aria-label="Spectrum options">
    {seg('Window', WINDOWS.map(w => w.name), specWin.value, i => (specWin.value = i))}
    {seg('Blocks', HOLDS, specHold.value, i => (specHold.value = i))}
    {seg('Scale', ['Amplitude', 'Density'], specDens.value ? 1 : 0, i => (specDens.value = i === 1))}
    {seg('Frequency axis', ['Linear', 'Log'], specLogF.value ? 1 : 0, i => (specLogF.value = i === 1))}
    <div class="sopt"><span>Hz per line</span><span class="dd sel"><select aria-label="Hz per line" title="More Hz per line: more blocks." value={String(specDf.value)} onChange={e => (specDf.value = Number(e.currentTarget.value))}>
      <option value="0">Auto</option>{DFS(to).map(d => <option key={d} value={String(d)}>{d}</option>)}</select></span>
      <button class="btn2 xs" onClick={() => { specWin.value = 0; specHold.value = 0; specDens.value = false; specLogF.value = false; specDf.value = 0; }}>Default</button></div>
  </div>;
}
const spanHz = (df: number) => `${+df.toPrecision(4)} Hz`;
