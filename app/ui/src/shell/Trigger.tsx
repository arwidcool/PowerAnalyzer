// Trigger dock tab and the armed banner, from the approved mockup screen 03 (trigger).
import { named } from './named';
import { useEffect, useState } from 'preact/hooks';
import { trig, setTrig, trigState, trigCount, trigLast, trigWhy, arm, disarm, type TrigSrc } from '@/state/trigger';
import { link } from '@/state/stream';
import { has, noSet, why } from '@/state/unit';
import { PortEdge, PortPanel, portHint, usePortIn } from './TrigPort';
import { isDesktop } from '@/link/desktop';
import { lineRead, readLine, reading, usePort, whyPort } from '@/state/logic';
import { pinLabel } from '@/state/pins';
import { gapText } from '@/state/logicview';
import { TIME_MAX, TIME_MIN, timeWords } from '@/state/trigtime';
import { Sel } from './LogicParts';
import { span, parseSpan, eng, num, numIn } from './format';
import { digitsOf } from './digits';

const UNIT: Record<TrigSrc, [string, number]> = { I: ['mA', 1e3], V: ['V', 1], P: ['mW', 1e3], D: ['', 1], X: ['', 1] };
/** What the trigger watches, in one list. */
export function Source() {
  const s = trig.value, now = s.src === 'D' ? `D${s.line}` : s.src;
  const opts: [string, string][] = [['I', 'Current'], ['V', 'Voltage'], ['P', 'Power']];
  if (!why('DIGLIST') || s.src === 'D') for (let i = 0; i < 8; i++) opts.push([`D${i}`, `Logic ${pinLabel(i)}`]);
  if (!why('TRIGIN') || s.src === 'X') opts.push(['X', 'Trigger in']);
  return <div class="frow tsrc"><span>Source</span><Sel v={now} label="Source" opts={opts} set={v => { if (v === 'X') usePortIn(); else setTrig(v[0] === 'D' ? { src: 'D', line: Number(v[1]) } : { src: v as TrigSrc }); }} /></div>;
}
/** Said when the source cannot be seen, with the button that helps. */
export function SourceHint() {
  const s = trig.value, no = whyPort('DIGLIST');
  if (s.src === 'X') { const h = portHint(); return h ? <div class="hint warn trighint"><span>{h}</span><button class="mini-btn" disabled={!!noSet('TRIG')} title={noSet('TRIG')} onClick={usePortIn}>Set to In</button></div> : null; }
  if (s.src !== 'D' || lineRead(s.line) !== false) return null;
  const now = reading.value;
  return <div class="hint warn trighint"><span>D{s.line} is not read.{now ? ` ${now} is.` : ''}</span><button class="mini-btn" disabled={!!no} title={no} onClick={() => void readLine(s.line)}>Read D{s.line}</button></div>;
}
/** What the trigger waits for, what fired last, and the button. */
export function TrigCard() {
  const st = trigState.value, n = trigCount.value, on = st !== 'off';
  return (
    <div class={`kcard trigcard ${on ? 'on' : ''}`}>
      <div><span class="pill sm"><i class={on ? 'warn' : 'off'}></i>{on ? trigLabel() : 'Off'}</span><button class={`mini-btn ${on ? '' : 'pri'}`} disabled={!link.value} title={link.value ? undefined : 'No instrument.'} onClick={() => (on ? disarm() : arm())}>{on ? 'Stop' : 'Arm'}</button></div>
      <b>{trigWords()}</b>
      <small>{trigLast.value ? `Last ${trigLast.value.toTimeString().slice(0, 8)}, ${trigWhy.value}. ${n} ${n === 1 ? 'capture' : 'captures'}.` : 'Nothing caught yet.'}</small>
    </div>
  );
}

/** Number field in a display unit, set on Enter. */
export function Num({ value, scale, unit, onSet, digits = 2 }: { value: number; scale: number; unit: string; onSet: (v: number) => void; digits?: number }) {
  const shown = (value * scale).toFixed(digits);
  const [txt, setTxt] = useState(shown);
  const [edit, setEdit] = useState(false);
  useEffect(() => { if (!edit) setTxt(shown); }, [shown, edit]);
  return (
    <span class="fld"><input ref={named} value={txt} onFocus={() => setEdit(true)} onBlur={() => setEdit(false)}
      onInput={e => setTxt((e.target as HTMLInputElement).value)}
      onKeyDown={e => {
        if (e.key === 'Escape') { setTxt(shown); (e.target as HTMLInputElement).blur(); }
        if (e.key !== 'Enter') return;
        if (txt === shown) { (e.target as HTMLInputElement).blur(); return; } // not changed: more digits may be set than are shown
        const v = numIn(txt, unit);
        if (isFinite(v)) { onSet(v / scale); (e.target as HTMLInputElement).blur(); }
      }} /><u>{unit}</u></span>
  );
}

/** Time field: "20 ms", "1.5 s". */
export function SpanFld({ value, onSet, max, dis, label }: { value: number; onSet: (v: number) => void; max: number; dis?: string; label?: string }) {
  const show = (v: number) => (v < 1 ? gapText(v) : span(v)), [txt, setTxt] = useState(show(value));
  useEffect(() => setTxt(show(value)), [value]);
  return (
    <span class="fld" title={dis}><input value={txt} style="width:80px" aria-label={label} disabled={!!dis}
      onInput={e => setTxt((e.target as HTMLInputElement).value)} onBlur={() => setTxt(show(value))}
      onKeyDown={e => {
        if (e.key !== 'Enter') return;
        const v = parseSpan(txt);
        if (isFinite(v) && v >= 0) { onSet(Math.min(max, v)); (e.target as HTMLInputElement).blur(); } else setTxt(show(value));
      }} /></span>
  );
}

