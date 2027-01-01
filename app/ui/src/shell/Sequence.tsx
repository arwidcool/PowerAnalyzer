// Source sequence editor, from the approved mockup screen 04 (sequence). Steps are edited, previewed, saved and
// imported as CSV here, and run on the unit with SOUR:SEQ.
import { named } from './named';
import { signal } from '@preact/signals';
import { useEffect, useRef } from 'preact/hooks';
import { saveBytes } from '@/link/desktop';
import { showToast } from '@/state/ui';
import { V_MAX, I_MAX, unit, ext, why, seqLive, faultLive, faultWhy, noSet } from '@/state/unit';
import { SHAPES, MAX_STEPS, wave, stepSeconds, type Shape, type Step } from '@/state/seqmath';
import { SweepCenter, SweepTools, sweepView } from './Sweep';
import { SeqData, openSeqData, seqSource } from './SeqData';
import { isSequenceCsv } from '@/state/dropkind';
import { closeSet } from '@/state/volt';
import { activeTab } from '@/state/capture';
import { css, useCanvasSize, fontTick } from './plot';
import { themeId } from '@/state/ui';
import { span, num } from './format';
import { checkSequence, limitWords, timeTicks, STEP_MIN, TIME_MAX, PERIOD_MIN, V_STEP, I_STEP } from '@/state/seqcheck';
import { startSequence, stopSequence, seqPlace, seqRun } from '@/state/seqrun';
import { recCount, stayWhy, type AtEnd } from '@/state/seqrec';
import { conAdd } from '@/state/conlog';
import { Ico } from './icons';

export const SEQ_TAB = -1;
const KEY = 'pa.sequence';
const DEF: Step[] = [
  { shape: 'Ramp', v: 3.3, i: 2, ramp: 0.2, hold: 0, rec: false, stopA: null },
  { shape: 'Hold', v: 3.3, i: 2, ramp: 0, hold: 2, rec: true, stopA: null },
  { shape: 'Step', v: 2.9, i: 2, ramp: 0, hold: 1, rec: true, stopA: null },
];
const load = (): { steps: Step[]; repeat: number; end?: AtEnd } => {
  try {
    const j = JSON.parse(localStorage.getItem(KEY) || ''), n = (x: unknown, to: number) => typeof x === 'number' && x >= 0 && x <= to;
    // Another version can have left it, or a project of one: only steps this one can run.
    const l: Step[] = (Array.isArray(j.steps) ? j.steps : []).filter((s: Step) => s && SHAPES.includes(s.shape) && n(s.v, V_MAX) && n(s.i, I_MAX) && n(s.ramp, TIME_MAX) && n(s.hold, TIME_MAX))
      .map((s: Step) => ({ ...s, rec: s.rec === true, stopA: n(s.stopA, I_MAX) ? s.stopA : null })).slice(0, MAX_STEPS);
    if (l.length) return { steps: l, repeat: n(j.repeat, 10000) && j.repeat >= 1 ? j.repeat : 1, end: j.end };
  } catch { /* none saved */ }
  return { steps: DEF, repeat: 1 };
};
const st = load();
export const seqOpen = signal(false);
const steps = signal<Step[]>(st.steps);
const repeat = signal(st.repeat);
const atEnd = signal<AtEnd>(st.end === 'stay' ? 'stay' : 'off');
const sel = signal(0);
const keep = () => { try { localStorage.setItem(KEY, JSON.stringify({ steps: steps.value, repeat: repeat.value, end: atEnd.value })); } catch { /* storage off */ } };
const edit = (k: number, p: Partial<Step>) => { steps.value = steps.value.map((s, j) => (j === k ? { ...s, ...p } : s)); keep(); };

export function openSweep() { sweepView.value = true; seqOpen.value = true; activeTab.value = SEQ_TAB; }
export function openSequence() { sweepView.value = false; seqOpen.value = true; activeTab.value = SEQ_TAB; }
export function closeSequence() { seqOpen.value = false; if (activeTab.value === SEQ_TAB) activeTab.value = 0; }

const total = () => steps.value.reduce((a, s) => a + stepSeconds(s), 0);

