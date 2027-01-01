// The Instrument pane's Relays, Auto-range and Protection rows. Each works when the unit has its command group,
// else it is greyed with why (state/unit.ts).
import { unit, ext, why, send, sendAll, noSet, locked } from '@/state/unit';
import { showToast } from '@/state/ui';

/** Output off first; the discharge relay closes for the set time. */
export async function dischargeNow() {
  if (unit.peek().output) { showToast('Turn the output off first.', 4000, { kind: 'error' }); return; }
  const s = Number(ext.peek()['OUTP:DISC:TIME']);
  if (await send('OUTP:DISC ON')) setTimeout(() => void send('OUTP:DISC OFF'), (isFinite(s) && s > 0 ? s : 2) * 1000);
}
export const rangeText = () => {
  const lo = Number(ext.value['CURR:RANG:LOW']), mid = Number(ext.value['CURR:RANG:MID']);
  return `LOW ${lo > 0 ? Math.round(lo * 1e6) : 400} µA, MID ${mid > 0 ? Math.round(mid * 1e3) : 40} mA`;
};

export function RelayRows() {
  const u = unit.value, x = ext.value, old = why('RELAY'), no = noSet('RELAY'), any = locked.value, rel = x['OUTP:REL'];
  const closed = old ? u.output === true : rel === 'CLOS' || (rel === 'AUTO' && u.output === true);
  const auto = x['OUTP:DISC:AUTO'] === '1', first = x['OUTP:REL:CHAR'] === '1', no1 = noSet('CHARGE1');
  return (
    <div class="sec"><h3>Relays</h3>
      <div class="frow" title={no}><span>Output relay</span><div class="seg sm">
        <button class={closed ? 'on' : ''} disabled={!!no || !u.output} title={no ?? (u.output ? undefined : 'Turn the output on first.')} onClick={() => void send('OUTP:REL CLOS')}>Closed</button>
        <button class={u.output !== null && !closed ? 'on' : ''} disabled={!!no} onClick={() => void send('OUTP:REL OPEN')}>Open</button></div></div>
      {!old && rel && rel !== 'AUTO' && <div class="frow"><span>Relay is held {rel === 'OPEN' ? 'open' : 'closed'}</span><button class="btn2 xs" disabled={!!no} title={no} onClick={() => void send('OUTP:REL AUTO')}>Auto</button></div>}
      <div class="frow" title={any}><span>Discharge relay</span><div class="seg sm">
        <button class={u.discharge ? 'on' : ''} disabled={!!any || u.discharge === null || u.output === true} title={any ?? (u.output ? 'Turn the output off first.' : undefined)} onClick={() => void send('OUTP:DISC ON')}>Closed</button>
        <button class={u.discharge === false ? 'on' : ''} disabled={!!any || u.discharge === null} onClick={() => void send('OUTP:DISC OFF')}>Open</button></div></div>
      <div class="frow" title={no}><span>Discharge</span><button class="btn2 sm" disabled={!!no || u.output !== false} title={no ?? (u.output ? 'Turn the output off first.' : undefined)} onClick={() => void dischargeNow()}>Discharge now</button></div>
      <div class="frow" title={no}><span>Auto discharge</span><button class={`tog ${auto ? 'on' : ''}`} role="switch" aria-checked={auto} aria-label="Auto discharge" disabled={!!no} onClick={() => void sendAll([`OUTP:DISC:AUTO ${auto ? 'OFF' : 'ON'}`])}></button></div>
      <div class="frow" title={no1 ?? 'The output connects once the unit\'s own capacitor is charged.'}><span>Charge first</span><button class={`tog ${first ? 'on' : ''}`} role="switch" aria-checked={first} aria-label="Charge first" disabled={!!no1} onClick={() => void sendAll([`OUTP:REL:CHAR ${first ? 'OFF' : 'ON'}`])}></button></div>
      <div class="frow" title={any}><span>Remote sense</span><button class={`tog ${u.sense ? 'on' : ''}`} role="switch" aria-checked={!!u.sense} aria-label="Remote sense" disabled={!!any || u.sense === null}
        onClick={() => void send(`SYST:RSEN ${u.sense ? 'OFF' : 'ON'}`)}></button></div>
    </div>
  );
}
