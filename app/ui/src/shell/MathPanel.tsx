// Math dock tab (mockup 68): formulas over every raw sample of the span, each drawn in its own small plot.
import { signal } from '@preact/signals';
import { useEffect, useMemo, useRef, useState } from 'preact/hooks';
import { mathItems, putMath, compiled, MATH_MAX, type MathItem } from '@/state/labset';
import { engx, splitName, type Formula } from '@/state/formula';
import { useRun, notes, spanText, type Span, type Result } from '@/state/lab';
import type { MathOut } from '@/engine/lab/protocol';
import type { Tab } from '@/state/capture';
import { sigFigs } from '@/state/units';
import { themeId } from '@/state/ui';
import { css, prep, fontTick, useCanvasSize } from './plot';
import { scale, frame, trace, type Box } from './labplot';

const COLS = 1000;
const draft = signal(''), editing = signal<number | null>(null), fault = signal<string | null>(null);

function commit() {
  const why = putMath(draft.value, editing.value);
  fault.value = why;
  if (why === null) { draft.value = ''; editing.value = null; }
}
export function mathRight() {
  const full = editing.value === null && mathItems.value.length >= MATH_MAX;
  return <button class="btn2 sm" disabled={full} title={full ? `Up to ${MATH_MAX} formulas.` : undefined} onClick={commit}>{editing.value === null ? 'Add' : 'Save'}</button>;
}
/** A colour of the list as the canvas needs it. */
const paint = (c: string) => (c.startsWith('var(') ? css(c.slice(4, -1)) : c);

export function MathPanel({ span, tab, follow }: { span: () => Span | null; tab: Tab | null; follow: boolean }) {
  const items = mathItems.value;
  const forms = useMemo(() => new Map(items.map(m => [m.id, compiled(m.src)])), [items.map(m => `${m.id}:${m.src}`).join('|')]);
  const ok = items.filter(m => typeof forms.get(m.id) !== 'string');
  const what = ok.map(m => `${m.id}:${m.src}`).join('|');
  const run = useRun('math', tab, span, follow, what, () => {
    if (!ok.length) return 'No formula.';
    const fs = ok.map(m => forms.get(m.id) as Formula);
    return { before: Math.max(0, ...fs.map(f => f.before)), make: r => ({ what: 'math', cols: COLS, progs: fs.map(f => (r.raw || !f.rawOnly ? f.prog : null)) }) };
  });
  // Results belong to the formulas they were counted for: the list may have changed since.
  const [ids, setIds] = useState<number[]>([]);
  useEffect(() => setIds(ok.map(m => m.id)), [run.res]);
  const of = (m: MathItem): MathOut | null | undefined => { const k = ids.indexOf(m.id); return k < 0 ? undefined : run.res?.out.math?.[k]; };
  const typed = draft.value.trim();
  let hint = 'Use I, V, P and t.';
  if (typed && !fault.value) {
    try { const f = compiled(splitName(typed).src); if (typeof f !== 'string') hint += f.unit ? ` Result in ${f.unit}.` : ' Result is a number.'; } catch { /* told at Add */ }
  }
  const input = useRef<HTMLInputElement>(null);
  const edit = (m: MathItem) => { editing.value = m.id; draft.value = `${m.name} = ${m.src}`; fault.value = null; input.current?.focus(); };
  const drop = (m: MathItem) => { if (editing.value === m.id) { editing.value = null; draft.value = ''; fault.value = null; } mathItems.value = mathItems.peek().filter(x => x.id !== m.id); };
  const flip = (m: MathItem) => { mathItems.value = mathItems.peek().map(x => (x.id === m.id ? { ...x, on: !x.on } : x)); };
  const why = (m: MathItem): string => {
    const f = forms.get(m.id), o = of(m);
    if (typeof f === 'string') return f;
    if (o === null) return 'Needs raw samples';
    if (o === undefined) return '-';
    if (o.n === 0) return o.bad ? 'No value' : 'Span too short';
    return '';
  };
  const plots = items.filter(m => m.on && typeof forms.get(m.id) !== 'string');
  return (
    <div class="lab-math">
      <div class="mlist">
        <input ref={input} class={fault.value ? 'bad' : ''} aria-label="Formula" aria-invalid={!!fault.value} placeholder="lowpass(I, 100 Hz)" spellcheck={false} value={draft.value}
          onInput={e => { draft.value = e.currentTarget.value; fault.value = null; }}
          onKeyDown={e => { if (e.key === 'Enter') commit(); else if (e.key === 'Escape' && (editing.value !== null || draft.value)) { e.stopPropagation(); editing.value = null; draft.value = ''; fault.value = null; } }} />
        <div class={`mhint ${fault.value ? 'bad' : ''}`} role={fault.value ? 'alert' : undefined}>{fault.value ?? hint}</div>
        <div class="mrows">{items.map(m => {
          const f = forms.get(m.id), o = of(m), w = why(m), n = !w && o && typeof f !== 'string' && f ? engx(o.last, f.unit, sigFigs.value, f.prefix) : '';
          const tip = !w && o && typeof f !== 'string' && f ? `Mean ${engx(o.mean, f.unit, 4, f.prefix)}, min ${engx(o.min, f.unit, 4, f.prefix)}, max ${engx(o.max, f.unit, 4, f.prefix)}` : w;
          return <div key={m.id} class={`mrow ${editing.value === m.id ? 'on' : ''} ${m.on ? '' : 'off'}`}>
            <button class="msw" style={`--c:${m.color}`} aria-pressed={m.on} aria-label={`${m.on ? 'Hide' : 'Show'} ${m.name}`} title={m.on ? 'Hide' : 'Show'} onClick={() => flip(m)}><i></i></button>
            <span class="mname" title={`${m.name} = ${m.src}`} onDblClick={() => edit(m)}>{m.name} = {m.src}</span>
            <span class={`mval ${w && w !== '-' ? 'why' : ''} ${typeof f === 'string' ? 'bad' : ''}`} title={tip}>{w || n}</span>
            <span class="macts"><button class="btn2 xs" aria-label={`Edit ${m.name}`} onClick={() => edit(m)}>Edit</button><button class="btn2 xs" aria-label={`Delete ${m.name}`} onClick={() => drop(m)}>Delete</button></span>
          </div>;
        })}</div>
      </div>
      <div class="mright">
        <Notes res={run.res} error={run.error} part={run.part} busy={run.busy} />
        <div class="mplots">{plots.map(m => <Small key={m.id} m={m} f={forms.get(m.id) as Formula} o={of(m)} why={why(m)} res={run.res} />)}
          {!plots.length && <div class="mnone">{items.length ? 'All formulas are hidden.' : 'Add a formula.'}</div>}</div>
      </div>
    </div>
  );
}

