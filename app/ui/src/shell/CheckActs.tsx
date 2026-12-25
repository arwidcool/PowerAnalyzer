// Under the checks: what to do when one fails on the live view.
import { acts, hooks, lastAct, setAct } from '@/state/checkrun';
import { checkName, type Check, type CheckKind } from '@/state/checkmath';
import type { Act } from '@/state/checkact';
import { keepLast } from './keepLast';

const ROWS: [Act, string][] = [['sound', 'Sound'], ['save', 'Save last 30 s'], ['stop', 'Stop recording'], ['off', 'Output off']];
export function setCheckWords(value: (k: CheckKind, v: number) => string, limit: (c: Check) => string) {
  hooks.say = f => `${checkName(f.c)} ${value(f.c.kind, f.value)}, ${limit(f.c).replace(/^M/, 'm')}`; hooks.save = keepLast;
}
export function CheckActs() {
  const l = lastAct.value;
  return (
    <div class="pfoot checkacts"><span class="mut">When a live check fails</span>
      {ROWS.map(([a, n]) => <label key={a}><button class={`tog ${acts.value[a] ? 'on' : ''}`} role="switch" aria-checked={acts.value[a]} aria-label={n} onClick={() => setAct(a, !acts.value[a])}></button>{n}</label>)}
      {l && <span class="mut r" title={l.text}>{l.at.toTimeString().slice(0, 8)} {l.text}</span>}
    </div>
  );
}
