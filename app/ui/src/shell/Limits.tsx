// Device under test (mockup screen 47): the Instrument pane section with the name, the max voltage and current and the
// saved profiles, and the "Max 3.600 V" note in the instrument bar. The check itself is link/guard.ts on every line sent, with
// state/limits.ts: a value above the active profile is refused.
import { useEffect, useRef, useState } from 'preact/hooks';
import { profiles, activeId, activeProfile, addProfile, editProfile, removeProfile, checkValue, maxOf, limitText, limitHook, type LimitKind } from '@/state/limits';
import { signal } from '@preact/signals';
import { unit, extNum, why } from '@/state/unit';
import { link } from '@/state/stream';
import { tripSet, tripText } from '@/state/tripnote';
import { showToast } from '@/state/ui';
import { bring } from './Arrange';
import { setFold } from './Fold';
import { numIn } from './format';

const focusReq = signal<LimitKind | null>(null);
// "Change limit" on the toast: bring the Instrument pane out if it is on a rail, then focus the field.
limitHook.change = k => {
  bring('device'); setFold('device', true);
  focusReq.value = null; focusReq.value = k;
};

/** Says so when what is set already is above the limit just picked or typed. */
function warnSet() {
  const u = unit.peek(), bad = (u.setV === null ? null : checkValue('V', u.setV)) ?? (u.limitA === null ? null : checkValue('I', u.limitA));
  if (bad) showToast(`Set ${bad.k === 'V' ? 'voltage' : 'current limit'}: ${bad.text}`, 6000, { kind: 'warn' });
}

/** "Max 3.600 V" for the Measured line, empty with no limit. */
export function MaxNote({ k }: { k: LimitKind }) {
  const m = maxOf(k);
  return m === null ? null : <span class="limnote" title="Device limit">Max {limitText(k, m)}</span>;
}

/** The over-voltage or over-current trip in the unit, "OVP 5.200 V", small and red beside Set and Limit. */
export function TripNote({ k }: { k: LimitKind }) {
  const no = k === 'I' ? why('PROT') : undefined, v = !link.value || no ? null : k === 'V' ? unit.value.ovp : extNum('CURR:PROT');
  const name = k === 'V' ? 'Over-voltage trip' : 'Over-current trip';
  return <span class="tripnote" data-trip={k} title={v === null ? no ?? name : tripSet(k, v) ? `${name}, ${limitText(k, v)}` : `${name}, not set`}>{tripText(k, v)}</span>;
}

/** A max field: volts or milliamps. Blank is no limit. Enter or leaving the field keeps a good value. */
function MaxFld({ k, unit, scale, digits }: { k: LimitKind; unit: string; scale: number; digits: number }) {
  const p = activeProfile.value, now = p ? (k === 'V' ? p.maxV : p.maxA) : null;
  const shown = now === null ? '' : (now * scale).toFixed(digits);
  const [txt, setTxt] = useState(shown), [bad, setBad] = useState(false), [edit, setEdit] = useState(false);
  const ref = useRef<HTMLInputElement>(null);
  useEffect(() => { if (!edit) { setTxt(shown); setBad(false); } }, [shown, edit]);
  useEffect(() => { if (focusReq.value === k) { ref.current?.focus(); ref.current?.select(); focusReq.value = null; } }, [focusReq.value]);
  const keep = () => {
    if (txt === shown) { setBad(false); return true; }   // the field shows fewer digits than the limit has
    if (txt.trim() === '') { setBad(false); editProfile(k === 'V' ? { maxV: null } : { maxA: null }); return true; }
    const v = numIn(txt, unit) / scale;
    if (!isFinite(v) || v <= 0) { setBad(true); return false; }
    setBad(false); if (v !== now) { editProfile(k === 'V' ? { maxV: v } : { maxA: v }); warnSet(); } return true;
  };
  return (
    <span class={`fld ${bad ? 'bad' : ''}`} data-lim={k}><input ref={ref} value={txt} placeholder="None" aria-label={k === 'V' ? 'Max voltage' : 'Max current'}
      onFocus={() => setEdit(true)} onBlur={() => { setEdit(false); if (!keep()) setTxt(shown); }}
      onInput={e => setTxt((e.target as HTMLInputElement).value)}
      onKeyDown={e => { if (e.key === 'Enter') (e.target as HTMLInputElement).blur(); if (e.key === 'Escape') { setTxt(shown); setBad(false); (e.target as HTMLInputElement).blur(); } }} /><u>{unit}</u></span>
  );
}

export function DutSection() {
  const p = activeProfile.value, list = profiles.value;
  const [name, setName] = useState(p?.name ?? '');
  useEffect(() => setName(p?.name ?? ''), [p?.id, p?.name]);
  return (
    <div class="sec" data-sec="dut"><h3>Device under test{p && <span class="r"><button class="btn2 xs" title="Delete this device" onClick={() => removeProfile(p.id)}>Delete</button></span>}</h3>
      <div class="kvf"><span>Name</span><span class="fld"><input value={name} placeholder="Device" aria-label="Device name" style="text-align:left"
        onInput={e => setName((e.target as HTMLInputElement).value)}
        onBlur={() => { if (name.trim()) { if (name.trim() !== p?.name) editProfile({ name: name.trim().slice(0, 32) }); } else setName(p?.name ?? ''); }}
        onKeyDown={e => { if (e.key === 'Enter') (e.target as HTMLInputElement).blur(); }} /></span></div>
      <div class="kvf"><span>Max voltage</span><MaxFld k="V" unit="V" scale={1} digits={3} /></div>
      <div class="kvf"><span>Max current</span><MaxFld k="I" unit="mA" scale={1000} digits={1} /></div>
      <div class="profrow"><div class="seg sm">
        {list.map(x => <button key={x.id} class={x.id === activeId.value ? 'on' : ''} title={x.name} onClick={() => { activeId.value = x.id; warnSet(); }}>{x.name}</button>)}
        <button title="New device" aria-label="New device" onClick={() => addProfile()}>+</button>
      </div></div>
    </div>
  );
}
