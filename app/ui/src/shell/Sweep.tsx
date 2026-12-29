// I/V sweep, beside the steps of the Sequence tab: its settings, Start, current against voltage, the table and CSV.
import { signal } from '@preact/signals';
import { useEffect, useRef, useState } from 'preact/hooks';
import { saveBytes } from '@/link/desktop';
import { themeId, showToast } from '@/state/ui';
import { faultLive, rangeKept } from '@/state/unit';
import { setSweep, startSweep, stopSweep, sweep, sweepLimits, sweepSet, sweepWhy, type Sweep } from '@/state/sweep';
import { checkSweep, sweepCsv, sweepVolts, ticks, type Point } from '@/state/sweepmath';
import { ampText, eng, engParts, numIn, span } from './format';
import { css, fontTick, prep, useCanvasSize } from './plot';
import { Ico } from './icons';

export const sweepView = signal(false);
const logI = signal(false);

/** A value with its unit. Taken when the field is left or Enter is pressed. */
function Num({ label, v, unit, k = 1, set, dis }: { label: string; v: number; unit: string; k?: number; set: (v: number) => void; dis: boolean }) {
  const txt = String(+(v * k).toPrecision(9)), [bad, setBad] = useState(false);
  const take = (el: HTMLInputElement) => { const x = numIn(el.value, unit) / k; if (isFinite(x)) { setBad(false); set(+x.toPrecision(9)); el.value = String(+(x * k).toPrecision(9)); } else setBad(true); };
  return <div class="frow"><span>{label}</span><span class={`fld ${bad ? 'bad' : ''}`}><input aria-label={label} key={txt} disabled={dis} defaultValue={txt} onBlur={e => take(e.currentTarget)} onKeyDown={e => { if (e.key === 'Enter') take(e.currentTarget); }} /><u>{unit}</u></span></div>;
}

export function SweepTools() {
  const w = sweep.value;
  const save = async () => {
    try { const n = await saveBytes(new TextEncoder().encode(sweepCsv(w!.head, w!.points)), `iv-${w!.head.match(/Started: (\S+)/)?.[1].replace(/[-:]/g, '').slice(0, 15) ?? 'sweep'}.csv`, { name: 'CSV', ext: 'csv' }); if (n) showToast(`Saved ${n.split(/[\\/]/).pop()}.`, 2500, { kind: 'ok' }); }
    catch (e) { showToast(`Not saved: ${(e as Error).message}`, 5000, { kind: 'error' }); }
  };
  return <button class="btn2 sm" disabled={!w?.points.length || w.state === 'on'} title={w?.points.length ? undefined : 'No points yet.'} onClick={() => void save()}><Ico n="save" />Save CSV</button>;
}

