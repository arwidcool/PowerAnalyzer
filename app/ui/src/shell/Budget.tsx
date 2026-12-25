// Where the charge goes and what if (screen 60): the pulse types of the part on screen, then the battery life with another
// period per type or another sleep current. The life maths is selmath.batteryLife with the fields of the Battery life panel.
import { signal } from '@preact/signals';
import { analysis, namesOf, pulsesUsed } from '@/state/analysis';
import { batt } from '@/state/sel';
import { batteryLife } from '@/state/selmath';
import { whatIfMean } from '@/state/budget';
import { eng, num } from './format';
import { fmtQ } from './Selections';
import { cutPct, endText } from './BattCurve';

export const PULSE_COLORS = ['#FF6B00', '#4FA3FF', '#3DDC97', '#FFD23F', '#FF5A8A'];
export const SLEEP_COLOR = '#B07CFF';
export const colorOf = (i: number) => PULSE_COLORS[i % PULSE_COLORS.length];

/** What the user typed, by pulse name ('' is the sleep current); empty takes the measured value. */
const over = signal<Record<string, string>>({});

const pct = (x: number) => (isFinite(x) ? `${Math.round(x * 100)} %` : '-');
function life(meanA: number, loadA: number) {
  const b = batt.value;
  return batteryLife({ capacity: num(b.capacity), selfPct: num(b.selfPct), marginPct: num(b.margin), activeA: meanA, activeS: 1, sleepA: 0, sleepS: 0, cutPct: cutPct(loadA) });
}
const days = (r: ReturnType<typeof life>) => (!r ? '-' : r.capped ? '>100' : r.days >= 10 ? String(Math.round(r.days)) : String(+r.days.toFixed(1)));

export function BudgetPanel({ shown }: { shown: number }) {
  const a = analysis.value;
  if (!pulsesUsed.value || !a || a.tab !== shown || a.why || !a.grouped.groups.length) return null;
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
    return <div><small>{k}</small><div class={`bigdays ${cls}`}>{days(r)}<u>{r?.capped ? 'years' : 'days'}</u></div>{r?.byCut && <div class="cutnote">{endText(r)}</div>}<small>{isFinite(mean) ? `${eng(mean, 'A', 4)} mean` : '-'}</small></div>;
  };
  const sw = (c: string) => <i class="sw3" style={`background:${c}`}></i>;
  return (
    <div class="panel budget"><h2>Where the charge goes</h2>
      <div class="bbar">
        {g.groups.map((x, i) => <i key={i} style={`width:${Math.max(0, x.share * 100)}%;background:${colorOf(i)}`}></i>)}
        <i style={`flex:1;background:${SLEEP_COLOR}`}></i>
      </div>
      <table class="btbl"><tbody>
        {g.groups.map((x, i) => <tr key={i}><td>{sw(colorOf(i))}{nm[i]}</td><td>{fmtQ(x.qTotal)}</td><td>{pct(x.share)}</td></tr>)}
        {g.cut.count > 0 && <tr><td>{sw('var(--faint)')}Cut at the edges</td><td>{fmtQ(g.cut.q)}</td><td>{pct(a.found.q > 0 ? g.cut.q / a.found.q : NaN)}</td></tr>}
        <tr><td>{sw(SLEEP_COLOR)}Sleep</td><td>{fmtQ(rest.q)}</td><td>{pct(rest.share)}</td></tr>
      </tbody></table>
      <h2 class="wi">What if</h2>
      {rows.map(r => <div class="frow" key={r.name}><span>{r.name} every</span><span class="fld"><input value={r.txt} aria-label={`${r.name} every`} inputMode="decimal" onInput={e => set(r.name, (e.target as HTMLInputElement).value)} /><u>{r.unit}</u></span></div>)}
      <div class="frow"><span>Sleep current</span><span class="fld"><input value={sleepTxt} aria-label="Sleep current" inputMode="decimal" onInput={e => set('', (e.target as HTMLInputElement).value)} /><u>µA</u></span></div>
      <div class="bdays">{big('Measured', measured, '')}{big('What if', then, 'green')}</div>
    </div>
  );
}
