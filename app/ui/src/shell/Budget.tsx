import type { ComponentChildren } from 'preact';
// Where the charge goes and what if (screen 60): the pulse types of the part on screen, then the battery life with another
// period per type or another sleep current. The life maths is selmath.batteryLife with the fields of the Battery life panel.
import { signal } from '@preact/signals';
import { analysis, namesOf } from '@/state/analysis';
import { batt } from '@/state/sel';
import { batteryLife } from '@/state/selmath';
import { whatIfMean } from '@/state/budget';
import { eng, num } from './format';
import { fmtQ } from './Selections';
import { cutPct, endText } from './BattCurve';

export const PULSE_COLORS = ['#FF6B00', '#4FA3FF', '#3DDC97', '#FFD23F', '#FF5A8A'];
export const SLEEP_COLOR = '#B07CFF';
/** What a share is, on hover. */
export const SHARE_TIP = 'Part of all charge moved, either way.';
export const colorOf = (i: number) => PULSE_COLORS[i % PULSE_COLORS.length];

/** What the user typed, by pulse name ('' is the sleep current); empty takes the measured value. */
const over = signal<Record<string, string>>({});

const pct = (x: number) => (isFinite(x) ? `${Math.round(x * 100)} %` : '-');
function life(meanA: number, loadA: number) {
  const b = batt.value;
  return batteryLife({ capacity: num(b.capacity), selfPct: num(b.selfPct), marginPct: num(b.margin), activeA: meanA, activeS: 1, sleepA: 0, sleepS: 0, cutPct: cutPct(loadA) });
}
const days = (r: ReturnType<typeof life>) => (!r ? '-' : r.capped ? '>100' : r.days >= 10 ? String(Math.round(r.days)) : String(+r.days.toFixed(1)));
const unitDays = (r: ReturnType<typeof life>) => (r?.capped ? 'years' : days(r) === '1' ? 'day' : 'days');

export function BudgetPanel({ shown, mid }: { shown: number; mid?: ComponentChildren }) {
  const a = analysis.value;
  if (!a || a.tab !== shown || a.why || !a.grouped.groups.length) return <>{mid}</>;
  const nm = namesOf(a), g = a.grouped, rest = g.rest, o = over.value;
  const sleepA = rest.t > 0 ? rest.q / rest.t : NaN;
  const set = (k: string, v: string) => (over.value = { ...over.value, [k]: v });
  const rows = g.groups.map((x, i) => {
    const ms = isFinite(x.every) && x.every < 1, unit = !isFinite(x.every) ? 's' : ms ? 'ms' : 's';
    const scale = unit === 'ms' ? 1e3 : 1, meas = isFinite(x.every) ? String(+(x.every * scale).toPrecision(4)) : '';
    const txt = o[nm[i]] ?? meas;
    return { x, name: nm[i], unit, txt, every: num(txt) / scale };
  });
  const measSleep = isFinite(sleepA) ? String(+(sleepA * 1e6).toPrecision(3)) : '';
  const sleepTxt = o[''] ?? measSleep;
  const measured = a.stats && a.stats.n > 0 ? a.stats.a[0] : NaN;
  const then = whatIfMean(rows.map(r => ({ q: r.x.qEach, len: r.x.len, every: r.every })), num(sleepTxt) * 1e-6);
  // The voltage is lowest at the pulse with the most current.
  const load = Math.max(...g.groups.map(x => x.qEach / x.len));
  const big = (k: string, mean: number, cls: string) => {
    const r = isFinite(mean) ? life(mean, load) : null;
    return <div><small>{k}</small><div class={`bigdays ${cls}`}>{days(r)}<u>{unitDays(r)}</u></div>{r?.byCut && <div class="cutnote">{endText(r)}</div>}<small>{isFinite(mean) ? `${eng(mean, 'A', 4)} mean` : '-'}</small></div>;
  };
  const sw = (c: string) => <i class="sw3" style={`background:${c}`}></i>;
  const all = [...rows.map((r, i) => ({ n: r.name, c: colorOf(i), q: r.x.qEach, s: r.x.share })), ...(g.cut.count > 0 ? [{ n: 'Cut', c: 'var(--faint)', q: g.cut.q, s: g.cut.share }] : []), { n: 'Sleep', c: SLEEP_COLOR, q: rest.q, s: rest.share }];
  const m = isFinite(measured) ? life(measured, load) : null, t = isFinite(then) ? life(then, load) : null, left = 100 - (num(batt.value.margin) || 0);
  const same = days(m) === days(t);
  return (
    <>
      <div class="kcard"><h4>Battery life<span>{isFinite(measured) ? `${eng(measured, 'A', 4)} mean` : ''}</span></h4>
        <div class="kcell"><i style={`width:calc(${left}% - 6px)`} /><b>{days(m)} {unitDays(m)}</b></div>
        {m?.byCut && <div class="cutnote">{endText(m)}</div>}</div>
      <div class="kcard"><h4>Charge by pulse</h4><div class="kcol">{all.map(r => <div key={r.n} title={`${fmtQ(r.q)}. ${SHARE_TIP}`}><span>{r.n}</span><i><em style={`width:${Math.max(1, r.s * 100)}%;background:${r.c}`} /></i><b>{pct(r.s)}</b></div>)}</div></div>
      {mid}
      <h4 class="bsubh">Change<span class={same ? '' : 'chg'}>{days(t)} {unitDays(t)}</span></h4>
      {rows.map(r => <div class="frow" key={r.name}><span>{r.name} every</span><span class="fld"><input value={r.txt} aria-label={`${r.name} every`} inputMode="decimal" onInput={e => set(r.name, (e.target as HTMLInputElement).value)} /><u>{r.unit}</u></span></div>)}
      <div class="frow"><span>Sleep current</span><span class="fld"><input value={sleepTxt} aria-label="Sleep current" inputMode="decimal" onInput={e => set('', (e.target as HTMLInputElement).value)} /><u>µA</u></span></div>
    </>
  );
}
