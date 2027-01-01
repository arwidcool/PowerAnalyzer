// The trigger socket of the unit: direction, what a pulse in does, what sends one out.
import type { ComponentChildren } from 'preact';
import { ext, has, noSet, send, unit, why } from '@/state/unit';
import { arm, disarm, pulsesOut, trig, trigState, setTrig, sendPulse } from '@/state/trigger';
import { outWhen, own, pulsesIn, setOutWhen, setOwn, setUnitDoes, unitDoes } from '@/state/trigport';
import type { InAct, OutWhen } from '@/state/trigportmath';
import { gapText } from '@/state/logicview';
import { Sel } from './LogicParts';
import { Num, SpanFld } from './Trigger';

/** Trigger port limits of the firmware, seconds. */
const DLY_MAX = 0.1, WID_MIN = 3e-6, WID_MAX = 0.1;
const WHENS: [OutWhen, string][] = [['none', 'Button only'], ['trig', 'Trigger'], ['rec', 'Recording starts'], ['on', 'Output on'], ['off', 'Output off'], ['limit', 'Limit reached'], ['step', 'Sequence step'], ['fault', 'Fault']];
const UNIT_ACTS: [InAct, string][] = [['none', 'Does nothing'], ['on', 'Output on'], ['off', 'Output off'], ['seq', 'Start sequence']];
const BY_APP = 'Done by the app, some ms late.';

/** Trigger in as the source. The socket is set to In. */
export function usePortIn() { setTrig({ src: 'X', kind: 'edge' }); if (!noSet('TRIG') && ext.peek()['TRIG:PORT'] !== 'IN') void send('TRIG:PORT IN'); }
export const portHint = () => (trig.value.src === 'X' && ext.value['TRIG:PORT'] !== 'IN' ? 'The socket is not set to In.' : null);
export const PortEdge = () => {
  const no = noSet('TRIG'), e = ext.value['TRIG:EDGE'];
  return <div class="frow"><span>Edge</span><div class="seg sm" title={no}>{[['RISE', 'Rise'], ['FALL', 'Fall']].map(([v, l]) => <button key={v} class={e === v ? 'on' : ''} disabled={!!no} onClick={() => void send(`TRIG:EDGE ${v}`)}>{l}</button>)}</div></div>;
};

const Tog = ({ on, set, label, no }: { on: boolean; set: (v: boolean) => void; label: string; no?: string }) => <button class={`tog ${on ? 'on' : ''}`} role="switch" aria-checked={on} aria-label={label} disabled={!!no} title={no} onClick={() => set(!on)} />;
const Item = ({ n, on, set, no, late, children }: { n: string; on: boolean; set: (v: boolean) => void; no?: string; late?: boolean; children?: ComponentChildren }) =>
  <div class={`pt-i ${on ? 'on' : ''}`} title={no ?? (late ? BY_APP : undefined)}><Tog on={on} set={set} label={n} no={no} /><b>{n}</b>{on && children && <span class="r">{children}</span>}</div>;
const Pick = <T extends string>({ v, opts, set, no }: { v: T; opts: [T, string][]; set: (v: T) => void; no?: string }) => <div class="seg sm" title={no}>{opts.map(([o, n]) => <button key={o} class={v === o ? 'on' : ''} disabled={!!no} onClick={() => set(o)}>{n}</button>)}</div>;

const clock = (d: Date | null) => (d ? d.toTimeString().slice(0, 8) : '-');
/** The pulse as it leaves the socket: what it follows, its delay, its length and its height. */
function PulsePic({ delay, width }: { delay: number; width: number }) {
  return (
    <svg class="pt-pic" viewBox="0 0 252 66" aria-label={`Pulse of 3.3 V, ${gapText(width)} long, ${gapText(delay)} after the event`}>
      <path class="ev" d="M46 6V52" /><path class="w" d={delay > 0 ? 'M8 46H110V16H186V46H244' : 'M8 46H46V16H186V46H244'} />
      <text x="190" y="14">3.3 V</text><text x="8" y="14">Event</text>
      {delay > 0 && <><path class="d" d="M46 56H110" /><text x="78" y="65" class="m">{gapText(delay)}</text></>}
      <path class="d" d={delay > 0 ? 'M110 56H186' : 'M46 56H186'} /><text x={delay > 0 ? 148 : 116} y="65" class="m">{gapText(width)}</text>
    </svg>
  );
}

