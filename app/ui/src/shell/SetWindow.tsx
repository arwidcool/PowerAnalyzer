// The set window (mockup screen 63): a fixed value, a battery (mockup 65) or a sequence. The current limit button
// opens it for the limit. Nothing is sent before Set. Enter sets, Esc closes.
import { InDoc } from './popout';
import { barRoom } from '@/state/popout';
import { useEffect, useLayoutEffect, useRef, useState } from 'preact/hooks';
import { readout, link } from '@/state/stream';
import { unit, why, locked, sendAll, battery } from '@/state/unit';
import { AT_LIMIT, atLimit, limitDelay, nearDelay, type AtLimit } from '@/state/atlimit';
import { setWin, closeSet, savedOf, setValue, text, unitOf, scaleOf, digitsOf, topOf, clampTo, type Tab } from '@/state/volt';
import type { LimitKind } from '@/state/limits';
import { numIn } from './format';
import { Scale } from './Scale';
import { BatteryPick } from './BatteryPick';
import { BatteryRun } from './BatteryRun';
import { focusNow } from './focus';
import { SeqTab } from './Sequence';
import { MaxNote } from './Limits';

const STEPS: Record<LimitKind, [string, number][]> = {
  V: [['1 mV', 0.001], ['10 mV', 0.01], ['100 mV', 0.1], ['1 V', 1]],
  I: [['0.1 mA', 0.0001], ['1 mA', 0.001], ['10 mA', 0.01], ['100 mA', 0.1]],
};
const step = { V: 0.1, I: 0.01 };