/** Axis labels of one unit, with the decimals that tell them apart. */
function tickText(i: number, all: number[]) {
  const [, u] = engParts(Math.max(...all.map(Math.abs)), 'A', 3), k = { A: 1, mA: 1e3, 'µA': 1e6, nA: 1e9 }[u] ?? 1;
  return `${(i * k).toFixed(Math.max(0, Math.min(6, Math.ceil(-Math.log10(Math.abs((all[1] ?? all[0] * 2) - all[0]) * k) - 1e-9))))} ${u}`;
}
const volt = (v: number) => eng(v, 'V', 5);
function Plot({ w, log }: { w: Sweep | null; log: boolean }) {
  const cv = useRef<HTMLCanvasElement>(null), size = useCanvasSize(cv), [hov, setHov] = useState<{ x: number; y: number } | null>(null), [tip, setTip] = useState('');
  useEffect(() => {
    if (!cv.current) return;
    const [g, W, H] = prep(cv.current), L = 70, R = 20, T = 12, B = 26, pw = W - L - R, ph = H - T - B;
    g.fillStyle = css('--scope-bg'); g.fillRect(0, 0, W, H); g.font = '500 11px Barlow, sans-serif';
    if (pw < 40 || ph < 30) return;
    const pts = (w?.points ?? []).filter(p => !log || p.i > 0), set = w?.set ?? sweepSet.value, rule = css('--rule'), muted = css('--muted');
    const x0 = Math.min(set.start, set.stop, ...pts.map(p => p.v)), x1 = Math.max(set.start, set.stop, ...pts.map(p => p.v)), xw = x1 - x0 || 1;
    let lo = Math.min(...pts.map(p => p.i)), hi = Math.max(...pts.map(p => p.i));
    if (!pts.length) { lo = log ? 1e-6 : 0; hi = set.limit; }
    if (log) { lo = 10 ** Math.floor(Math.log10(lo)); hi = 10 ** Math.ceil(Math.log10(hi) + 1e-9); if (hi <= lo) hi = lo * 10; }
    else { if (lo > 0 && lo < hi * 0.5) lo = 0; const pad = (hi - lo) * 0.05 || Math.abs(hi) * 0.05 || 1e-6; hi += pad; if (lo !== 0) lo -= pad; }
    const X = (v: number) => L + (v - x0 + xw * 0.02) / (xw * 1.04) * pw, f = (i: number) => (log ? Math.log10(i) : i), Y = (i: number) => T + ph - (f(i) - f(lo)) / (f(hi) - f(lo)) * ph;
    g.lineWidth = 1; g.strokeStyle = rule; g.fillStyle = muted; g.textBaseline = 'middle'; g.textAlign = 'right';
    const ys = log ? ticks(Math.log10(lo), Math.log10(hi), 6).filter(Number.isInteger).map(e => 10 ** e) : ticks(lo, hi, Math.max(2, Math.min(6, Math.floor(ph / 40))));
    for (const i of ys) { const y = Math.round(Y(i)) + 0.5; g.beginPath(); g.moveTo(L, y); g.lineTo(L + pw, y); g.stroke(); g.fillText(log ? eng(i, 'A', 1) : tickText(i, ys), L - 8, y); }
    g.textAlign = 'center';
    for (const v of ticks(x0, x1, Math.max(2, Math.min(10, Math.floor(pw / 80))))) { const x = Math.round(X(v)) + 0.5; g.beginPath(); g.moveTo(x, T); g.lineTo(x, T + ph); g.stroke(); g.fillText(`${v} V`, x, H - 11); }
    g.save(); g.beginPath(); g.rect(L, T, pw, ph); g.clip();
    const line = (p: Point[], c: string, dash: number[]) => {
      g.strokeStyle = g.fillStyle = css(c); g.lineWidth = 1.5; g.setLineDash(dash); g.beginPath();
      p.forEach((q, k) => (k ? g.lineTo(X(q.v), Y(q.i)) : g.moveTo(X(q.v), Y(q.i)))); g.stroke(); g.setLineDash([]);
      for (const q of p) { g.beginPath(); g.arc(X(q.v), Y(q.i), 2.5, 0, 7); if (q.held) g.stroke(); else g.fill(); }
    };
    const k = pts.findIndex(p => p.back);
    line(k < 0 ? pts : pts.slice(0, k), '--tr2', []);
    if (k >= 0) line(pts.slice(Math.max(0, k - 1)), '--tr3', [5, 4]);
    g.restore();
    let best: Point | null = null, d = 900;
    if (hov) for (const p of pts) { const e = (X(p.v) - hov.x) ** 2 + (Y(p.i) - hov.y) ** 2; if (e < d) { d = e; best = p; } }
    if (best) { g.strokeStyle = css('--text'); g.lineWidth = 1.5; g.beginPath(); g.arc(X(best.v), Y(best.i), 5, 0, 7); g.stroke(); }
    setTip(best ? `${volt(best.v)}: ${ampText(best.i, 0, 4, rangeKept.value)}` : '');
  }, [w, log, hov, size, sweepSet.value, themeId.value, fontTick.value]);
  return <div class="plot swplot" onPointerMove={e => { const r = e.currentTarget.getBoundingClientRect(); setHov({ x: e.clientX - r.left, y: e.clientY - r.top }); }} onPointerLeave={() => setHov(null)}>
    <canvas ref={cv} data-testid="sweep"></canvas>{tip && <span class="tip" style="position:absolute;right:28px;top:16px;font-weight:600">{tip}</span>}</div>;
}