/** Steps made from a file or a recording (SeqData.tsx), into the editor. */
function takeSteps(s: Step[], from: string) { steps.value = s; sel.value = 0; keep(); openSequence(); showToast(`${s.length} steps from ${from}.`, 2500, { kind: 'ok' }); }

export const runSequence = () => startSequence(steps.peek(), repeat.peek(), atEnd.peek());
const endWords = () => (atEnd.value === 'stay' ? 'stay on' : 'output off');

/** The last check, for the steps it was made of. */
const checkedOf = signal<{ steps: Step[]; bad: string[] } | null>(null);
/** The unit's own ceilings when it tells them, never above what it can make. */
function check() {
  const top = (q: string, m: number) => { const x = Number(ext.peek()[q]); return x > 0 ? Math.min(m, x) : m; };
  const bad = checkSequence(steps.peek(), { v: top('VOLT:MAX', VMAX), i: top('CURR:MAX', IMAX), trip: unit.peek().ovp });
  checkedOf.value = { steps: steps.peek(), bad };
  const n = steps.peek().length, r = repeat.peek();
  if (bad.length) for (const b of bad) conAdd('e', `sequence: ${b}`);
  else conAdd('a', `sequence checked: ${n} ${n === 1 ? 'step' : 'steps'}, ${r} ${r === 1 ? 'repeat' : 'repeats'}`);
}
/** "Step 2 of 3, repeat 1, 4.2 s" while it runs. */
const progress = () => { const l = seqPlace(steps.value.length); return !l ? null : l.waits ? 'Waiting for the output.' : l.held ? 'Steps done. Output stays on.' : `Step ${l.step} of ${seqRun.value?.steps.length ?? steps.value.length}, repeat ${l.run}, ${l.seconds.toFixed(1)} s`; };
/** Alone, so the table of steps is not drawn again at every answer of the unit. */
const Progress = () => <>{progress() ?? why('SEQ') ?? ''}</>;
function RunBtn() {
  const lock = noSet('SEQ'), no = lock ?? (faultLive.value ? faultWhy() : undefined) ?? (atEnd.value === 'stay' ? stayWhy(steps.value.length, repeat.value) ?? undefined : undefined), on = !!seqLive.value?.on;
  return on ? <button class="btn2 pri" disabled={!!lock} title={lock} onClick={() => void stopSequence()}>Stop</button>
    : <button class="btn2 pri" disabled={!!no} title={no} onClick={() => void runSequence()}><Ico n="play" />Run sequence</button>;
}

/** The set window's Sequence tab. */
export function SeqTab() {
  const no = why('SEQ');
  return (
    <div class="sw-seq">
      <table class="meas"><tbody><tr><th>Step</th><th>Shape</th><th>Voltage</th><th>Time</th></tr>
        {steps.value.slice(0, 8).map((s, j) => <tr key={j} class={seqPlace(steps.value.length)?.step === j + 1 ? 'sel' : ''}>
          <td>{j + 1}</td><td class="mut">{s.shape}</td><td>{s.v.toFixed(3)} V</td><td>{span(stepSeconds(s))}</td></tr>)}
      </tbody></table>
      <div class="mut note">{progress() ?? `${steps.value.length} ${steps.value.length === 1 ? 'step' : 'steps'}, ${span(total() * repeat.value)}`}{no ? `. ${no}` : ''}</div>
      <div class="sw-foot"><button class="btn2" onClick={() => { closeSet(); openSequence(); }}>Edit steps</button><span class="sp"></span>
        <button class="btn2" onClick={closeSet}>Cancel</button><RunBtn /></div>
    </div>
  );
}
const VMAX = V_MAX, IMAX = I_MAX;

