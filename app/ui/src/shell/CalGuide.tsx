// Calibrate: one window, one thing a page. What is needed, how the meter is read, the load, then the run
// (state/calguide.ts) with a drawing for every move of a wire, and the table of errors before and after.
import { useEffect, useLayoutEffect, useMemo, useRef, useState } from 'preact/hooks';
import type { ComponentChildren } from 'preact';
import { closeDialog } from '@/state/ui';
import { link } from '@/state/stream';
import { ask, noSet, refresh, unit } from '@/state/unit';
import { activeId, activeProfile } from '@/state/limits';
import { parseCurCal, spanText, WARM_S } from '@/state/curcal';
import { choice, keepOld, newGuide, setChoice } from '@/state/calstore';
import { ampText, mostAmps, ENDED, isRange, LEFT, loadOf, needsLoad, ohmText, loadToZero, ownCurrent, reason, refusedText, sameWires, stillOff, STEPS, stepsOf, taken, verdicts, wiresFor, wireTodo, type Choice, type Guide, type Range, type Res, type Step, type Trouble, type Wires } from '@/state/calguide';
import { digitsOf, doubt, parseTyped, STILL_N, type Kind, type Scale } from '@/state/meterread';
import { dropMeter, meter, meterCfg } from '@/state/meter';
import { setOf } from '@/state/metersets';
import { readCal, writeCal } from '@/state/calfile';
import { calReport, errText, show, stamp } from '@/state/calreport';
import { saveBytes } from '@/link/desktop';
import { Dialog } from './Modal';
import { reportFont } from './RecReport';
import { numIn } from './format';
import { NeedPic, Wiring, type Dial, type Scene } from './CalDraw';
import { MeterSetup } from './CalMeter';

type Page = 'need' | 'meter' | 'load' | 'steps';
const PAGES: Page[] = ['need', 'meter', 'load', 'steps'];
const bytes = (t: string) => new TextEncoder().encode(t);

export const Tick = ({ on, flip, label, off }: { on: boolean; flip: () => void; label: string; off?: string }) =>
  <span class={`check ${on ? 'on' : ''} ${off ? 'off' : ''}`} role="checkbox" aria-label={label} aria-checked={on} aria-disabled={!!off} title={off} tabIndex={off ? -1 : 0}
    onClick={e => { e.stopPropagation(); if (!off) flip(); }} onKeyDown={e => { if (!off && (e.key === ' ' || e.key === 'Enter')) { e.preventDefault(); e.stopPropagation(); flip(); } }} />;