function Fixed({ k }: { k: LimitKind }) {
  const u = unit.value, now = k === 'V' ? u.setV : u.limitA;
  const [v, setV] = useState(now ?? 0);
  const [txt, setTxt] = useState<string | null>(null);
  const [st, setSt] = useState(step[k]);
  const [naming, setNaming] = useState<{ old: string | null; name: string } | null>(null);
  const input = useRef<HTMLInputElement>(null);
  const list = savedOf(k);
  // Until one is picked: the unit's own, also when its answer comes after the window.
  const had = atLimit.value, [picked, setMode] = useState<AtLimit | null>(null), mode = picked ?? had;
  const [typed, setMs] = useState<string | null>(null), ms = typed ?? String(Math.round((limitDelay.value ?? 0.1) * 1000));
  const wait = numIn(ms, 'ms') / 1000, waitOk = mode !== 'TRIP' || (isFinite(wait) && wait > 0);
  useEffect(() => { input.current?.focus(); input.current?.select(); }, []);
  const shown = txt ?? (v * scaleOf(k)).toFixed(digitsOf(k));
  const parsed = txt === null ? v : numIn(txt, unitOf(k)) / scaleOf(k);
  const good = isFinite(parsed) && parsed >= 0 && parsed <= topOf(k) + 1e-9;
  const put = (x: number) => { setV(clampTo(k, x)); setTxt(null); };
  const nudge = (d: number) => put((good ? parsed : v) + d * st);
  const apply = async () => {
    if (!good || !waitOk) return;
    const x = clampTo(k, parsed), more = k === 'I' && mode ? [...(mode === 'TRIP' ? [`CURR:LIM:DEL ${nearDelay(wait)}`] : []), ...(mode !== had ? [`CURR:LIM:MODE ${mode}`] : [])] : [];
    if (await (more.length ? sendAll([`CURR:LIM ${+x.toFixed(6)}`, ...more]) : setValue(k, x))) closeSet();
  };
  const keep = () => {
    const name = naming!.name.trim().slice(0, 24);
    if (!name || !good) return;
    list.value = naming!.old === null ? [...list.peek().filter(p => p.name !== name), { name, v: clampTo(k, parsed) }].sort((a, b) => a.v - b.v)
      : list.peek().filter(p => p.name !== name || p.name === naming!.old).map(p => (p.name === naming!.old ? { ...p, name } : p));
    setNaming(null);
  };
  return (
    <>
      <div class="sw-val">
        <button class="btn2 pm" aria-label="Down" onClick={() => nudge(-1)}>−</button>
        <span class={`sw-field ${good ? '' : 'bad'}`}><input ref={input} value={shown} aria-label={k === 'V' ? 'Voltage' : 'Current limit'} inputMode="decimal"
          style={`width:${Math.max(4, shown.length)}ch`}
          onInput={e => setTxt((e.target as HTMLInputElement).value)}
          onKeyDown={e => {
            if (e.key === 'Enter') { e.preventDefault(); e.stopPropagation(); void apply(); }
            if (e.key === 'ArrowUp' || e.key === 'ArrowDown') { e.preventDefault(); nudge(e.key === 'ArrowUp' ? 1 : -1); }
          }} /><small>{unitOf(k)}</small></span>
        <button class="btn2 pm" aria-label="Up" onClick={() => nudge(1)}>+</button>
      </div>
      <div class="sw-step"><span>Step<MaxNote k={k} /></span><div class="seg sm">{STEPS[k].map(([l, s]) => <button key={l} class={s === st ? 'on' : ''} onClick={() => { step[k] = s; setSt(s); }}>{l}</button>)}</div></div>
      <div class="sw-scale"><Scale k={k} big set={good ? parsed : v} now={link.value ? (k === 'V' ? readout.value.volts : readout.value.amps) : NaN} onMove={put} onPick={put} /></div>
      <div class="sw-chips">
        {list.value.map(p => (
          <div class={`chipb ${good && Math.abs(p.v - parsed) < 1e-9 ? 'on' : ''}`} key={p.name}>
            <button class="main" onClick={() => put(p.v)}><b>{text(k, p.v).replace(/(\.\d{3})0 V$/, '$1 V')}</b><small>{p.name}</small></button>
            <span class="acts"><button title="Rename" aria-label={`Rename ${p.name}`} onClick={() => setNaming({ old: p.name, name: p.name })}>✎</button>
              <button title="Remove" aria-label={`Remove ${p.name}`} onClick={() => (list.value = list.peek().filter(x => x.name !== p.name))}>×</button></span>
          </div>
        ))}
        <button class="btn2 add" title="Save this value" aria-label="Save this value" disabled={!good || list.value.length >= 8} onClick={() => setNaming({ old: null, name: '' })}>+</button>
      </div>
      {naming && <div class="sw-name"><span class="fld"><input value={naming.name} ref={focusNow} placeholder="Name" aria-label="Name of the value" maxLength={24}
        onInput={e => setNaming({ ...naming, name: (e.target as HTMLInputElement).value })}
        onKeyDown={e => { if (e.key === 'Enter') { e.preventDefault(); e.stopPropagation(); keep(); } if (e.key === 'Escape') { e.stopPropagation(); setNaming(null); } }} /></span>
        <button class="btn2 sm" disabled={!naming.name.trim()} onClick={keep}>Save</button><button class="btn2 sm" onClick={() => setNaming(null)}>Cancel</button></div>}
      {k === 'I' && mode && <>
        <div class="sw-step sw-atl"><span>At the limit</span><div class="seg sm" role="group" aria-label="At the limit">{Object.entries(AT_LIMIT).map(([l, m]) =>
          <button key={m} class={m === mode ? 'on' : ''} aria-pressed={m === mode} onClick={() => setMode(m)}>{l}</button>)}</div></div>
        {mode === 'TRIP' && <div class="sw-step"><span>Turn off after</span><span class={`fld ${waitOk ? '' : 'bad'}`} title="1 ms to 10 s"><input value={ms} aria-label="Turn off after" inputMode="decimal"
          onInput={e => setMs((e.target as HTMLInputElement).value)} onBlur={() => { if (waitOk) setMs(String(Math.round(nearDelay(wait) * 1000))); }}
          onKeyDown={e => { if (e.key === 'Enter') { e.preventDefault(); e.stopPropagation(); void apply(); } }} /><u>ms</u></span></div>}
      </>}
      <div class="sw-foot">
        {k === 'V' && !!battery.value?.state && <span class="mut">Ends battery mode</span>}
        <span class="now"><span class="mut">Now</span> <b class={k === 'V' ? 'cv' : 'ci'}>{now === null ? '-' : text(k, now)}</b> <span class="mut">→</span> <b>{good ? text(k, parsed) : '-'}</b></span>
        <span class="sp"></span>
        <button class="btn2" onClick={closeSet}>Cancel</button>
        <button class="btn2 pri" disabled={!good || !waitOk || !!locked.value} title={locked.value} onClick={() => void apply()}>Set {good ? text(k, parsed) : ''}</button>
      </div>
    </>
  );
}