function toCsv() {
  return 'Shape,Voltage V,Current limit A,Ramp s,Hold s,Record,Stop if over A\n' + steps.value.map(s => `${s.shape},${s.v},${s.i},${s.ramp},${s.hold},${s.rec ? 1 : 0},${s.stopA ?? ''}`).join('\n') + '\n';
}
function fromCsv(t: string): Step[] | string {
  const out: Step[] = [];
  const lines = t.split(/\r?\n/).filter(l => l.trim() && l[0] !== '#');
  for (let n = 1; n < lines.length; n++) {
    const c = lines[n].split(',');
    const shape = c[0]?.trim() as Shape, v = +c[1], i = +c[2], ramp = +c[3], hold = +c[4];
    if (!SHAPES.includes(shape) || ![v, i, ramp, hold].every(isFinite)) return `Line ${n + 1} is not a step.`;
    if (v < 0 || v > VMAX || i < 0 || i > IMAX) return `Line ${n + 1} is out of range.`;
    if (ramp < 0 || hold < 0) return `Line ${n + 1}: negative time.`;
    if (ramp > TIME_MAX || hold > TIME_MAX) return `Line ${n + 1}: over 10 h.`;
    const stop = c[6]?.trim() ? +c[6] : null;
    if (stop !== null && !(isFinite(stop) && stop >= 0 && stop <= IMAX)) return `Line ${n + 1} is out of range.`;
    out.push({ shape, v, i, ramp, hold, rec: c[5]?.trim() === '1', stopA: stop });
  }
  if (out.length > MAX_STEPS) return `${out.length} steps. The unit takes ${MAX_STEPS}.`;
  return out.length ? out : 'No steps in the file.';
}

/** The steps of a sequence CSV in the editor. */
export function loadSequence(t: string, name = 'the file') {
  if (!isSequenceCsv(t)) { openSequence(); openSeqData({ name, text: t }); return; }
  const r = fromCsv(t);
  if (typeof r === 'string') { showToast(`Import failed: ${r}`, 5000, { kind: 'error' }); return; }
  steps.value = r; sel.value = 0; keep(); openSequence(); showToast(`${r.length} steps read.`, 2000, { kind: 'ok' });
}

function Preview() {
  const cv = useRef<HTMLCanvasElement>(null);
  const size = useCanvasSize(cv);
  useEffect(() => {
    const c = cv.current; if (!c) return;
    c.width = Math.round(size.w * size.k); c.height = Math.round(size.h * size.k);
    const g = c.getContext('2d')!, W = c.width, H = c.height, dpr = size.k;
    g.clearRect(0, 0, W, H);
    const L = 70 * dpr, R = 70 * dpr, T = 10 * dpr, B = 22 * dpr, tt = Math.max(1e-3, total());
    // Each axis is cut to its own steps, four equal divisions up to the next of 0.4, 1, 2, 4, 8 or 16.
    const top = (m: number) => [0.4, 1, 2, 4, 8, 16].find(c => c >= m) ?? 16;
    const vTop = top(Math.max(...steps.value.map(s => s.v), 0)), iTop = top(Math.max(...steps.value.map(s => s.i), 0));
    const x = (t: number) => L + (t / tt) * (W - L - R), yv = (v: number) => H - B - (v / vTop) * (H - T - B), yi = (i: number) => H - B - (i / iTop) * (H - T - B);
    g.strokeStyle = css('--rule'); g.lineWidth = 1;
    g.font = `${11 * dpr}px Barlow, sans-serif`; g.fillStyle = css('--muted');
    for (let k = 0; k <= 4; k++) {
      const v = vTop * k / 4, i = iTop * k / 4;
      g.beginPath(); g.moveTo(L, yv(v)); g.lineTo(W - R, yv(v)); g.stroke();
      g.textAlign = 'right'; g.fillText(`${+v.toFixed(2)} V`, L - 8 * dpr, yv(v) + 4 * dpr);
      g.textAlign = 'left'; g.fillText(`${+i.toFixed(2)} A`, W - R + 8 * dpr, yi(i) + 4 * dpr);
    }
    g.textAlign = 'center';
    for (const t of timeTicks(tt, Math.max(2, Math.min(8, Math.floor((W - L - R) / (90 * dpr)))))) {
      g.beginPath(); g.moveTo(x(t), T); g.lineTo(x(t), H - B); g.stroke();
      g.fillText(t ? span(t) : '0 s', x(t), H - 6 * dpr);
    }
    const volts = (s: Step) => s.v;
    const path = (f: (s: Step) => number, y: (n: number) => number) => {
      let t = 0, prev = 0;
      g.beginPath(); g.moveTo(x(0), y(0));
      for (const s of steps.value) {
        const to = f(s), len = stepSeconds(s);
        if (wave(s.shape) && f === volts) {
          const mid = (prev + to) / 2, amp = (to - prev) / 2, per = Math.max(s.ramp, len / 200);
          g.lineTo(x(t), y(prev));
          for (let j = 0; j <= 400; j++) {
            const dt = (len * j) / 400, ph = (dt / per) % 1;
            g.lineTo(x(t + dt), y(mid + amp * (s.shape === 'Sine' ? -Math.cos(2 * Math.PI * ph) : ph < 0.5 ? 1 : -1)));
          }
          t += len; g.lineTo(x(t), y(to)); prev = to; continue;
        }
        if (s.shape === 'Ramp') { g.lineTo(x(t), y(prev)); g.lineTo(x(t + s.ramp), y(to)); } else { g.lineTo(x(t), y(prev)); g.lineTo(x(t), y(to)); }
        t += len; g.lineTo(x(t), y(to)); prev = to;
      }
      g.stroke();
    };
    g.lineWidth = 2 * dpr; g.strokeStyle = css('--tr1'); g.setLineDash([]); path(volts, yv);
    g.strokeStyle = css('--tr2'); g.setLineDash([6 * dpr, 4 * dpr]); path(s => s.i, yi); g.setLineDash([]);
    let t = 0;
    g.textAlign = 'center'; g.font = `600 ${11 * dpr}px Barlow, sans-serif`;
    steps.value.forEach((s, k) => { const mid = x(t + stepSeconds(s) / 2), wide = x(t + stepSeconds(s)) - x(t);
      if (wide > g.measureText(String(k + 1)).width + 6 * dpr) { g.fillStyle = css(k === sel.value ? '--accent-text' : '--muted'); g.fillText(String(k + 1), mid, T + 12 * dpr); }
      if (k === sel.value) { g.fillStyle = 'rgba(255,107,0,.12)'; g.fillRect(x(t), T, x(t + stepSeconds(s)) - x(t), H - T - B); } t += stepSeconds(s); });
  }, [size, steps.value, sel.value, fontTick.value, themeId.value]);
  return <div class="plot" style="flex:0 0 170px"><canvas ref={cv}></canvas></div>;
}

