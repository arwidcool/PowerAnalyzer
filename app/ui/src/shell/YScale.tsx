// Y scale (screen 71): the button on the plot's tool row and its panel. Each track fits, keeps typed limits or only
// grows. The maths is in state/ymath.ts, the state in state/yscale.ts.
import { winOf } from '@/state/popout';
import { useEffect, useRef, useState } from 'preact/hooks';
import { logI, type TrackId } from '@/state/view';
import { yOpen, yScale, yShown, setMode, setLimits, fitAll, clearHold, anyHold, allFit, logRefuses } from '@/state/yscale';
import { checkLimits, limitText, parseLimit, roundLimits, type YMode } from '@/state/ymath';

const ROWS: { k: TrackId; name: string; u: string }[] = [{ k: 'I', name: 'Current', u: 'A' }, { k: 'V', name: 'Voltage', u: 'V' }, { k: 'P', name: 'Power', u: 'W' }];
const MODES: [YMode, string][] = [['fit', 'Fit'], ['fixed', 'Fixed'], ['max', 'Max hold']];

function Limits({ k, name, u }: { k: TrackId; name: string; u: string }) {
  const t = yScale.value[k], log = k === 'I' && logI.value;
  const now = [limitText(t.lo ?? 0, u), limitText(t.hi ?? 1, u)];
  const [txt, setTxt] = useState(now), [bad, setBad] = useState<{ err: string; at: string } | null>(null);
  useEffect(() => { setTxt(now); setBad(null); }, [t.lo, t.hi]);
  const keep = () => {
    if (txt[0] === now[0] && txt[1] === now[1]) { setBad(null); return; }
    const v = txt.map((x, i) => parseLimit(x, u, now[i].split(' ')[1]));
    const r = checkLimits(v[0], v[1], log, k === 'I');
    if ('err' in r) { setBad(r); return; }
    setBad(null); setTxt([limitText(r.lo, u), limitText(r.hi, u)]); setLimits(k, r.lo, r.hi);
  };
  const fld = (i: 0 | 1) => (
    <span class={`fld ${bad && (bad.at === 'both' || bad.at === (i ? 'hi' : 'lo')) ? 'bad' : ''}`}><input value={txt[i]} aria-label={`${name} ${i ? 'high' : 'low'}`}
      onFocus={e => (e.target as HTMLInputElement).select()} onInput={e => { const v = (e.target as HTMLInputElement).value; setTxt(o => (i ? [o[0], v] : [v, o[1]])); }}
      onBlur={keep} onKeyDown={e => { if (e.key === 'Enter') keep(); if (e.key === 'Escape') { e.stopPropagation(); if (bad || txt[0] !== now[0] || txt[1] !== now[1]) { setTxt(now); setBad(null); } else yOpen.value = false; } }} /></span>);
  const why = bad?.err ?? (logRefuses(k, log) ? 'A log axis needs a low above 0. Fit is used.' : null);
  return <><div class="ylim">{fld(0)}<span>to</span>{fld(1)}</div>{why && <div class="yerr" role="alert">{why}</div>}</>;
}

export function YScaleBtn() {
  const open = yOpen.value, btn = useRef<HTMLButtonElement>(null), box = useRef<HTMLDivElement>(null);
  const [pos, setPos] = useState<{ top: number; right: number } | null>(null);
  useEffect(() => {
    if (!open) { setPos(null); return; }
    const W = winOf(btn.current), r = btn.current!.getBoundingClientRect();
    setPos({ top: Math.round(r.bottom) + 6, right: Math.max(8, Math.min(W.innerWidth - 438, Math.round(W.innerWidth - r.right - 60))) });
    const key = (e: KeyboardEvent) => { if (e.key === 'Escape' && !(e.target as HTMLElement).closest?.('.ylim')) { yOpen.value = false; e.stopPropagation(); } };
    const down = (e: MouseEvent) => { const t = e.target as HTMLElement; if (!box.current?.contains(t) && !btn.current?.contains(t)) yOpen.value = false; };
    addEventListener('keydown', key, true); addEventListener('mousedown', down);
    return () => { removeEventListener('keydown', key, true); removeEventListener('mousedown', down); };
  }, [open]);
  const pick = (k: TrackId, m: YMode) => {
    const t = yScale.peek()[k], log = k === 'I' && logI.peek(), s = yShown[k];
    if (t.mode === m) return;
    const kept = t.lo !== null && t.hi !== null && !(log && t.lo <= 0);
    setMode(k, m, m === 'fixed' && !kept && s ? roundLimits(s, log) : undefined);
  };
  return (
    <>
      <button ref={btn} class={`dtool ${open || allFit.value ? 'on' : ''}`} aria-haspopup="dialog" aria-expanded={open} title={allFit.value ? 'Every track fits' : 'Fixed limits or max hold set'} onClick={() => (yOpen.value = !open)}>Y scale</button>
      {open && pos && (
        <div class="apop ypop" ref={box} role="dialog" aria-label="Y scale" style={`top:${pos.top}px;right:${pos.right}px`}>
          <h3>Y scale</h3>
          {ROWS.map(r => (
            <div class="yrow" key={r.k}><span>{r.name}</span>
              <div class="seg sm">{MODES.map(([m, n]) => <button key={m} class={yScale.value[r.k].mode === m ? 'on' : ''} aria-pressed={yScale.value[r.k].mode === m} disabled={m === 'fixed' && yScale.value[r.k].lo === null && !yShown[r.k]} onClick={() => pick(r.k, m)}>{n}</button>)}</div>
              {yScale.value[r.k].mode === 'fixed' && <Limits k={r.k} name={r.name} u={r.u} />}
            </div>))}
          <div class="ybtns"><button class="btn2" onClick={fitAll}>Fit all</button><button class="btn2" disabled={!anyHold.value} title={anyHold.value ? undefined : 'No track on max hold.'} onClick={clearHold}>Clear hold</button></div>
        </div>
      )}
    </>
  );
}