/* ---------- The window ---------- */
export function CalGuide() {
  const g = useMemo(newGuide, []), phase = g.phase.value, l = link.value, c = choice.value;
  const [page, setPage] = useState<Page>('need'), [asking, setAsking] = useState(false), [panel, setPanel] = useState(true), [up, setUp] = useState<number | null>(null), [msg, setMsg] = useState(''), [date, setDate] = useState('');
  const live = phase === 'run' || phase === 'result' || phase === 'saving';
  useEffect(() => {
    void g.probe().then(() => ask('CAL:STAT?')).then(a => { const d = /^\d{8}$/.exec((a ?? '').split(',')[5] ?? '')?.[0]; setDate(d ? `${d.slice(0, 4)}-${d.slice(4, 6)}-${d.slice(6)}` : ''); });
    void ask('SYST:PAN?').then(a => { if (a !== null) setPanel(/^\s*[1-9]/.test(a)); });
    void ask('SENS:CURR:CAL:STAT?').then(a => { const v = parseCurCal(a); if (v) setUp(v.up); });
  }, [l]);
  // Closed while something runs: output off, old calibration in force.
  useEffect(() => () => { if (['run', 'result', 'saving'].includes(g.phase.peek())) void g.stop(); void dropMeter(); void refresh(); }, []);
  useLayoutEffect(() => {
    if (!live) return;
    const key = (e: KeyboardEvent) => { if (e.key !== 'Escape') return; e.preventDefault(); e.stopPropagation(); setAsking(a => !a); };
    addEventListener('keydown', key, true); return () => removeEventListener('keydown', key, true);
  }, [live]);

  // A button that went with its page takes the focus along: the keys would do nothing.
  useEffect(() => {
    const d = document.querySelector<HTMLElement>('.dlg.calg'), a = document.activeElement;
    if (d && (!a || a === document.body)) (d.querySelector<HTMLElement>('.bigin input, .dlg-f .btn2.pri:not(:disabled)') ?? d).focus({ preventScroll: true });
  });

  const frame = (foot: ComponentChildren, body: ComponentChildren, side = true) => (
    <Dialog title="Calibrate" cls="files calg" busy={live} foot={asking ? <><span class="fl">Stop? The output turns off. The old calibration stays.</span>
      <button class="btn2" data-primary onClick={() => setAsking(false)}>Go on</button><button class="btn2 danger" onClick={() => { void g.stop(); closeDialog(); }}>Stop</button></> : foot}>
      <div class="dlg-b">{side && <Side g={g} page={page} c={c} />}<div class="cpage" style={side ? undefined : 'grid-column:1/-1'}>{body}</div></div>
    </Dialog>
  );
  const no = noSet('CAL');
  if (phase === 'check' || phase === 'old' || no) return (
    <Dialog title="Calibrate" width={460} cls="files" foot={<><span class="fl"></span><button class="btn2 pri" onClick={closeDialog}>Close</button></>}>
      <div class="dlg-b"><p class="say">{no ?? (phase === 'old' ? 'Update the main board first.' : 'Asking the unit.')}</p></div>
    </Dialog>
  );
  if (phase === 'setup') {
    const i = PAGES.indexOf(page), go = (d: number) => { setMsg(''); setPage(PAGES[i + d]); };
    const noMeter = page === 'meter' && c.way === 'meter' && !meter.value, steps = stepsOf(c), badLoad = page === 'load' && badValues(c);
    const start = async () => {
      setMsg('');
      try {
        const q = (q: string) => link.peek()!.scpi(q), text = await readCal(q);
        keepOld(text);
        if (!(await saveBytes(bytes(text), `PowerAnalyzer-calibration-${stamp(new Date())}.pacal`, { name: 'Calibration', ext: 'pacal' }))) { setMsg('Save the old calibration first.'); return; }
        await g.begin(c, c.way === 'meter' ? meter.peek() : null);
      } catch (e) { setMsg(refusedText(reason(e))); }
    };
    const back = i > 0 && <button class="btn2" onClick={() => go(-1)}>Back</button>;
    return frame(
      page === 'steps' ? <><span class={`fl ${msg ? 'bad' : ''}`} role={msg ? 'alert' : undefined}>{msg}</span>{back}<button class="btn2 pri" disabled={!steps.length || !!activeProfile.value} onClick={() => void start()}>Save and start</button></>
        : <>{page === 'need' ? <PutBack g={g} /> : <span class="fl">{noMeter ? 'Test the meter first.' : badLoad || ''}</span>}{back}<button class="btn2 pri" disabled={noMeter || !!badLoad} onClick={() => go(1)}>Next</button></>,
      page === 'need' ? <NeedPage up={up} force={`${g.broken.value ? 'The last calibration was not finished. ' : ''}${date ? `In force: the calibration from ${date}.` : 'The old calibration is in force.'}`} /> : page === 'meter' ? <MeterPage c={c} /> : page === 'load' ? <LoadPage c={c} /> : <StepsPage c={c} />);
  }
  if (phase === 'ended') return frame(<><span class="fl">Output is off.</span><button class="btn2" onClick={closeDialog}>Close</button><button class="btn2 pri" onClick={() => { void g.stop().then(() => { g.phase.value = 'setup'; setPage('steps'); }); }}>Start again</button></>,
    <><h3>Calibration ended</h3><p>{ENDED[g.ended.value] ?? 'The calibration ended.'}</p><p class="mut">The old calibration is in force. Nothing was changed.</p></>);
  if (phase === 'result' || phase === 'saving' || phase === 'saved') return <Result g={g} frame={frame} ask={() => setAsking(true)} />;
  return <Run g={g} frame={frame} panel={panel} ask={() => setAsking(true)} />;
}
type Frame = (foot: ComponentChildren, body: ComponentChildren, side?: boolean) => ComponentChildren;

function Side({ g, page, c }: { g: Guide; page: Page; c: Choice }) {
  const phase = g.phase.value, j = g.job(), on = phase === 'setup' ? null : j?.step ?? null, steps = stepsOf(c), at = g.at.value, jobs = g.jobs.value;
  const row = (k: string, name: string, state: 'done' | 'cur' | 'todo' | 'skip', said?: string) => (
    <div class={`step ${state === 'done' ? 'done' : state === 'cur' ? 'cur' : ''}`} key={k} aria-current={state === 'cur' ? 'step' : undefined}><span class="n">{state === 'done' ? '✓' : ''}</span>
      <span><span class="t">{name}</span>{said && <><br /><span class="st mut">{said}</span></>}</span></div>);
  const over = phase === 'result' || phase === 'saving' || phase === 'saved';
  return (
    <div class="cside"><div class="steps">
      {row('ready', 'Get ready', phase === 'setup' ? 'cur' : 'done', phase === 'setup' ? `${PAGES.indexOf(page) + 1} of ${PAGES.length}` : undefined)}
      {STEPS.map(s => {
        const in_ = steps.includes(s.id), last = jobs.reduce((n, x, i) => (x.step === s.id ? i : n), -1), skip = g.skipped.value.includes(s.id);
        return row(s.id, s.name, !in_ || skip ? 'skip' : on === s.id ? 'cur' : phase !== 'setup' && last >= 0 && last < at ? 'done' : 'todo', !in_ || skip ? 'Left out' : undefined);
      })}
      {row('save', 'Save', phase === 'saved' ? 'done' : over ? 'cur' : 'todo')}
    </div></div>
  );
}

