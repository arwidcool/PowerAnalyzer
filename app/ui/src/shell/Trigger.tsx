// Trigger dock tab and the armed banner, from the approved mockup screen 03 (trigger).
import { useEffect, useState } from 'preact/hooks';
import { trig, setTrig, trigState, trigCount, trigLast, arm, disarm, sendPulse, type TrigSrc } from '@/state/trigger';
import { link } from '@/state/stream';
import { ext, send, why, noSet } from '@/state/unit';
import { isDesktop } from '@/link/desktop';
import { port, usePort } from '@/state/logic';
import { PROTO_MASK } from '@/state/logicmath';
import { TIME_MAX, TIME_MIN, timeWords } from '@/state/trigtime';
import { Sel } from './LogicParts';
import { span, parseSpan, eng, num, numIn } from './format';
import { digitsOf } from './digits';

const UNIT: Record<TrigSrc, [string, number]> = { I: ['mA', 1e3], V: ['V', 1], P: ['mW', 1e3], D: ['', 1] };
export const LINES: [number, string][] = Array.from({ length: 8 }, (_, i) => [i, `D${i}`]);
/** Said when the line chosen is not in the stream, so the trigger cannot see it. */
export const lineHint = () => { const s = trig.value, p = port.value; return s.src !== 'D' ? null : p && (p.listen === 'OFF' || !(PROTO_MASK[p.listen] >> s.line & 1)) ? 'Not sampled. Turn on Listen in Logic.' : null; };

/** Number field in a display unit, set on Enter. */
export function Num({ value, scale, unit, onSet, digits = 2 }: { value: number; scale: number; unit: string; onSet: (v: number) => void; digits?: number }) {
  const shown = (value * scale).toFixed(digits);
  const [txt, setTxt] = useState(shown);
  const [edit, setEdit] = useState(false);
  useEffect(() => { if (!edit) setTxt(shown); }, [shown, edit]);
  return (
    <span class="fld"><input value={txt} onFocus={() => setEdit(true)} onBlur={() => setEdit(false)}
      onInput={e => setTxt((e.target as HTMLInputElement).value)}
      onKeyDown={e => {
        if (e.key === 'Escape') { setTxt(shown); (e.target as HTMLInputElement).blur(); }
        if (e.key !== 'Enter') return;
        const v = numIn(txt, unit);
        if (isFinite(v)) { onSet(v / scale); (e.target as HTMLInputElement).blur(); }
      }} /><u>{unit}</u></span>
  );
}

/** Time field: "20 ms", "1.5 s". */
function SpanFld({ value, onSet, max }: { value: number; onSet: (v: number) => void; max: number }) {
  const [txt, setTxt] = useState(span(value));
  useEffect(() => setTxt(span(value)), [value]);
  return (
    <span class="fld"><input value={txt} style="width:80px"
      onInput={e => setTxt((e.target as HTMLInputElement).value)} onBlur={() => setTxt(span(value))}
      onKeyDown={e => {
        if (e.key !== 'Enter') return;
        const v = parseSpan(txt);
        if (isFinite(v) && v >= 0) { onSet(Math.min(max, v)); (e.target as HTMLInputElement).blur(); } else setTxt(span(value));
      }} /></span>
  );
}

const seg = <T extends string>(val: T, opts: [T, string][], set: (v: T) => void, dis = false) => (
  <div class="seg">{opts.map(([v, l]) => <button key={v} class={val === v ? 'on' : ''} disabled={dis} onClick={() => set(v)}>{l}</button>)}</div>
);

/** Trigger port limits of the firmware, seconds. */
const DLY_MAX = 0.1, WID_MIN = 3e-6, WID_MAX = 0.1;