/** The trigger socket: the left panel, tab In/Out, and the last part of the Trigger tab at the bottom. */
export function PortPanel() {
  const no = noSet('TRIG') || undefined, old = why('TRIG'), port = old ? null : ext.value['TRIG:PORT'] ?? null, more = has('TRIGIN');
  const [dly, wid] = (old ? '' : ext.value['TRIG:PULS'] ?? '').split(',').map(Number), a = own.value, u = unitDoes(), when = outWhen(), p = pulsesIn.value, o = pulsesOut.value;
  const pulse = (d: number, w: number) => void send(`TRIG:PULS ${+Math.min(DLY_MAX, Math.max(0, d)).toFixed(6)},${+Math.min(WID_MAX, Math.max(WID_MIN, w)).toFixed(6)}`);
  const time = (v: number, label: string, set: (v: number) => void) => (isFinite(v) ? <SpanFld value={v} max={DLY_MAX} dis={no} label={label} onSet={set} /> : <span class="fld" title={no}><input disabled placeholder="-" aria-label={label} /></span>);
  const cap = trig.value.src === 'X' && trigState.value !== 'off';
  return (
    <div class="sec portp"><h3>Trigger socket</h3>
      <div class="seg pt-d" role="group" aria-label="Trigger socket" title={no}>{[...(more || port === 'IN' ? [['IN', 'In']] : []), ['OFF', 'Off'], ['OUT', 'Out']].map(([v, l]) => <button key={v} class={port === v ? 'on' : ''} aria-pressed={port === v} disabled={!!no} onClick={() => void send(`TRIG:PORT ${v}`)}>{l}</button>)}</div>
      {old ? <div class="hint">{old}</div> : port === 'IN' && more ? <>
        <div class="kcard pt-c"><div><span>Pulses in</span><b>{p.n}</b></div><div><span>Last</span><b>{clock(p.last)}</b></div></div>
        <div class="hint">Takes 3.3 V and 5 V signals.</div>
        <PortEdge />
        <h4>On a pulse, by the app</h4>
        <Item n="Recording" late on={!!a.rec} set={on => setOwn({ rec: on ? 'start' : '' })}><Pick v={a.rec as string} opts={[['start', 'Start'], ['stop', 'Stop'], ['toggle', 'In turn']]} set={rec => setOwn({ rec: rec as typeof a.rec })} /></Item>
        <Item n="Capture" on={cap} no={no} set={on => { if (on) { setTrig({ src: 'X', kind: 'edge' }); arm(); } else disarm(); }} />
        <Item n="Mark" late on={a.mark} set={mark => setOwn({ mark })} />
        <Item n="Set voltage" late on={a.volt !== null} set={on => setOwn({ volt: on ? unit.peek().setV ?? 0 : null })}>{a.volt !== null && <Num value={a.volt} scale={1} unit="V" digits={3} onSet={v => setOwn({ volt: Math.min(15, Math.max(0, v)) })} />}</Item>
        <Item n="Zero totals" late on={a.zero} set={zero => setOwn({ zero })} />
        <h4>On a pulse, by the unit at once</h4>
        <div class="frow"><span>The unit</span><Sel v={u} label="The unit" dis={no} opts={UNIT_ACTS} set={v => setUnitDoes(v)} /></div>
      </> : port === 'OUT' ? <>
        {isFinite(dly) && isFinite(wid) && <PulsePic delay={dly} width={wid} />}
        <div class="frow"><span>Send on</span><Sel v={when} label="Send on" dis={no} opts={more ? WHENS : WHENS.slice(0, 3)} set={setOutWhen} /></div>
        {(when === 'trig' || when === 'rec') && <div class="hint">{BY_APP}</div>}
        <div class="frow"><span>Delay</span>{time(dly, 'Delay', v => pulse(v, wid))}</div>
        <div class="frow"><span>Width</span>{time(wid, 'Width', v => pulse(dly, v))}</div>
        <button class="btn2 pt-s" disabled={!!no} title={no} onClick={() => void sendPulse()}>Send pulse</button>
        <div class="hint">{o.n ? `${o.n} sent by the app. Last ${clock(o.last)}.` : 'None sent by the app yet.'}</div>
      </> : port ? <div class="hint">In: a pulse starts a recording, a capture, the output or a sequence.<br />Out: the unit sends a pulse.</div> : <div class="hint">No instrument.</div>}
    </div>
  );
}