const seg = <T extends string>(val: T, opts: [T, string][], set: (v: T) => void, dis = false) => (
  <div class="seg">{opts.map(([v, l]) => <button key={v} class={val === v ? 'on' : ''} disabled={dis} onClick={() => set(v)}>{l}</button>)}</div>
);

export function TriggerPanel() {
  const s = trig.value, [u, k] = UNIT[s.src];
  usePort(s.src === 'D');
  return (
    <div class="trigdock">
      <div class="sec"><h3>Condition</h3>
        <Source />
        <SourceHint />
        {s.src === 'X' ? <PortEdge /> : <>
        <div class="frow"><span>Type</span>{seg(s.kind, [['edge', 'Edge'], ['long', 'Longer'], ['short', 'Shorter'], ['miss', 'Missing']], v => setTrig({ kind: v }))}</div>
        {s.kind === 'edge' ? <div class="frow"><span>Edge</span>{seg(s.edge, [['rise', 'Rise'], ['fall', 'Fall'], ['both', 'Both']], v => setTrig({ edge: v }))}</div>
          : <div class="frow"><span>Pulse</span>{seg(s.high ? 'h' : 'l', s.src === 'D' ? [['h', 'High'], ['l', 'Low']] : [['h', 'Over level'], ['l', 'Under level']], v => setTrig({ high: v === 'h' }))}</div>}
        {s.src !== 'D' && <div class="frow"><span>Level</span><Num value={s.level} scale={k} unit={u} onSet={v => setTrig({ level: v })} digits={digitsOf(s.level * k, s.src === 'V' ? 3 : 2)} /></div>}
        {s.kind !== 'edge' && <div class="frow"><span>{s.kind === 'long' ? 'Longer than' : s.kind === 'short' ? 'Shorter than' : 'No pulse for'}</span><SpanFld value={s.time} max={TIME_MAX} onSet={v => setTrig({ time: Math.max(TIME_MIN, v) })} /></div>}
        {s.src !== 'D' && <div class="frow" title="How far back past the level before the next one counts. Keeps noise out."><span>Hysteresis</span><Num value={s.hyst} scale={100} unit="%" digits={0} onSet={v => setTrig({ hyst: Math.min(0.9, Math.max(0, v)) })} /></div>}
        </>}
        <div class="frow"><span>Hold-off</span><SpanFld value={s.holdoff} max={60} onSet={v => setTrig({ holdoff: v })} /></div>
      </div>
      <div class="sec"><h3>Capture</h3>
        <TrigCard />
        <div class="frow"><span>Mode</span>{seg(s.mode, [['auto', 'Auto'], ['normal', 'Normal'], ['single', 'Single']], v => setTrig({ mode: v }))}</div>
        <div class="frow"><span>Length</span><SpanFld value={s.length} max={20} onSet={v => setTrig({ length: Math.max(0.0005, v) })} /></div>
        <div class="frow"><span>Before trigger</span><Num value={s.pre} scale={100} unit="%" digits={0} onSet={v => setTrig({ pre: Math.min(1, Math.max(0, v)) })} /></div>
        {isDesktop() && <div class="frow"><span>Save each capture</span><button class={`tog ${s.save ? 'on' : ''}`} aria-label="Save each capture" title="In Documents, PowerAnalyzer." onClick={() => setTrig({ save: !s.save })}></button></div>}
      </div>
      {!!link.value && (has('TRIG') || has('TRIGIN')) && <PortPanel />}
    </div>
  );
}

/** What the trigger waits for, in words: "Current rises past 10 mA." */
export function trigWords() {
  const s = trig.value, [u, k] = UNIT[s.src];
  if (s.kind !== 'edge' && s.src !== 'X') return timeWords(s, `${+(s.level * k).toFixed(3)} ${u}`, span(s.time));
  if (s.src === 'X') return 'Pulse on Trigger in.';
  if (s.src === 'D') return `D${s.line} ${s.edge === 'rise' ? 'rises' : s.edge === 'fall' ? 'falls' : 'changes'}.`;
  const what = s.src === 'I' ? 'Current' : s.src === 'V' ? 'Voltage' : 'Power';
  const how = s.edge === 'rise' ? 'rises past' : s.edge === 'fall' ? 'falls past' : 'crosses';
  return `${what} ${how} ${(s.level * k).toFixed(digitsOf(s.level * k, 0))} ${u}.`;
}

export function TrigBanner() {
  const st = trigState.value; if (st === 'off') return null;
  const s = trig.value, n = trigCount.value;
  const mode = s.mode === 'auto' ? 'Auto' : s.mode === 'normal' ? 'Normal' : 'Single';
  return (
    <div class="banner warn trigban">
      <b>{st === 'catching' ? 'Triggered' : 'Armed'}</b>{trigWords()} {mode} mode, {n} {n === 1 ? 'capture' : 'captures'} so far.
      {trigLast.value && <span class="mut"> Last {trigLast.value.toTimeString().slice(0, 8)}.</span>}
      <span class="br">{s.mode !== 'single' && <button class="mini-btn" onClick={() => { setTrig({ mode: 'single' }); }}>Single</button>}
        <button class="mini-btn" onClick={disarm}>Stop</button></span>
    </div>
  );
}

export const trigLabel = () => (trigState.value === 'off' ? 'Off' : trigState.value === 'armed' ? 'Armed' : 'Triggered');
export { eng };