export function SweepCenter() {
  const s = sweepSet.value, w = sweep.value, on = w?.state === 'on', bad = checkSweep(s, sweepLimits()), volts = bad.length ? [] : sweepVolts(s);
  const no = sweepWhy() ?? (bad.length ? bad[0] : null), pts = w?.points ?? [], back = pts.some(p => p.back);
  const body = useRef<HTMLDivElement>(null);
  useEffect(() => { if (on && body.current) body.current.scrollTop = body.current.scrollHeight; }, [pts.length]);
  return (
    <div class="seqview">
      <div class="seqmain"><div class="plotwrap">
        <div class="legend"><span class="eyebrow" style="margin-right:6px">CURRENT AGAINST VOLTAGE</span>
          <span class="lg"><i style="background:var(--tr2)"></i>{back ? 'Forth' : 'Current'}</span>
          {back && <span class="lg"><i style="height:0;border-top:2px dashed var(--tr3)"></i>Back</span>}
          <span class="lright"><button class={`chip ${logI.value ? 'on' : ''}`} aria-pressed={logI.value} onClick={() => (logI.value = !logI.value)}>Log I</button></span></div>
        <Plot w={w} log={logI.value} />
        <div class="seqtable" ref={body}>
          <table class="meas"><tbody><tr><th>Point</th><th>Set</th><th>Voltage</th><th>Current</th><th>Lowest</th><th>Highest</th><th>Lost</th><th></th></tr>
            {pts.map((p, k) => <tr key={k}><td>{k + 1}</td><td class="mut">{p.set.toFixed(3)} V</td><td>{volt(p.v)}</td><td>{ampText(p.i, 0, 4, rangeKept.value)}</td><td>{ampText(p.lo, 0, 4, rangeKept.value)}</td><td>{ampText(p.hi, 0, 4, rangeKept.value)}</td><td class={p.lost ? 'warn' : 'mut'}>{p.lost}</td><td class="mut">{p.held ? 'At limit' : p.back ? 'Back' : ''}</td></tr>)}
          </tbody></table>
          {!pts.length && <div class="mut" style="padding:10px 0;font-size:12px">{on ? 'Measuring.' : 'No points yet.'}</div>}
        </div>
      </div></div>
      <div class="seqside">
        <div class="panel"><h2>I/V sweep</h2>
          <Num label="Start" v={s.start} unit="V" set={v => setSweep({ start: v })} dis={on} />
          <Num label="Stop" v={s.stop} unit="V" set={v => setSweep({ stop: v })} dis={on} />
          <Num label="Step" v={s.step} unit="mV" k={1e3} set={v => setSweep({ step: Math.abs(v) })} dis={on} />
          <Num label="Time per step" v={s.dwell} unit="ms" k={1e3} set={v => setSweep({ dwell: v })} dis={on} />
          <Num label="Current limit" v={s.limit} unit="mA" k={1e3} set={v => setSweep({ limit: v })} dis={on} />
          <div class="frow"><span>And back</span><button class={`tog ${s.both ? 'on' : ''}`} aria-label="And back" aria-pressed={s.both} disabled={on} onClick={() => setSweep({ both: !s.both })}></button></div>
        </div>
        <div class="panel"><h2>Run</h2>
          <div class="kv"><span>Points</span><b>{volts.length || '-'}</b><span>Run time</span><b>{volts.length ? span(volts.length * s.dwell) : '-'}</b><span>Measured</span><b>50 to 90 % of each step</b><span>At the end</span><b>Output off</b></div>
          {bad.length > 0 && !on && <div class="seqres" role="status">{bad.map(b => <div key={b} class="bad">{b}</div>)}</div>}
          <div style="margin-top:14px">{on ? <button class="btn2 pri" onClick={() => void stopSweep()}>Stop, output off</button>
            : <button class="btn2 pri" disabled={!!no} title={no ?? undefined} onClick={() => void startSweep()}><Ico n="play" />Start sweep</button>}</div>
          <div class={`mut ${w?.note ? 'warn' : ''}`} role="status" style="margin-top:8px;font-size:12px">{on ? `Point ${pts.length} of ${w!.volts.length}` : w?.note || (no && !bad.length ? no : faultLive.value ? '' : 'Start turns the output on.')}</div>
        </div>
      </div>
    </div>
  );
}
