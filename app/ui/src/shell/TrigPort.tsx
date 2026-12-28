// The trigger port of the unit: direction, what a pulse in does, what sends one out.
import type { ComponentChildren } from 'preact';
import { ext, has, noSet, send, unit, why } from '@/state/unit';
import { arm, disarm, trig, trigState, setTrig, sendPulse, type TrigSrc } from '@/state/trigger';
import { outWhen, own, pulsesIn, setOutWhen, setOwn, setUnitDoes, unitDoes } from '@/state/trigport';
import type { InAct, OutWhen } from '@/state/trigportmath';
import { Num } from './Trigger';

/** Trigger port limits of the firmware, seconds. */
const DLY_MAX = 0.1, WID_MIN = 3e-6, WID_MAX = 0.1;
const WHENS: [OutWhen, string][] = [['none', 'Button only'], ['trig', 'Trigger'], ['rec', 'Recording starts'], ['on', 'Output on'], ['off', 'Output off'], ['limit', 'Limit reached'], ['step', 'Sequence step'], ['fault', 'Fault']];
const BY_APP = 'Done by the app, some ms late.';

/** The source button for the port. Picked, the port is set to In. */
export const PortSrc = () => {
  const no = why('TRIGIN'), on = trig.value.src === 'X';
  return <button style="flex:1.4" class={on ? 'on' : ''} disabled={!!no} title={no} onClick={() => { setTrig({ src: 'X' as TrigSrc, kind: 'edge' }); if (!noSet('TRIG') && ext.peek()['TRIG:PORT'] !== 'IN') void send('TRIG:PORT IN'); }}>Port</button>;
};
export const portHint = () => (trig.value.src === 'X' && ext.value['TRIG:PORT'] !== 'IN' ? 'Set the trigger port to In.' : null);
export const PortEdge = () => {
  const no = noSet('TRIG'), e = ext.value['TRIG:EDGE'];
  return <div class="frow"><span>Edge</span><div class="seg sm" title={no}>{[['RISE', 'Rise'], ['FALL', 'Fall']].map(([v, l]) => <button key={v} class={e === v ? 'on' : ''} disabled={!!no} onClick={() => void send(`TRIG:EDGE ${v}`)}>{l}</button>)}</div></div>;
};

const Tog = ({ on, set, label, no }: { on: boolean; set: (v: boolean) => void; label: string; no?: string }) => <button class={`tog ${on ? 'on' : ''}`} role="switch" aria-checked={on} aria-label={label} disabled={!!no} title={no} onClick={() => set(!on)} />;
const Item = ({ n, on, set, no, late, children }: { n: string; on: boolean; set: (v: boolean) => void; no?: string; late?: boolean; children?: ComponentChildren }) =>
  <div class={`pt-i ${on ? 'on' : ''}`} title={no ?? (late ? BY_APP : undefined)}><Tog on={on} set={set} label={n} no={no} /><b>{n}</b>{on && children && <span class="r">{children}</span>}</div>;
const Pick = <T extends string>({ v, opts, set, no }: { v: T; opts: [T, string][]; set: (v: T) => void; no?: string }) => <div class="seg sm" title={no}>{opts.map(([o, n]) => <button key={o} class={v === o ? 'on' : ''} disabled={!!no} onClick={() => set(o)}>{n}</button>)}</div>;

/** The left panel, tab Port. */
export function PortPanel() {
  const no = noSet('TRIG') || undefined, old = why('TRIG'), port = old ? null : ext.value['TRIG:PORT'] ?? null, more = has('TRIGIN');
  const [dly, wid] = (old ? '' : ext.value['TRIG:PULS'] ?? '').split(',').map(Number), a = own.value, u = unitDoes(), when = outWhen(), p = pulsesIn.value;
  const pulse = (d: number, w: number) => void send(`TRIG:PULS ${+Math.min(DLY_MAX, Math.max(0, d)).toFixed(6)},${+Math.min(WID_MAX, Math.max(WID_MIN, w)).toFixed(6)}`);
  const us = (v: number, set: (v: number) => void) => isFinite(v) && !no ? <Num value={v} scale={1e6} unit="µs" digits={0} onSet={set} /> : <span class="fld" title={no}><input disabled value={isFinite(v) ? String(Math.round(v * 1e6)) : ''} placeholder="-" /><u>µs</u></span>;
  const cap = trig.value.src === 'X' && trigState.value !== 'off', does = (x: InAct) => (on: boolean) => setUnitDoes(on ? x : 'none');
  return (
    <div class="sec portp"><h3>Trigger port</h3>
      <div class="seg pt-d" role="group" aria-label="Trigger port" title={no}>{[...(more || port === 'IN' ? [['IN', 'In']] : []), ['OFF', 'Off'], ['OUT', 'Out']].map(([v, l]) => <button key={v} class={port === v ? 'on' : ''} aria-pressed={port === v} disabled={!!no} onClick={() => void send(`TRIG:PORT ${v}`)}>{l}</button>)}</div>
      {old ? <div class="hint">{old}</div> : port === 'IN' && more ? <>
        <div class="kcard pt-c"><div><span>Pulses in</span><b>{p.n}</b></div><div><span>Last</span><b>{p.last ? p.last.toTimeString().slice(0, 8) : '-'}</b></div></div>
        <PortEdge />
        <h4>On a pulse</h4>
        <Item n="Capture" on={cap} no={no} set={on => { if (on) { setTrig({ src: 'X', kind: 'edge' }); arm(); } else disarm(); }} />
        <Item n="Mark" late on={a.mark} set={mark => setOwn({ mark })} />
        <Item n="Recording" late on={!!a.rec} set={on => setOwn({ rec: on ? 'start' : '' })}><Pick v={a.rec as string} opts={[['start', 'Start'], ['stop', 'Stop'], ['toggle', 'Toggle']]} set={rec => setOwn({ rec: rec as typeof a.rec })} /></Item>
        <Item n="Set voltage" late on={a.volt !== null} set={on => setOwn({ volt: on ? unit.peek().setV ?? 0 : null })}>{a.volt !== null && <Num value={a.volt} scale={1} unit="V" digits={3} onSet={v => setOwn({ volt: Math.min(15, Math.max(0, v)) })} />}</Item>
        <Item n="Zero totals" late on={a.zero} set={zero => setOwn({ zero })} />
        <h4>One of these</h4>
        <Item n="Output" no={no} on={u === 'on' || u === 'off'} set={on => setUnitDoes(on ? 'on' : 'none')}><Pick v={u as string} opts={[['on', 'On'], ['off', 'Off']]} no={no} set={v => setUnitDoes(v as InAct)} /></Item>
        <Item n="Start sequence" no={no} on={u === 'seq'} set={does('seq')} />
      </> : port === 'OUT' ? <>
        <h4>Send on, one of these</h4>
        {WHENS.slice(1, more ? undefined : 3).map(([w, n]) => <Item key={w} n={n} no={no} late={w === 'trig' || w === 'rec'} on={when === w} set={on => setOutWhen(on ? w : 'none')} />)}
        <h4>Pulse</h4>
        <div class="frow"><span>Delay</span>{us(dly, v => pulse(v, wid))}</div>
        <div class="frow"><span>Width</span>{us(wid, v => pulse(dly, v))}</div>
        <button class="btn2 pt-s" disabled={!!no} title={no} onClick={() => void sendPulse()}>Send pulse</button>
      </> : <div class="hint">{port ? 'The port is off. Pick In or Out.' : 'No unit.'}</div>}
    </div>
  );
}