/* ---------- Get ready ---------- */
function NeedPage({ up, force }: { up: number | null; force: string }) {
  const [have, setHave] = useState<Record<string, boolean>>({}), warm = up !== null && up >= WARM_S;
  const item = (k: 'meter' | 'leads' | 'res' | 'warm', name: string, d: string) => {
    const on = k === 'warm' ? warm || !!have[k] : !!have[k], flip = () => setHave({ ...have, [k]: !on });
    return <div class="n1" key={k} onClick={flip}><NeedPic k={k} /><span><b>{name}</b><span class="d">{d}</span></span><Tick on={on} flip={flip} label={name} /></div>;
  };
  return (
    <><h3>What you need</h3><p class="mut">{force} A picture shows every wire.</p>
      <div class="need">
        {item('meter', 'A multimeter with DC volts and DC amps', 'At least 4.5 digits, better 6.5. The unit gets no better than your meter.')}
        {item('leads', 'Three leads', 'Two for the meter, one for the load.')}
        {item('res', 'Three resistors, or an electronic load and two', '10 kΩ 0.25 W, 100 Ω 0.25 W, 10 Ω 10 W. Other values work too.')}
        {item('warm', 'A warm unit', up === null ? 'Let it run for 20 minutes.' : warm ? `On for ${spanText(up)}.` : `On for ${spanText(up)}. Best after 20 min.`)}
      </div>
      <div class="lab">Sockets on your meter</div>
      <div class="prints"><div><b>COM</b>LO</div><div><b>V</b>VΩ, HI, INPUT</div><div><b>mA</b>A, I, µA mA</div><div><b>10 A</b>10A MAX, 20A, 3A</div></div></>
  );
}
function PutBack({ g }: { g: Guide }) {
  const file = useRef<HTMLInputElement>(null), [said, setSaid] = useState<{ t: string; bad?: boolean } | null>(null);
  const put = async (f: File | undefined) => {
    if (!f) return;
    try { await writeCal(q => link.peek()!.scpi(q), await f.text()); setSaid({ t: 'Old calibration put back.' }); } catch (e) { const w = reason(e); setSaid({ t: /^[A-Z]/.test(w) ? `${w}.` : refusedText(w), bad: true }); }
  };
  return <><span class={`fl ${said ? (said.bad ? 'bad' : 'good') : ''}`} role="status">{said?.t}</span><button class="btn2" onClick={() => file.current?.click()}>Put back a file...</button>
    <input ref={file} type="file" accept=".pacal" hidden onChange={e => { const i = e.target as HTMLInputElement; void put(i.files?.[0]); i.value = ''; }} /></>;
}
function Pick<T extends string>({ of, on, set, label }: { of: [T, string, string][]; on: T; set: (k: T) => void; label: string }) {
  return <div class="pick2" role="radiogroup" aria-label={label}>{of.map(([k, name, d]) => <button key={k} class={on === k ? 'on' : ''} role="radio" aria-checked={on === k} onClick={() => set(k)}><b>{name}</b><span>{d}</span></button>)}</div>;
}
function MeterPage({ c }: { c: Choice }) {
  return <><h3>How is the meter read?</h3>
    <Pick label="Meter" on={c.way} set={way => setChoice({ way })} of={[['type', 'Type the values', 'You read the meter. About 35 values.'], ['meter', 'Connected meter', 'The app reads it by USB, serial or network.']]} />
    {c.way === 'meter' && <MeterSetup />}</>;
}
const RANGE_NAME: Record<Range, string> = { LOW: 'Low current', MID: 'Mid current', HIGH: 'High current' };
const texts = new Map<string, string>();
/** What is wrong with the load, in words. */
function badValues(c: Choice): string | null {
  for (const [k, t] of texts) { const v = numIn(t, k.endsWith('ohm') ? 'Ω' : 'W'); if (!(v > 0)) return 'Check the values.'; }
  return c.load !== 'none' && c.res.LOW.ohm < 100 ? 'Low current needs more than 100 Ω.' : null;
}
/** A value with its unit, kept as typed until it is one. */
function Val({ k, v, u, set, label }: { k: string; v: number; u: 'Ω' | 'W'; set: (v: number) => void; label: string }) {
  const [t, setT] = useState(u === 'Ω' && v >= 1000 ? `${+(v / 1000).toPrecision(5)}k` : String(v)), bad = !(numIn(t, u) > 0);
  useEffect(() => () => { texts.delete(k); }, []);
  return <span class={`fld ${bad ? 'bad' : ''}`}><input value={t} aria-label={label} aria-invalid={bad} onInput={e => { const s = (e.target as HTMLInputElement).value, x = numIn(s, u); setT(s); texts.set(k, s); if (x > 0) set(x); else setChoice({}); }} /><u>{u}</u></span>;
}
function ResRow({ c, r }: { c: Choice; r: Range }) {
  const put = (p: Partial<Res>) => setChoice({ res: { ...choice.peek().res, [r]: { ...choice.peek().res[r], ...p } } });
  return <div class="row"><Val k={`${r}.ohm`} v={c.res[r].ohm} u="Ω" set={ohm => put({ ohm })} label={`${RANGE_NAME[r]}, resistor`} /><Val k={`${r}.watt`} v={c.res[r].watt} u="W" set={watt => put({ watt })} label={`${RANGE_NAME[r]}, power of the resistor`} /></div>;
}
function LoadPage({ c }: { c: Choice }) {
  const el = c.load === 'eload';
  return <><h3>What is the load?</h3>
    <Pick label="Load" on={c.load} set={load => setChoice({ load })} of={[['res', 'Resistors', 'Three, one for each range.'], ['eload', 'Electronic load', 'And a resistor each for low current and the limit.'], ['none', 'Nothing', 'Voltage and zero only. Current stays as it is.']]} />
    {c.load !== 'none' && <div class="form">
      <span>Low current</span><ResRow c={c} r="LOW" />
      <span>Mid current</span><div class="row">{el && <div class="seg" role="group" aria-label="Load for mid current">{([[true, 'Load'], [false, 'Resistor']] as const).map(([v, t]) => <button key={t} class={c.midLoad === v ? 'on' : ''} aria-pressed={c.midLoad === v} onClick={() => setChoice({ midLoad: v })}>{t}</button>)}</div>}{(!el || !c.midLoad) && <ResRow c={c} r="MID" />}</div>
      <span>High current</span>{el ? <div class="row"><Val k="load.watt" v={c.loadWatt} u="W" set={loadWatt => setChoice({ loadWatt })} label="Power of the electronic load" /></div> : <ResRow c={c} r="HIGH" />}
      {el && <><span>Current limit</span><ResRow c={c} r="HIGH" /></>}
    </div>}
    {c.load !== 'none' && <p class="mut" style="margin-top:14px">Type the values printed on them. The unit never goes over this power.</p>}</>;
}
function StepsPage({ c }: { c: Choice }) {
  const p = activeProfile.value, none = c.load === 'none';
  const SAYS: Record<Step, string> = { VOLT: 'Set voltage and measured voltage', ZERO: 'What it reads with nothing connected', LOW: 'Up to 0.4 mA', MID: 'Up to 40 mA', HIGH: 'Up to 3 A', LIM: 'Where the unit stops the current' };
  return <><h3>What to calibrate</h3>
    {p && <div class="warnbox" role="alert">The device limit {p.name} is on. The calibration needs more than it allows.<br /><button class="btn2" onClick={() => { activeId.value = null; }}>Turn it off</button></div>}
    <div class="steps" style="max-width:520px">{STEPS.map(s => {
      const off = none && needsLoad(s.id) ? 'Needs a load.' : undefined, on = !off && c.steps.includes(s.id), flip = () => setChoice({ steps: on ? c.steps.filter(x => x !== s.id) : [...c.steps, s.id] });
      return <div class={`step pick ${off ? 'dis' : ''}`} key={s.id} onClick={() => { if (!off) flip(); }}><Tick on={on} flip={flip} label={s.name} off={off} /><span class="t">{s.name}</span><span class="st mut">{off ?? SAYS[s.id]}</span></div>;
    })}</div>
    <p class="mut" style="margin-top:14px">The old calibration is saved as a file first. Nothing changes in the unit until you save at the end.</p></>;
}

