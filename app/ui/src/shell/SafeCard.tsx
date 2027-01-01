// Settings above the device limits (mockup screen 57): the output stays off until they fit. Shows at once when a
// device is picked while the settings are above its limits; with the output on it offers Output off too.
import { InDoc } from './popout';
import { partDoc, barRoom } from '@/state/popout';
import { useEffect, useState } from 'preact/hooks';
import { unit, send, locked, outLock } from '@/state/unit';
import { activeProfile, limitHook, limitText, maxOf } from '@/state/limits';
import { safeCard, isOver, over, safeValues, useSafeValues, savedV, closeSet, proposal, pulseOn, stepTop } from '@/state/volt';
import { noteOff } from '@/state/offcause';

export function SafeCard() {
  const p = activeProfile.value;
  // A new device or new limits while over opens the card; so does the unit's setting going over.
  useEffect(() => {
    if (isOver.peek()) { closeSet(); proposal.value = null; safeCard.value = true; }
  }, [p?.id, p?.maxV, p?.maxA, isOver.value]);
  useEffect(() => { if (!isOver.value) safeCard.value = false; }, [isOver.value]);
  const [pos, setPos] = useState({ x: 162, y: 180 });
  const open = safeCard.value && isOver.value, doc = partDoc('bar');
  useEffect(() => {
    if (!open) return;
    const a = (doc.querySelector('.ibar .outblk') ?? doc.querySelector('button.run'))?.getBoundingClientRect();
    if (a) setPos({ x: Math.min(a.left + 12, (doc.defaultView ?? window).innerWidth - 448), y: a.bottom + 8 });
    const key = (e: KeyboardEvent) => { if (e.key === 'Escape') { e.stopPropagation(); safeCard.value = false; } };
    if (doc !== document) barRoom(440);
    addEventListener('keydown', key, true); return () => { removeEventListener('keydown', key, true); if (doc !== document) barRoom(0); };
  }, [open, doc]);
  if (!open) return null;
  const u = unit.value, o = over.value, on = u.output === true;
  const mv = maxOf('V'), mi = maxOf('I'), s = safeValues(u.setV ?? 0, u.limitA ?? 0, mv, mi, savedV.value);
  // A pulse or a waiting sequence: the output does not stay off by itself.
  const pulse = pulseOn.value !== null, t = stepTop.value;
  const top = !o.steps ? null : !t ? 'The sequence steps are not known.' : `The sequence goes up to ${limitText('V', t.V)}, ${limitText('I', t.I)}.`;
  const row = (lab: string, k: 'V' | 'I', set: number | null, max: number | null, safe: number, bad: boolean) => (
    <tr><td class="mut">{lab}</td><td class={bad ? 'bad' : ''}>{set === null ? '-' : k === 'V' ? `${set.toFixed(4)} V` : limitText('I', set)}</td>
      <td>{max === null ? '-' : limitText(k, max)}</td><td>{set === null ? '-' : k === 'V' ? `${safe.toFixed(4)} V` : limitText('I', safe)}</td></tr>
  );
  return (
    <InDoc doc={doc}><div class="safecard" role="alertdialog" aria-label={on || pulse ? 'Above the device limits' : 'Output stays off'} style={`left:${pos.x}px;top:${pos.y}px`}>
      <b class="t">{on || pulse ? 'Above the device limits' : 'Output stays off'}</b>
      <div class="mut">Settings are above the {p?.name} limits.</div>
      {top && <div class="mut">{top}</div>}
      {pulse && <div class="mut">A pulse at the trigger socket switches the output on.</div>}
      <table class="meas"><tbody><tr><th></th><th>Set</th><th>Limit</th><th>Safe</th></tr>
        {row('Voltage', 'V', u.setV, mv, s.v, o.v)}
        {row('Current limit', 'I', u.limitA, mi, s.i, o.i)}
      </tbody></table>
      <div class="btns"><button class="btn2" onClick={() => { safeCard.value = false; limitHook.change(o.v ? 'V' : 'I'); }}>Change device</button><span class="sp"></span>
        {on && <button class="btn2" disabled={!!outLock()} title={outLock()} onClick={() => { noteOff('by you'); void send('OUTP OFF'); }}>Output off</button>}
        {pulse && <button class="btn2" disabled={!!locked.value} title={locked.value} onClick={() => void send('TRIG:ACT NONE')}>Trigger off</button>}
        <button class="btn2 accent" disabled={!!locked.value} title={locked.value} onClick={() => void useSafeValues()}>Use safe values</button></div>
    </div></InDoc>
  );
}