/** What must be said about the numbers. Nothing for raw samples of the part shown. */
export function Notes({ res, error, part, busy, gone }: { gone?: string; res: Result | null; error: string | null; part: number | null; busy: boolean }) {
  const n = notes(res, gone);
  if (!error && !n.length && part === null) return null;
  return <div class="labnote" role="status">{error && <span class="warn">{error}</span>}{!error && n.map(x => <span key={x.text} class={x.warn ? 'warn' : ''}>{x.text}</span>)}{busy && part !== null && <span>Reading {Math.round(part * 100)} %</span>}</div>;
}

function Small({ m, f, o, why, res }: { m: MathItem; f: Formula; o: MathOut | null | undefined; why: string; res: Result | null }) {
  const cv = useRef<HTMLCanvasElement>(null), size = useCanvasSize(cv);
  const [hov, setHov] = useState<number | null>(null), [tip, setTip] = useState('');
  useEffect(() => {
    if (!cv.current) return;
    const [g, W, H] = prep(cv.current), b: Box = { x: 70, y: 6, w: W - 70 - 14, h: H - 14 };
    g.fillStyle = css('--ground'); g.fillRect(0, 0, W, H);
    g.font = '500 10px Barlow, sans-serif';
    if (b.w < 30 || b.h < 20) return;
    const rule = css('--rule'), muted = css('--muted');
    if (!o || !(o.n > 0)) {
      g.strokeStyle = rule; g.strokeRect(b.x + 0.5, b.y + 0.5, b.w - 1, b.h - 1);
      if (why && why !== '-') { g.fillStyle = muted; g.textAlign = 'center'; g.textBaseline = 'middle'; g.font = '500 12px Barlow, sans-serif'; g.fillText(why, b.x + b.w / 2, b.y + b.h / 2); }
      setTip(''); return;
    }
    const s = scale(o.min, o.max, !f.adds && o.min > 0 && o.max / o.min >= 1000, b);
    frame(g, b, s, v => engx(Math.abs(v) < Math.abs(s.ticks[3] - s.ticks[0]) * 1e-9 ? 0 : v, f.unit, 3, f.prefix), rule, muted);
    trace(g, b, s, o.mn, o.mx, paint(m.color));
    let t = '';
    if (hov !== null && hov >= b.x && hov < b.x + b.w && res) {
      const c = Math.min(o.mn.length - 1, Math.floor((hov - b.x) / b.w * o.mn.length)), x = Math.round(hov) + 0.5;
      g.strokeStyle = muted; g.setLineDash([3, 3]); g.beginPath(); g.moveTo(x, b.y); g.lineTo(x, b.y + b.h); g.stroke(); g.setLineDash([]);
      const lo = o.mn[c], hi = o.mx[c], T = (c + 0.5) / o.mn.length * (res.t1 - res.t0);
      t = `${spanText(T)}: ${!(hi >= lo) ? 'no value' : hi - lo <= Math.abs(hi) * 5e-4 ? engx(hi, f.unit, 4, f.prefix) : `${engx(lo, f.unit, 4, f.prefix)} to ${engx(hi, f.unit, 4, f.prefix)}`}`;
    }
    setTip(t);
  }, [o, hov, size, m.color, f, why, themeId.value, fontTick.value]);
  return <div class="mplot"><div class="mcap"><span>{m.name}</span><span class="mtip">{tip}</span></div>
    <div class="plot" onPointerMove={e => setHov(e.clientX - e.currentTarget.getBoundingClientRect().left)} onPointerLeave={() => setHov(null)}><canvas ref={cv} data-testid={`math-${m.name}`}></canvas></div></div>;
}
