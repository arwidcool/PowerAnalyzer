// The Voltage and Current blocks of the instrument bar (mockups 62 and 66): reading, set button and scale. A drag on
// the scale only proposes; Set or Cancel as on the plot (mockup 64).
import { voltParts } from './livevolt';
import { useEffect } from 'preact/hooks';
import { readout, link, readAvg, sinceNow, resetSince, resetTop, SPS, type windowCols } from '@/state/stream';
import type { SinceFig, SinceQ } from '@/state/since';
import { ResetBtn, canReset, recordingOpen, sinceText } from './ResetBtn';
import { unit, battery, seqLive, ext, locked } from '@/state/unit';
import { seqPlace } from '@/state/seqrun';
import { proposal, setValue, openSet, setWin, running, text, vText, type Tab } from '@/state/volt';
import { limitWord } from '@/state/atlimit';
import { maxOf, overLimit, type LimitKind } from '@/state/limits';
import { readParts, readText, figFit, type Quantity } from '@/state/units';
import { eng } from './format';
import { Scale } from './Scale';
import { TripNote } from './Limits';
import { settingsPage } from '@/state/view';
import { analysis, useAnalysis } from '@/state/analysis';
import { meanOf } from '@/state/pulses';

type Stats = ReturnType<typeof windowCols>['stats'] | null;

/** Enter means Set with the focus on this bar or its Set button, or nowhere. Any other field or button keeps its own Enter. */
const mine = (el: Element | null, k: LimitKind) => !el?.closest || el === el.ownerDocument?.body || el === el.ownerDocument?.documentElement
  || !!el.closest(`[data-anchor="${k}"] [role="slider"], .setbtn[data-set="${k}"]`);

/** "9.0000 V [Set] [Cancel]" for a dragged value. */
export function Confirm({ k, v, style }: { k: LimitKind; v: number; style?: string }) {
  useEffect(() => {
    const key = (e: KeyboardEvent) => {
      if (e.key === 'Escape') { e.stopPropagation(); proposal.value = null; }
      if (e.key === 'Enter' && mine(e.target as Element | null, k)) { e.stopPropagation(); e.preventDefault(); const p = proposal.peek(); proposal.value = null; if (p) void setValue(p.k, p.v); }
    };
    addEventListener('keydown', key, true); return () => removeEventListener('keydown', key, true);
  }, [k]);
  return (
    <div class="vconfirm" style={style} onPointerDown={e => e.stopPropagation()}>
      <span class="arr">↕</span><b>{text(k, v)}</b>
      <button class="btn2 sm pri" onClick={() => { proposal.value = null; void setValue(k, v); }}>Set</button>
      <button class="btn2 sm" onClick={() => (proposal.value = null)}>Cancel</button>
    </div>
  );
}

/** The button that opens the set window, with what is in charge of the voltage. */
export function SetBtn({ k, sm }: { k: LimitKind; sm?: boolean }) {
  const u = unit.value, b = battery.value, s = seqLive.value, v = k === 'V' ? u.setV : u.limitA;
  const batt = k === 'V' && !!b?.state, seq = k === 'V' && !batt && !!s?.on;
  const tab: Tab | undefined = batt ? 'battery' : seq ? 'seq' : undefined;
  const none = k === 'I' && v === 0;   // the unit refuses the output without a limit
  const lab = batt ? 'Battery' : seq ? 'Sequence' : k === 'V' ? 'Set' : limitWord.value;
  const val = batt ? `${(running.value?.name ?? '').split(' ')[0]} ${Math.round(b!.soc)} %` : seq ? `step ${seqPlace(0)?.step ?? s!.step}` : v === null ? '-' : none ? 'not set' : k === 'V' ? vText(v) : (v * 1000).toFixed(1);
  const bad = v !== null && overLimit(v, maxOf(k));
  return (
    <button class={`setbtn ${setWin.value?.k === k ? 'open' : ''} ${bad ? 'over' : ''} ${sm ? 'sm' : ''} ${k === 'I' && limitWord.value !== 'Limit' ? 'atl' : ''}`} data-set={k} disabled={!!locked.value}
      title={!locked.value ? (k === 'V' ? 'Set voltage' : 'Current limit') : locked.value} aria-label={k === 'V' ? 'Set voltage' : 'Current limit'} onClick={e => openSet(k, (e.currentTarget as HTMLElement).closest('[data-anchor]') ?? (e.currentTarget as HTMLElement), tab)}>
      {sm && !batt && !seq ? null : <><small>{lab}</small>{val}{!batt && !seq && !none && <small>{k === 'V' ? 'V' : 'mA'}</small>}</>}<span class="car">▾</span>
    </button>
  );
}

/** The bar under a running battery: empty to full. */
export function ChargeBar({ soc }: { soc: number }) {
  return (
    <div class="scale sv chg"><i class="trk"></i><i class="fill" style={`width:${soc}%`}></i>
      <span class="tick first" style="left:0">Empty</span>
      <span class="tick mid" style={`left:${Math.min(92, Math.max(9, soc))}%`}>{Math.round(soc)} %</span>
      <span class="tick last" style="left:100%">Full</span></div>
  );
}