const NumIn = ({ v, unit, min, max, on }: { v: number; unit: string; min: number; max: number; on: (n: number) => void }) => (
  <span class="fld"><input ref={named} value={String(v)} key={v} onBlur={e => { (e.target as HTMLInputElement).value = String(v); }}
    onKeyDown={e => {
      if (e.key !== 'Enter') return;
      const n = num((e.target as HTMLInputElement).value);
      if (!isFinite(n) || n < min || n > max) { showToast(`Out of range: ${min} to ${max} ${unit}.`, 4000, { kind: 'error' }); return; }
      on(n); (e.target as HTMLInputElement).blur();
    }} /><u>{unit}</u></span>
);

/** Import CSV and Save, on the tab row while the Sequence tab is open (mockup 04). */
export function SeqTools() {
  const save = async () => {
    try { const n = await saveBytes(new TextEncoder().encode(toCsv()), 'sequence.csv', { name: 'CSV', ext: 'csv' }); if (n) showToast(`Saved ${n.split(/[\\/]/).pop()}.`, 2500, { kind: 'ok' }); }
    catch (e) { showToast(`Not saved: ${(e as Error).message}`, 5000, { kind: 'error' }); }
  };
  const imp = (el: HTMLInputElement) => {
    const f = el.files?.[0]; el.value = '';
    if (!f) return;
    void f.text().then(t => loadSequence(t, f.name));
  };
  const which = <div class="seg sm">{([['Steps', false], ['I/V sweep', true]] as const).map(([n, v]) => <button key={n} class={sweepView.value === v ? 'on' : ''} aria-pressed={sweepView.value === v} onClick={() => (sweepView.value = v)}>{n}</button>)}</div>;
  if (sweepView.value) return <>{which}<SweepTools /></>;
  return (<>{which}
    <label class="btn2 sm"><Ico n="open" />Import CSV<input type="file" accept=".csv" style="display:none" onChange={e => imp(e.target as HTMLInputElement)} /></label>
    <button class="btn2 sm" onClick={() => void save()}><Ico n="save" />Save</button>
  </>);
}