/* ---------- The run ---------- */
const scaleFor = (k: Kind, a: number): Scale => (k === 'V' ? 'V' : a >= 0.5 ? 'A' : a >= 1e-3 ? 'mA' : 'µA');
const dialFor = (k: Kind, step: Step): Dial => (k === 'V' ? 'V' : step === 'HIGH' || step === 'LIM' ? 'A' : 'mA');

/** What is orange in the drawing: the same lines, in the same order, as in the list. */
function hotOf(was: Wires, to: Wires, dial: number): Scene['hot'] {
  const h: Scene['hot'] = {}; let n = 0;
  if (!to.meter && !to.load) return { off: 1 };
  if (was.load && !to.load) h.off = ++n;
  if (!was.meter) { h.com = ++n; h.v = ++n; }
  if (to.load) {
    if (!was.load) { h.load = ++n; h.sock = ++n; } else {
      if (was.load.ohm !== to.load.ohm || was.load.watt !== to.load.watt) h.load = ++n;
      if (was.socket !== to.socket) h.sock = ++n;
    }
  }
  if (dial) h.dial = ++n;
  return h;
}
const FAULT_HOT: Record<Trouble['show'], Scene['hot']> = { short: { v: 0 }, free: { off: 1 }, loadon: {}, noload: { dial: 1, sock: 2, load: 3, fuse: 4 }, load: { load: 0 }, swap: { com: 0, v: 0, sock: 0 }, dialV: { dial: 1, com: 2, v: 2 }, dialA: { dial: 1 }, none: {} };