export function TriggerPanel() {
  const s = trig.value, [u, k] = UNIT[s.src];
  usePort(s.src === 'D');
  const no = noSet('TRIG'), old = why('TRIG'), port = old ? null : ext.value['TRIG:PORT'] ?? null, out = port === 'OUT';
  const [dly, wid] = (old ? '' : ext.value['TRIG:PULS'] ?? '').split(',').map(Number);
  const pulse = (d: number, w: number) => void send(`TRIG:PULS ${+Math.min(DLY_MAX, Math.max(0, d)).toFixed(6)},${+Math.min(WID_MAX, Math.max(WID_MIN, w)).toFixed(6)}`);
  const noOut = no ?? (out ? undefined : 'Set the port to Out.');
  return (
    <div class="trigdock">
      <div class="sec"><h3>Condition</h3>
        <div class="frow"><span>Source</span><div class="seg">
          {(['I', 'V', 'P'] as TrigSrc[]).map(v => <button key={v} class={s.src === v ? 'on' : ''} onClick={() => setTrig({ src: v })}>{v}</button>)}
          <button style="flex:1.7" class={s.src === 'D' ? 'on' : ''} disabled={!!why('DIGLIST')} title={why('DIGLIST')} onClick={() => setTrig({ src: 'D' })}>Logic</button></div></div>
        <div class="frow"><span>Type</span>{seg(s.kind, [['edge', 'Edge'], ['long', 'Longer'], ['short', 'Shorter'], ['miss', 'Missing']], v => setTrig({ kind: v }))}</div>
        {s.kind === 'edge' ? <div class="frow"><span>Edge</span>{seg(s.edge, [['rise', 'Rise'], ['fall', 'Fall'], ['both', 'Both']], v => setTrig({ edge: v }))}</div>
          : <div class="frow"><span>Pulse</span>{seg(s.high ? 'h' : 'l', s.src === 'D' ? [['h', 'High'], ['l', 'Low']] : [['h', 'Over level'], ['l', 'Under level']], v => setTrig({ high: v === 'h' }))}</div>}
        {s.src === 'D' ? <div class="frow"><span>Line</span><Sel v={s.line} label="Line" opts={LINES} set={v => setTrig({ line: v })} /></div>
          : <div class="frow"><span>Level</span><Num value={s.level} scale={k} unit={u} onSet={v => setTrig({ level: v })} digits={digitsOf(s.level * k, s.src === 'V' ? 3 : 2)} /></div>}
        {s.kind !== 'edge' && <div class="frow"><span>{s.kind === 'long' ? 'Longer than' : s.kind === 'short' ? 'Shorter than' : 'No pulse for'}</span><SpanFld value={s.time} max={TIME_MAX} onSet={v => setTrig({ time: Math.max(TIME_MIN, v) })} /></div>}
        {s.src !== 'D' && <div class="frow" title="How far back past the level before the next one counts. Keeps noise out."><span>Hysteresis</span><Num value={s.hyst} scale={100} unit="%" digits={0} onSet={v => setTrig({ hyst: Math.min(0.9, Math.max(0, v)) })} /></div>}
        {lineHint() && <div class="hint warn">{lineHint()}</div>}
        <div class="frow"><span>Hold-off</span><SpanFld value={s.holdoff} max={60} onSet={v => setTrig({ holdoff: v })} /></div>
      </div>
      <div class="sec"><h3>Window</h3>
        <div class="frow"><span>Mode</span>{seg(s.mode, [['auto', 'Auto'], ['normal', 'Normal'], ['single', 'Single']], v => setTrig({ mode: v }))}</div>
        <div class="frow"><span>Length</span><SpanFld value={s.length} max={20} onSet={v => setTrig({ length: Math.max(0.0005, v) })} /></div>
        <div class="frow"><span>Before trigger</span><Num value={s.pre} scale={100} unit="%" digits={0} onSet={v => setTrig({ pre: Math.min(1, Math.max(0, v)) })} /></div>
        <div class="frow"><span>Save each capture</span><button class={`tog ${s.save && isDesktop() ? 'on' : ''}`} aria-label="Save each capture" disabled={!isDesktop()} title={isDesktop() ? 'In Documents, PowerAnalyzer.' : 'Needs the desktop app.'} onClick={() => setTrig({ save: !s.save })}></button></div>
        <div class="frow"><span></span><span style="display:flex;gap:8px">
          {trigState.value === 'off'
            ? <button class="mini-btn" disabled={!link.value} onClick={arm}>Arm</button>
            : <button class="mini-btn" onClick={disarm}>Stop</button>}
        </span></div>
      </div>
      <div class="sec"><h3>Trigger port</h3>
        <div class="frow"><span>Direction</span><div class="seg" title={no}>{[['OFF', 'Off'], ['IN', 'In'], ['OUT', 'Out']].map(([v, l]) => <button key={v} class={port === v ? 'on' : ''} disabled={!!no} onClick={() => void send(`TRIG:PORT ${v}`)}>{l}</button>)}</div></div>
        <div class="frow"><span>Pulse on trigger</span><button class={`tog ${s.pulse && out ? 'on' : ''}`} aria-label="Pulse on trigger" disabled={!!noOut} title={noOut ?? 'Sent by the app, some ms late.'} onClick={() => setTrig({ pulse: !s.pulse })}></button></div>
        <div class="frow"><span>Delay</span>{isFinite(dly) && !no ? <Num value={dly} scale={1e6} unit="µs" digits={0} onSet={v => pulse(v, wid)} /> : <span class="fld" title={no}><input disabled value={isFinite(dly) ? String(Math.round(dly * 1e6)) : ''} placeholder="-" /><u>µs</u></span>}</div>
        <div class="frow"><span>Width</span>{isFinite(wid) && !no ? <Num value={wid} scale={1e6} unit="µs" digits={0} onSet={v => pulse(dly, v)} /> : <span class="fld" title={no}><input disabled value={isFinite(wid) ? String(Math.round(wid * 1e6)) : ''} placeholder="-" /><u>µs</u></span>}</div>
        <div class="frow"><span></span><button class="mini-btn" disabled={!!noOut} title={noOut} onClick={() => void sendPulse()}>Send pulse</button></div>
      </div>
    </div>
  );
}

/** What the trigger waits for, in words: "Current rises past 10 mA." */
export function trigWords() {
  const s = trig.value, [u, k] = UNIT[s.src];
  if (s.kind !== 'edge') return timeWords(s, `${+(s.level * k).toFixed(3)} ${u}`, span(s.time));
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