export const SequenceCenter = () => (sweepView.value ? <SweepCenter /> : <StepsCenter />);
function StepsCenter() {
  const ss = steps.value, k = Math.min(sel.value, ss.length - 1);
  const add = (s: Step) => { steps.value = [...ss, s]; sel.value = ss.length; keep(); };
  return (
    <div class="seqview">
      <SeqData take={takeSteps} limit={ss[k]?.i ?? unit.value.limitA ?? 0.5} />
      <div class="seqmain">
        <div class="plotwrap">
          <div class="legend"><span class="eyebrow" style="margin-right:6px">PREVIEW</span>
            <span class="lg"><i style="background:var(--tr1)"></i>Voltage<b>{ss.length} steps</b></span>
            <span class="lg"><i style="background:var(--tr2);height:0;border-top:2px dashed var(--tr2)"></i>Current limit<b>{limitWords(ss)}</b></span>
            <span class="lright"><span class="lab">Total</span><b class="tab" style="font-weight:600">{span(total())}</b>
              <span class="lab" style="margin-left:8px">Repeat</span><NumIn v={repeat.value} unit="times" min={1} max={10000} on={n => { repeat.value = Math.round(n); keep(); }} /></span>
          </div>
          <Preview />
          <div class="seqtable">
            <table class="meas"><tbody>
              <tr><th>Step</th><th>Shape</th><th>Voltage</th><th>Current limit</th><th>Ramp</th><th>Hold</th><th>Record</th><th>Then</th></tr>
              {ss.map((s, j) => (
                <tr key={j} class={j === k ? 'sel' : ''} onClick={() => (sel.value = j)} style="cursor:pointer">
                  <td>{j + 1}</td><td class="mut">{s.shape}</td><td>{s.v.toFixed(3)} V</td><td>{s.i.toFixed(3)} A</td>
                  <td>{wave(s.shape) ? `${span(s.ramp)} period` : s.ramp ? span(s.ramp) : '-'}</td><td>{s.hold ? span(s.hold) : '-'}</td><td class={s.rec ? '' : 'mut'}>{s.rec ? 'On' : 'Off'}</td>
                  <td class="mut">{j < ss.length - 1 ? 'Next' : repeat.value > 1 ? `Repeat, then ${endWords()}` : atEnd.value === 'stay' ? 'Stay on' : 'Output off'}</td></tr>
              ))}
            </tbody></table>
            <div style="display:flex;gap:8px;margin-top:6px">
              <button class="btn2 sm" disabled={ss.length >= MAX_STEPS} onClick={() => add({ ...ss[k] ?? DEF[0], shape: 'Step' })}><Ico n="plus" />Add step</button>
              <button class="btn2 sm" disabled={ss.length <= 1} onClick={() => { steps.value = ss.filter((_, j) => j !== k); sel.value = Math.max(0, k - 1); keep(); }}>Delete step</button>
              {(['Sine', 'Square'] as Shape[]).map(sh => <button key={sh} class="btn2 sm" disabled={ss.length >= MAX_STEPS} onClick={() => add({ ...(ss[k] ?? DEF[0]), shape: sh, ramp: 0.1, hold: Math.max(1, ss[k]?.hold ?? 1) })}>{sh}</button>)}
              <button class="btn2 sm" disabled={!seqSource()} title={seqSource() ? undefined : 'Open a recording first.'} onClick={() => openSeqData(null)}>From capture</button>
              <label class="btn2 sm" title="CSV of time and voltage">From CSV<input type="file" accept=".csv,.txt" style="display:none" onChange={e => { const el = e.target as HTMLInputElement, f = el.files?.[0]; el.value = ''; if (f) void f.text().then(text => openSeqData({ name: f.name, text })); }} /></label>
            </div>
          </div>
        </div>
      </div>
      <div class="seqside">
        {ss[k] && <div class="panel"><h2>Step {k + 1}</h2>
          <div class="frow shape"><span>Shape</span><div class="seg sm">{SHAPES.map(sh => <button key={sh} class={ss[k].shape === sh ? 'on' : ''} onClick={() => edit(k, { shape: sh, ramp: sh === 'Ramp' || wave(sh) ? ss[k].ramp || 0.1 : 0 })}>{sh}</button>)}</div></div>
          <div class="frow"><span>Voltage</span><NumIn v={ss[k].v} unit="V" min={0} max={VMAX} on={n => edit(k, { v: n })} /></div>
          <div class="frow"><span>Current limit</span><NumIn v={ss[k].i} unit="A" min={0} max={IMAX} on={n => edit(k, { i: n })} /></div>
          {(ss[k].shape === 'Ramp' || wave(ss[k].shape)) && <div class="frow"><span>{wave(ss[k].shape) ? 'Period' : 'Ramp'}</span><NumIn v={ss[k].ramp} unit="s" min={wave(ss[k].shape) ? PERIOD_MIN : STEP_MIN} max={3600} on={n => edit(k, { ramp: n })} /></div>}
          <div class="frow"><span>Hold</span><NumIn v={ss[k].hold} unit="s" min={0} max={36000} on={n => edit(k, { hold: n })} /></div>
          <div class="frow"><span>Record this step</span><button class={`tog ${ss[k].rec ? 'on' : ''}`} aria-label="Record this step" aria-pressed={ss[k].rec} title="Saved as a recording. Steps under 1 s apart share one." onClick={() => edit(k, { rec: !ss[k].rec })}></button></div>
          <div class="frow shape"><span>Then</span><div class="seg sm"><button class="on">{k < ss.length - 1 ? 'Next' : 'End'}</button><button disabled title="The unit cannot wait inside a sequence.">Wait for trigger</button><button disabled title="The unit runs its steps in order.">Go to step</button></div></div>
          <div class="frow"><span>Stop if current over</span><NumIn v={ss[k].stopA ?? 0} unit="A" min={0} max={IMAX} on={n => edit(k, { stopA: n > 0 ? n : null })} /></div>
        </div>}
        <div class="panel"><h2>Run</h2>
          <div class="kv"><span>Steps</span><b>{ss.length}</b><span>Repeats</span><b>{repeat.value}</b><span>Run time</span><b>{span(total() * repeat.value)}</b><span>Smallest step time</span><b>{STEP_MIN * 1e6} µs</b><span>Recordings</span><b>{recCount(ss, repeat.value)}</b></div>
          <div class="frow shape"><span>At the end</span><div class="seg sm">{([['off', 'Output off'], ['stay', 'Stay on']] as [AtEnd, string][]).map(([v, n]) => <button key={v} class={atEnd.value === v ? 'on' : ''} aria-pressed={atEnd.value === v} disabled={v === 'stay' && !!stayWhy(ss.length, repeat.value)} title={v === 'stay' ? stayWhy(ss.length, repeat.value) ?? 'Keeps the last voltage and current limit.' : undefined} onClick={() => { atEnd.value = v; keep(); }}>{n}</button>)}<button disabled title="The unit repeats 10000 times at most.">Never</button></div></div>
          <div style="margin-top:14px;display:flex;gap:8px"><RunBtn /><button class="btn2" onClick={check}>Check</button></div>
          {checkedOf.value?.steps === ss && <div class="seqres" role="status">{checkedOf.value.bad.length ? checkedOf.value.bad.slice(0, 6).map(b => <div key={b} class="bad">{b}</div>) : <div class="good">No problem found.</div>}</div>}
          <div class="mut" style="margin-top:8px;font-size:12px"><Progress /></div>
        </div>
        <div class="panel"><h2>Limits</h2><div class="kv"><span>Voltage</span><b>0 to {VMAX.toFixed(3)} V</b><span>Current limit</span><b>0 to {IMAX.toFixed(3)} A</b><span>Set step</span><b title="Voltage, current limit">{Math.round(V_STEP * 1e6)} µV, {Math.round(I_STEP * 1e6)} µA</b></div></div>
      </div>
    </div>
  );
}