function Run({ g, frame, panel, ask: askStop }: { g: Guide; frame: Frame; panel: boolean; ask: () => void }) {
  const s = g.stat.value, j = g.job(), c = g.choice, auto = !!g.meter?.auto;
  const [typing, setTyping] = useState<Kind>('V');
  if (!j) return frame(null, null);
  const kind = g.kind(), name = STEPS.find(x => x.id === j.step)!.name, was = g.wires.value, t = g.trouble.value, state = s?.state;
  const stopB = <button class="btn2" onClick={askStop}>Stop</button>, skipStep = <button class="btn2" onClick={() => void g.skipStep()}>Skip step</button>;
  const lost = g.noLink.value && <div class="warnbox bad" role="alert">No answer from the unit. The output turns off by itself.</div>;
  const title = <h3>{name}{j.set === 'CHEC' ? ', check' : ''}</h3>;
  const draw = (o: Partial<Scene> & Pick<Scene, 'wires' | 'say'>) => <Wiring s={{ panel, bench: auto, dial: dialFor(kind, j.step), hot: {}, faultKind: kind, ...o }} />;

  if (g.refused.value) return frame(<><span class="fl"></span>{stopB}{skipStep}<button class="btn2 pri" onClick={() => void g.restart()}>Try again</button></>,
    <>{title}<div class="warnbox" role="alert">{g.refused.value}</div></>);

  // The wires already are as asked: the next test starts by itself.
  const same = !!s && state === 'WIRE' && !t && g.known.value && !ownCurrent(j, s.note) && !loadToZero(wiresFor(c, j, s.note), s.note) && sameWires(wiresFor(c, j, s.note), was);
  if (!s || (state === 'WIRE' && !same)) {
    const to = s ? wiresFor(c, j, s.note) : was, lines = s ? wireTodo(was, to) : [], dial = !auto && to.meter && (!was.meter || (!was.load && !!to.load)) && kind === 'V';
    const own = !!s && ownCurrent(j, s.note) && !auto;
    if (dial && !own) lines.push('Turn the dial to DC volts.');
    if (own) lines.push('Turn the dial to DC amps.');
    const zero = !!s && loadToZero(to, s.note), hot = hotOf(was, to, dial || own ? 1 : 0);
    if (zero) { lines.push('Set the electronic load to 0 A, constant current.'); hot.load ??= lines.length; }
    const change = t?.change && isRange(j.step), sw = t?.show === 'swap';
    const say = t ? `${t.title}. ${t.todo.join(' ')}` : lines.join(' ') || 'The wires stay as they are.';
    return frame(<><span class="fl">{g.said.value}</span>{stopB}{skipStep}<button class="btn2 pri" disabled={!s} onClick={() => void (change ? g.restart(choice.peek()) : g.wired())}>{t ? 'Test again' : 'Wires are ready'}</button></>,
      <div class="two">{draw({ wires: to, hot: t ? FAULT_HOT[t.show] : hot, fault: t?.show, from: t ? null : was.socket, dial: !to.meter ? 'OFF' : dialFor(kind, j.step), say, ...(t?.show === 'noload' || sw ? { dial: dialFor(kind, j.step) } : {}) })}
        <div class="do" aria-live="polite">{title}{lost}
          <p class="safe"><i></i>Output is off. You can change the wires.</p>
          {t && <div class="warnbox" role="alert"><b>{t.title}</b></div>}
          {!t && !lines.length ? <p>The wires stay as they are.</p> : <ol class="todo">{(t?.todo ?? lines).map(x => <li key={x}>{x}</li>)}</ol>}
          {change && <><div class="lab">Resistor</div><ResRow c={choice.value} r={j.step as Range} /></>}
          {!t && to.socket === '10A' && was.socket !== '10A' && <><div class="warnbox">Up to {ampText(mostAmps(c, j.step))} flows now. In the mA socket it blows the fuse.</div><p class="mut">One socket for all amps? Leave the lead there if it takes {ampText(mostAmps(c, j.step))}.</p></>}
          {!t && to.socket === 'mA' && j.step === 'MID' && <p class="mut">Up to {ampText(mostAmps(c, 'MID'))} flows through the mA socket. It takes less? Skip this step.</p>}
        </div></div>);
  }

  const bar = s.points > 0 && <div class="calbar" role="progressbar" aria-label="Points" aria-valuemin={0} aria-valuemax={s.points} aria-valuenow={s.point}><i style={`width:${Math.max(0, s.point - 1) / s.points * 100}%`}></i></div>;
  const where = s.points > 0 && <p class="mut">{j.set === 'CHEC' ? 'Check' : 'Point'} {s.point} of {s.points}{s.left ? `, ${s.left} left out` : ''}</p>;
  if (state === 'RUN') return frame(<><span class="fl"></span>{stopB}{j.part !== 'LOW' && skipStep}</>,
    <div class="two">{draw({ wires: was, dial: was.meter ? dialFor(kind, j.step) : 'OFF', say: 'The unit works alone.' })}<div class="do" aria-live="polite">{title}{lost}<p class="safe live"><i></i>Output is on. Leave the wires.</p>
      <p>The unit works alone. Time left:</p><div class="bignum">{s.seconds > 0 ? `${Math.floor(s.seconds / 60)}:${String(Math.round(s.seconds % 60)).padStart(2, '0')}` : '-'}</div></div></div>);

  const target = kind === 'V' ? `${+s.setV.toFixed(4)} V` : show(s.setA, 'A').replace(/0+ /, ' ').replace(/\. /, ' ');
  if (state === 'SET') return frame(<><span class="fl"></span>{stopB}<button class="btn2" onClick={() => void g.skipPoint()}>Skip</button></>,
    <div class="two">{draw({ wires: was, hot: { load: 1 }, say: `Set the electronic load to ${target}.` })}<div class="do" aria-live="polite">{title}{lost}<p class="safe live"><i></i>Output is on. Leave the wires.</p>{bar}{where}<ol class="todo"><li>Set the electronic load to</li></ol><div class="bignum">{target}</div><p class="mut">Goes on by itself when the current is right.</p></div></div>);

  const reads = state === 'TEST' || state === 'READ';
  if (!reads) return frame(<><span class="fl"></span>{stopB}</>, <div class="two">{draw({ wires: was, say: 'The unit goes to the next point.' })}<div class="do" aria-live="polite">{title}{lost}<p class="safe live"><i></i>Output is on. Leave the wires.</p>{bar}{where}<p>{state === 'MOVE' ? `Going to ${target}.` : 'One moment.'}</p></div></div>);
  const both = g.both.value && kind === 'A' && state === 'READ', now: Kind = kind === 'V' ? 'V' : both && !g.meter ? typing : 'A';
  const shownKind: Kind = g.meter ? g.reading.value ?? kind : now;
  const pic = draw({ wires: was, dial: dialFor(shownKind, j.step), hot: t ? FAULT_HOT[t.show] : !auto && (now === 'A' || both) ? { dial: 1 } : {}, fault: t?.show, say: t ? `${t.title}. ${t.todo.join(' ')}` : 'Read the meter.' });
  const top = <>{title}{lost}<p class="safe live"><i></i>Output is on. Leave the wires.</p>{state === 'TEST' ? <p class="mut">Test with a small current.</p> : <>{bar}{where}</>}
    {t && <><div class="warnbox" role="alert"><b>{t.title}</b></div><ol class="todo">{t.todo.map(x => <li key={x}>{x}</li>)}</ol></>}
    {!g.both.value && kind === 'A' && (!g.meter || auto) && <div class="warnbox">Your meter cannot do both at once. Amps only from here.</div>}</>;
  if (g.meter) return <Auto g={g} frame={frame} pic={pic} top={top} kind={shownKind} stopB={stopB} />;
  return <Typed key={`${g.at.value}.${s.point}.${state}`} g={g} frame={frame} pic={pic} top={top} kind={kind} now={now} both={both} setNow={setTyping} stopB={stopB} />;
}