const Big = ({ v, u, d }: { v: number; u: Quantity; d: number }) => {
  const [n, p] = link.value ? u === 'V' ? voltParts(v, d) : readParts(v, u, d, u === 'A' ? readAvg.value : undefined, readout.value.fine) : ['-', ''];
  return <b class="vbig"><span class="n" style={figFit(n, d)}>{n}</span>{p && <small>{p}</small>}</b>;
};

/** Average, lowest and highest since their reset, under the figure. The lowest and highest are single samples.
 *  A click on a figure resets it, the arrow all of the quantity. */
export function MeanRow({ k, u, d }: { k: SinceQ; u: Quantity; d: number }) {
  const g = sinceNow.value[k], on = !!link.value, can = canReset();
  const f = (x: number, n: number, secs: number | undefined, range?: number) => (!on || !isFinite(x) ? '-' : readText(x, u, n, u === 'A' ? secs : undefined, range));
  // One time for the row while all three count from it. After a single reset each figure says its own on hover.
  const one = on && g.avgAt > 0 && g.loAt === g.avgAt && g.hiAt === g.avgAt ? g.avgAt : 0;
  const fig = (what: SinceFig, name: string, label: string, v: string, at: number) =>
    <button class="pm" disabled={!can} title={can ? `Reset ${name}, ${sinceText(at)}` : on && at ? sinceText(at) : undefined} onClick={() => resetSince(k, what)}>{label} <b>{v}</b></button>;
  return (
    <span class="pmm"><span class="a">{fig('avg', 'average', 'Avg', f(g.avg, d, g.n / SPS, u === 'V' ? undefined : g.fine), g.avgAt)}</span>
      <span>{fig('min', 'min', 'Min', f(g.lo, d - 1, 0), g.loAt)}</span><span>{fig('max', 'max', 'Max', f(g.hi, d - 1, 0), g.hiAt)}</span>
      {one > 0 && !recordingOpen() && <small class="msince">{sinceText(one)}</small>}
      <ResetBtn tip={`Reset ${k === 'v' ? 'voltage' : k === 'a' ? 'current' : 'power'}`} run={() => { resetSince(k, 'all'); if (k === 'p') resetTop(); }} /></span>
  );
}

/** Says at the current that its peaks after a voltage change are hidden. Opens the setting. */
export function HideMark({ two }: { two?: boolean }) {
  const s = link.value ? Number(ext.value['CURR:HIDE']) : 0;
  if (!(s > 0)) return null;
  const t = s >= 1 ? `${s} s` : `${Math.round(s * 1000)} ms`;
  return <button class={`hidemk ${two ? 'two' : ''}`} title="No current during a voltage change and this long after it. Load peaks are hidden too." onClick={() => (settingsPage.value = 'Measurement')}>{two ? 'Hidden' : 'Peak hidden'} {t}</button>;
}

/** The current between the pulses of the live part on screen. Blank with no pulses. */
function SleepLine() {
  useAnalysis();
  const a = analysis.value, v = a && a.tab === 0 && !a.why && a.grouped.groups.length ? meanOf(a.grouped.rest.q, a.grouped.rest.t) : NaN;
  return <div class="sleepln" title="Current between the pulses on screen">{isFinite(v) && link.value ? <>Sleep <b>{eng(v, 'A', 3)}</b></> : null}</div>;
}

export function VoltBlocks({ stats }: { stats: Stats }) {
  const u = unit.value, r = readout.value, b = battery.value, p = proposal.value;
  const peak = stats?.a[2] ?? NaN;
  const prop = (k: LimitKind) => (p && p.at === 'bar' && p.k === k ? p.v : null);
  const block = (k: LimitKind) => {
    const v = k === 'V', pv = prop(k);
    return (
      <div class={`blk vblk ${v ? 'rd-v' : 'rd-i'}`} data-anchor={k}>
        <span class="qlab"><i></i>{v ? 'Voltage' : 'Current'}<TripNote k={k} /><SetBtn k={k} /></span>
        <div class="vrow"><Big v={v ? r.volts : r.amps} u={v ? 'V' : 'A'} d={v ? 5 : 3} />{!v && <HideMark two />}{!v && <SleepLine />}</div>
        <MeanRow k={v ? 'v' : 'a'} u={v ? 'V' : 'A'} d={v ? 5 : 4} />
        <div class="vscale">
          {v && b?.state ? <ChargeBar soc={b.soc} />
            : <Scale k={k} set={pv ?? (v ? u.setV : u.limitA)} now={link.value ? (v ? r.volts : r.amps) : NaN} peak={v ? undefined : peak} fine={stats?.fine} off={!!locked.value}
              onMove={() => (proposal.value = null)} onPick={x => { setWin.value = null; proposal.value = { k, v: x, at: 'bar' }; }} />}
          {pv !== null && <Confirm k={k} v={pv} />}
        </div>
      </div>
    );
  };
  return <>{block('V')}{block('I')}</>;
}