/** The running battery, or the choice of one. */
function BattTab() {
  const [other, setOther] = useState(false);
  return battery.value?.state && !other ? <BatteryRun meanA={link.value ? readout.value.amps : NaN} win={{ other: () => setOther(true), done: closeSet }} />
    : <BatteryPick onCancel={() => (other && battery.peek()?.state ? setOther(false) : closeSet())} />;
}

export function SetWindow() {
  const w = setWin.value;
  const box = useRef<HTMLDivElement>(null);
  const [pos, setPos] = useState<[number, number]>([0, 0]);
  useLayoutEffect(() => {
    const el = box.current; if (!w || !el) return;
    const v = w.doc?.defaultView ?? window, bar = v.name === 'pa-bar';
    if (bar) barRoom(150 + el.offsetHeight);
    setPos([Math.max(8, Math.min(w.x, v.innerWidth - el.offsetWidth - 8)), bar ? w.y : Math.max(8, Math.min(w.y, v.innerHeight - el.offsetHeight - 8))]);
    return bar ? () => barRoom(0) : undefined;
  }, [w?.x, w?.y, w?.tab, w?.k]);
  useEffect(() => {
    if (!w) return;
    const key = (e: KeyboardEvent) => {
      // A name field inside handles its own Esc first.
      if (e.key === 'Escape' && !(e.target as HTMLElement).closest?.('.sw-name, .bfoot .fld')) { e.stopPropagation(); closeSet(); }
    };
    const down = (e: PointerEvent) => {
      const t = e.target as HTMLElement;
      if (!t.closest('.setwin') && !t.closest('[data-set]') && !t.closest('.toasts') && !t.closest('.toast')) closeSet();
    };
    addEventListener('keydown', key, true); addEventListener('pointerdown', down, true);
    return () => { removeEventListener('keydown', key, true); removeEventListener('pointerdown', down, true); };
  }, [!!w]);
  if (!w) return null;
  const tab = (t: Tab, lab: string) => <button class={w.tab === t ? 'on' : ''} title={t === 'fixed' ? undefined : why(t === 'battery' ? 'BATT' : 'SEQ')}
    onClick={() => (setWin.value = { ...w, tab: t })}>{lab}</button>;
  return (
    <InDoc doc={w.doc}><div ref={box} class={`setwin ${w.tab}`} role="dialog" aria-label={w.k === 'V' ? 'Set voltage' : 'Current limit'} style={`left:${pos[0]}px;top:${pos[1]}px`}>
      {w.k === 'V' ? <div class="sw-tabs"><div class="seg sm">{tab('fixed', 'Fixed')}{tab('battery', 'Battery')}{tab('seq', 'Sequence')}</div></div>
        : <div class="sw-tabs"><b>Current limit</b></div>}
      {w.tab === 'battery' ? <BattTab /> : w.tab === 'seq' ? <SeqTab /> : <Fixed key={w.k} k={w.k} />}
    </div></InDoc>
  );
}