function Diff({ kind, unitV, meterV }: { kind: Kind; unitV: number; meterV: number | null }) {
  return <div class="reads"><span>Unit</span><b>{show(unitV, kind)}</b><span>Meter</span><b>{meterV === null ? '-' : show(meterV, kind, unitV)}</b><span>Difference</span><b>{meterV === null ? '-' : errText(unitV - meterV, kind)}</b></div>;
}
function Typed({ g, frame, pic, top, kind, now, both, setNow, stopB }: { g: Guide; frame: Frame; pic: ComponentChildren; top: ComponentChildren; kind: Kind; now: Kind; both: boolean; setNow: (k: Kind) => void; stopB: ComponentChildren }) {
  const s = g.stat.value!, [text, setText] = useState(''), [scale, setScale] = useState<Scale>(scaleFor(now, s.setA)), [volts, setVolts] = useState<number | undefined>(), [busy, setBusy] = useState(false), field = useRef<HTMLInputElement>(null);
  useEffect(() => { setNow(both ? 'V' : kind); }, []);
  // The dial opened the amps path: the volts are left out, and the field asks for amps.
  useEffect(() => { if (s.note === 'OPEN' && both && now === 'V') { g.both.value = false; setText(''); setNow('A'); } }, [s.note]);
  useEffect(() => { setScale(scaleFor(now, s.setA)); field.current?.focus(); }, [now]);
  const v = parseTyped(text, now, scale), ok = v && 'value' in v ? v : null, unitNow = now === 'V' ? s.volts : s.amps, d = ok && !(s.note === 'OPEN' && now === 'A') ? doubt(now, ok.value, unitNow, scale) : null;
  const first = both && now === 'V', open = s.note === 'OPEN';
  const go = async () => {
    if (!ok || busy) return;
    if (first) { setVolts(ok.value); setText(''); g.said.value = null; g.trouble.value = null; setNow('A'); return; }
    setBusy(true); const done = await g.give(ok.value, ok.step, volts); setBusy(false);
    if (!done) field.current?.select();
  };
  const back = () => { if (both && now === 'A') { setNow('V'); setText(''); setVolts(undefined); } else void g.back(); };
  const noBack = s.state === 'TEST' || (s.point < 2 && !(both && now === 'A'));
  return frame(<><span class="fl"></span>{stopB}{!noBack && <button class="btn2" onClick={back}>Back</button>}{s.state === 'READ' && <button class="btn2" onClick={() => void g.skipPoint()}>Skip</button>}
    <button class="btn2 pri" disabled={!ok || busy || (open && !first)} onClick={() => void go()}>Next</button></>,
    <div class="two">{pic}<div class="do">{top}
      {kind === 'A' && !g.trouble.value && <ol class="todo"><li>Turn the dial to {now === 'V' ? 'DC volts' : 'DC amps'}.</li></ol>}
      <label><span class="lab">What does the meter show?</span>
        <span class="bigin"><input ref={field} value={text} inputMode="decimal" autocomplete="off" spellcheck={false} aria-label={now === 'V' ? 'Volts on the meter' : 'Amps on the meter'} aria-describedby="calsaid" onInput={e => { setText((e.target as HTMLInputElement).value); g.said.value = null; }} />
          {now === 'V' ? <u>V</u> : <select value={scale} aria-label="Unit on the meter" onChange={e => setScale((e.target as HTMLSelectElement).value as Scale)}>{(['A', 'mA', 'µA'] as Scale[]).map(x => <option key={x}>{x}</option>)}</select>}</span></label>
      <Diff kind={now} unitV={unitNow} meterV={ok?.value ?? null} />
      <div id="calsaid" aria-live="polite">
        {v && 'error' in v && <div class="warnbox">{v.error}</div>}
        {g.said.value && <div class="warnbox" role="alert">{g.said.value}</div>}
        {open && now === 'A' && <div class="warnbox">Waiting for the current.</div>}
        {d && !g.said.value && <div class="warnbox">{d.text}{d.fix && <><br /><button class="btn2" onClick={() => { const f = d.fix!; if (now === 'V') setText(`${text.replace(/[^\d.,+-eE]/g, '')} ${f.scale}`); else { setScale(f.scale); setText(text.replace(/\s*[a-zA-Zµμ]+\s*$/, '')); } field.current?.focus(); }}>Use {d.fix.scale}</button></>}</div>}
      </div>
    </div></div>);
}
function Auto({ g, frame, pic, top, kind, stopB }: { g: Guide; frame: Frame; pic: ComponentChildren; top: ComponentChildren; kind: Kind; stopB: ComponentChildren }) {
  const s = g.stat.value!, x = g.still.value, last = x?.all[x.all.length - 1], held = g.held.value;
  return frame(<><span class="fl">{held ? '' : x ? (x.still ? 'The meter stands still.' : 'Waiting for the meter to stand still.') : 'Reading the meter.'}</span>{stopB}{s.state === 'READ' && <button class="btn2" onClick={() => { g.held.value = null; void g.skipPoint(); }}>Skip</button>}
    {held && <button class={`btn2 ${g.asks.value ? '' : 'pri'}`} onClick={() => g.again()}>Measure again</button>}{g.asks.value && <button class="btn2 pri" onClick={() => g.confirm()}>It is right</button>}</>,
    <div class="two">{pic}<div class="do">{top}
      {!g.meter!.auto && kind === 'A' && !held && <ol class="todo"><li>Turn the dial to DC amps.</li></ol>}
      {held && !g.trouble.value && <div class="warnbox" role="alert">{held}</div>}
      <Diff kind={kind} unitV={kind === 'V' ? s.volts : s.amps} meterV={last?.value ?? null} />
      <div class="reads"><span>Readings</span><b>{x ? `${x.all.length}, last ${Math.min(x.n, STILL_N)} count` : '-'}</b><span>Spread</span><b>{x && x.n > 1 ? errText(x.span, kind).slice(1) : '-'}</b><span>Waited</span><b>{x ? `${x.waited.toFixed(1)} s` : '-'}</b></div>
    </div></div>);
}

/* ---------- The end ---------- */
function Result({ g, frame, ask: askStop }: { g: Guide; frame: Frame; ask: () => void }) {
  const rows = g.rows.value, v = verdicts(rows), worse = v.filter(x => x.worse), phase = g.phase.value, u = unit.value, c = g.choice, [more, setMore] = useState(false), [said, setSaid] = useState('');
  const any = g.stat.value?.unsaved || g.jobs.value.length > 0 && rows.length > 0, name = (s: Step) => STEPS.find(x => x.id === s)!.name, k = (s: Step): Kind => (needsLoad(s) ? 'A' : 'V');
  const typed = rows.find(r => r.kind === 'V' && taken(r) && Math.abs(r.meter) > 1), digits = typed ? digitsOf(typed.meter, typed.step1) : null;
  const high = rows.filter(r => r.step === 'HIGH' && taken(r)), top = Math.max(0, ...high.map(r => Math.abs(r.meter))), chk = Math.max(0, ...high.filter(r => r.check).map(r => Math.abs(r.meter)));
  const save = async () => {
    const m = meterCfg.peek(), left = STEPS.filter(s => !stepsOf(c).includes(s.id) || g.skipped.peek().includes(s.id)).map(s => s.name);
    const loads = stepsOf(c).filter(isRange).map(s => { const l = loadOf(c, s); return l.ohm ? `${ohmText(l.ohm)} ${l.watt} W` : `electronic load ${l.watt} W`; });
    const html = calReport({ date: new Date(), unit: u.model, serial: u.serial, firmware: u.firmware, meter: c.way === 'meter' ? setOf(m.set).name : 'Values typed by hand', load: [...new Set(loads)].join(', ') || 'None', rows, saved: g.phase.peek() === 'saved', skipped: left, fontCss: await reportFont().catch(() => '') });
    const n = await saveBytes(bytes(html), `PowerAnalyzer-calibration-${stamp(new Date())}.html`, { name: 'Calibration report', ext: 'html' }); if (n) setSaid('Report saved.');
  };
  const report = <button class="btn2" disabled={!rows.length} onClick={() => void save()}>Save report...</button>;
  const foot = phase === 'saved' ? <><span class="fl">{said || 'Output is off.'}</span>{report}<button class="btn2 pri" onClick={closeDialog}>Close</button></>
    : <><span class={`fl ${g.said.value ? 'bad' : ''}`}>{g.said.value ?? (phase === 'saving' ? 'Saving.' : said || 'Not saved yet.')}</span>{report}
      <button class={`btn2 ${worse.length ? 'pri' : ''}`} disabled={phase === 'saving'} onClick={worse.length ? () => { void g.stop(); closeDialog(); } : askStop}>Keep the old one</button>
      <button class={`btn2 ${worse.length ? '' : 'pri'}`} disabled={phase === 'saving' || !any} onClick={() => void g.save()}>Save</button></>;
  return frame(foot, <>
    {phase === 'saved' ? <h3 class="good">Calibrated</h3> : worse.length ? <h3 class="bad">Worse than before</h3> : <h3 class={v.length ? 'good' : ''}>{v.length ? 'Calibrated. Save it?' : 'All steps done'}</h3>}
    {worse.length > 0 && phase !== 'saved' && <p>{worse.map(x => name(x.step)).join(', ')}: the error is larger now. Check the meter and the wires, and do it again.</p>}
    {phase === 'saved' && <p>Saved in the unit.</p>}
    {v.length > 0 && <div class="tw"><table class="meas"><tbody><tr><th>Largest error</th><th>Before</th><th>After</th></tr>
      {v.map(x => <tr key={x.step}><td>{name(x.step)}</td>{x.checked ? <><td>{errText(x.before, k(x.step)).slice(1)}</td><td class={x.worse ? 'bad' : 'good'}>{errText(x.after, k(x.step)).slice(1)}</td></> : <td colSpan={2} class="mut">Not checked</td>}</tr>)}</tbody></table></div>}
    {v.length > 0 && <p class="mut">Measured at points in between, not at the calibrated ones.{top > 0 ? ` High current: calibrated up to ${ampText(top)}, ${chk ? `checked at ${ampText(chk)}` : 'not checked'}.` : ''}</p>}
    {stillOff(rows).map((r, i) => <div class="warnbox" key={i}>{r.kind === 'V' ? `${+r.setV.toFixed(4)} V` : show(r.setA, 'A')}: still off by {errText(r.after - r.meter, r.kind)}.</div>)}
    {digits !== null && typed && <p class="mut">No better than your meter: {digits} digits, smallest step {errText(typed.step1, 'V').slice(1)} at {+typed.setV.toFixed(2)} V.</p>}
    {rows.length > 0 && <><button class="foldb" aria-expanded={more} onClick={() => setMore(!more)}>{more ? '▾' : '▸'} Details</button>
      {more && <div class="tw"><table class="meas"><tbody><tr><th>Point</th><th>Meter</th><th>Error before</th><th>Error after</th><th>Readings</th></tr>
        {rows.map((r, i) => <tr key={i}><td>{r.kind === 'V' ? `${+r.setV.toFixed(4)} V` : show(r.setA, 'A')}{r.check ? ', check' : ''}</td>{taken(r)
          ? <><td>{show(r.meter, r.kind)}</td><td>{errText(r.before - r.meter, r.kind)}</td><td>{errText(r.after - r.meter, r.kind)}</td><td>{r.count || 1}</td></>
          : <td colSpan={4} class="mut">{LEFT[r.state] ?? 'Not taken'}</td>}</tr>)}</tbody></table></div>}</>}
  </>);
}
