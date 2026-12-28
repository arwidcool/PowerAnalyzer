// Repeat start-up: its tab. Settings, every run drawn over the others, the figures and the list of runs.
import { signal } from '@preact/signals';
import { useEffect, useRef, useState } from 'preact/hooks';
import { saveBytes } from '@/link/desktop';
import { activeTab } from '@/state/capture';
import { themeId, showToast } from '@/state/ui';
import { settingsPage } from '@/state/view';
import { has, unit } from '@/state/unit';
import { bootBusy } from '@/state/bootflag';
import { boot, bootSet, setBoot, bootWhy, startBoot, stopBoot, openRun, noOpen, csvText, type Boot, type Run } from '@/state/bootruns';
import { FIGURES, ranks, stat } from '@/state/bootmath';
import { ticks } from '@/state/sweepmath';
import { ConfirmBox, confirmBox } from './ConfirmBox';
import { eng, numIn, span } from './format';
import { css, fontTick, prep, useCanvasSize } from './plot';
import { Ico } from './icons';
import '@/styles/bootruns.css';

export const BOOT_TAB = -2;
const bootOpen = signal(false), logI = signal(true);
export function openBoot() { bootOpen.value = true; activeTab.value = BOOT_TAB; }
/** Closing the tab stops the test. The results stay. */
function closeBoot() { stopBoot(); bootOpen.value = false; if (activeTab.value === BOOT_TAB) activeTab.value = 0; }

export function BootDocTab() {
  if (!bootOpen.value) return null;
  return <span class={`doctab boot ${activeTab.value === BOOT_TAB ? 'on' : ''}`} onClick={() => (activeTab.value = BOOT_TAB)}>
    {bootBusy.value && <i class="livedot"></i>}Repeat start-up<span class="x" onClick={e => { e.stopPropagation(); closeBoot(); }}>×</span></span>;
}

const volts = (v: number) => `${+v.toFixed(3)} V`;
function ask() {
  const s = bootSet.peek(), v = unit.peek().setV;
  if (v === null || !(v >= 0.1)) { showToast('Set a voltage first.', 4000, { kind: 'error' }); return; }
  confirmBox.value = { title: 'Repeat start-up', act: 'Start',
    text: `${unit.peek().output ? 'Switch the output off, then on' : 'Switch the output on'} ${s.runs} times at ${volts(v)}?`, run: async () => { void startBoot(); } };
}

function Num({ label, v, unit: u, set, dis }: { label: string; v: number; unit: string; set: (v: number) => void; dis: boolean }) {
  const txt = String(+v.toPrecision(9)), [bad, setBad] = useState(false);
  const take = (el: HTMLInputElement) => { const x = numIn(el.value, u); if (isFinite(x)) { setBad(false); set(+x.toPrecision(9)); el.value = String(+x.toPrecision(9)); } else setBad(true); };
  return <label class="bfield"><span>{label}</span><span class={`fld ${bad ? 'bad' : ''}`}><input aria-label={label} key={txt} disabled={dis} defaultValue={txt} onBlur={e => take(e.currentTarget)} onKeyDown={e => { if (e.key === 'Enter') take(e.currentTarget); }} />{u && <u>{u}</u>}</span></label>;
}

/** Every run over the others: a line from the lowest to the highest current of each step. The median run strong, the
 *  one that differs most dashed. */
function Plot({ w, log }: { w: Boot | null; log: boolean }) {
  const cv = useRef<HTMLCanvasElement>(null), size = useCanvasSize(cv);
  useEffect(() => {
    if (!cv.current) return;
    const [g, W, H] = prep(cv.current), L = 70, R = 16, T = 10, B = 24, pw = W - L - R, ph = H - T - B;
    g.fillStyle = css('--scope-bg'); g.fillRect(0, 0, W, H); g.font = '500 11px Barlow, sans-serif';
    if (pw < 40 || ph < 30) return;
    const runs = w?.runs ?? [], on = w?.set.on ?? bootSet.value.on, rule = css('--rule'), muted = css('--muted');
    let lo = Infinity, hi = -Infinity;
    for (const r of runs) for (let b = 0; b < r.curve.mn.length; b++) { const a = r.curve.mn[b], z = r.curve.mx[b]; if (a < lo && (!log || a > 0)) lo = a; if (z > hi) hi = z; }
    if (!(hi > -Infinity)) { lo = log ? 1e-6 : 0; hi = 0.1; }
    if (log) { lo = 10 ** Math.floor(Math.log10(isFinite(lo) ? Math.max(lo, 1e-7) : 1e-7)); hi = 10 ** Math.ceil(Math.log10(Math.max(hi, lo * 10))); }
    else { lo = Math.min(0, lo); hi += (hi - lo) * 0.05 || 1e-6; }
    const f = (i: number) => (log ? Math.log10(Math.max(i, lo)) : i), Y = (i: number) => T + ph - (f(i) - f(lo)) / (f(hi) - f(lo)) * ph, X = (t: number) => L + t / on * pw;
    g.lineWidth = 1; g.strokeStyle = rule; g.fillStyle = muted; g.textBaseline = 'middle'; g.textAlign = 'right';
    const ys = log ? ticks(Math.log10(lo), Math.log10(hi), 7).filter(Number.isInteger).map(e => 10 ** e) : ticks(lo, hi, Math.max(2, Math.min(6, Math.floor(ph / 40))));
    for (const i of ys) { const y = Math.round(Y(i)) + 0.5; g.beginPath(); g.moveTo(L, y); g.lineTo(L + pw, y); g.stroke(); g.fillText(eng(i, 'A', 3), L - 8, y); }
    g.textAlign = 'center';
    const k = on < 1 ? 1e3 : 1, xs = ticks(0, on * k, Math.max(2, Math.min(10, Math.floor(pw / 90))));
    xs.forEach((t, n) => { const x = Math.round(X(t / k)) + 0.5; g.beginPath(); g.moveTo(x, T); g.lineTo(x, T + ph); g.stroke(); g.textAlign = n === 0 && t === 0 ? 'left' : x > L + pw - 20 ? 'right' : 'center'; g.fillText(`${t} ${k === 1 ? 's' : 'ms'}`, x, H - 10); });
    if (!runs.length) return;
    g.save(); g.beginPath(); g.rect(L, T, pw, ph); g.clip();
    const { median: md, odd } = ranks(runs), cols = Math.ceil(pw), lows = new Float64Array(cols), highs = new Float64Array(cols);
    const draw = (r: Run, c: string, alpha: number, width: number, dash: number[]) => {
      const m = r.curve.mn.length;
      lows.fill(Infinity); highs.fill(-Infinity);
      for (let b = 0; b < m; b++) { const a = Math.floor(b * cols / m), z = Math.max(a + 1, Math.floor((b + 1) * cols / m)); for (let x = a; x < z; x++) { if (r.curve.mn[b] < lows[x]) lows[x] = r.curve.mn[b]; if (r.curve.mx[b] > highs[x]) highs[x] = r.curve.mx[b]; } }
      g.strokeStyle = css(c); g.globalAlpha = alpha; g.lineWidth = 1; g.beginPath();
      for (let x = 0; x < cols; x++) if (highs[x] > -Infinity) { const t = Y(highs[x]), u = Y(lows[x]); g.moveTo(L + x + 0.5, t); g.lineTo(L + x + 0.5, Math.max(u, t + 1)); }
      g.stroke();
      if (width) {
        g.globalAlpha = 1; g.lineWidth = width; g.setLineDash(dash); g.beginPath();
        let pen = false;
        for (let b = 0; b < m; b++) { const v = r.curve.mean[b]; if (!isFinite(v)) { pen = false; continue; } const x = L + (b + 0.5) / m * pw; if (pen) g.lineTo(x, Y(v)); else g.moveTo(x, Y(v)); pen = true; }
        g.stroke(); g.setLineDash([]);
      }
      g.globalAlpha = 1;
    };
    runs.forEach((r, n) => { if (n !== md && n !== odd) draw(r, '--tr2', 0.3, 0, []); });
    if (md !== null) draw(runs[md], '--tr2', 0.6, 2, []);
    if (odd !== null) draw(runs[odd], '--accent', 0.6, 1.8, [6, 4]);
    g.restore();
  }, [w, log, size, bootSet.value.on, themeId.value, fontTick.value]);
  return <div class="plot bootplot"><canvas ref={cv} data-testid="bootplot"></canvas></div>;
}

const cell = (v: number | null, u: string) => (v === null || !isFinite(v) ? '-' : u === 's' ? span(v) : eng(v, u, 4));

export function BootCenter() {
  const s = bootSet.value, w = boot.value, on = bootBusy.value, no = on ? null : bootWhy(), runs = w?.runs ?? [];
  const { median: md, odd } = ranks(runs), kept = runs.filter(r => r.raw).length;
  const v = on ? w!.setV : unit.value.setV;
  const save = async () => {
    try { const n = await saveBytes(new TextEncoder().encode(csvText()), 'start-up.csv', { name: 'CSV', ext: 'csv' }); if (n) showToast(`Saved ${n.split(/[\\/]/).pop()}.`, 2500, { kind: 'ok' }); }
    catch (e) { showToast(`Not saved: ${(e as Error).message}`, 5000, { kind: 'error' }); }
  };
  const status = on ? `Run ${w!.at + 1} of ${w!.set.runs}${w!.part === 'off' ? ', off' : ''}` : w ? (w.note ? `${w.note} ${runs.length} of ${w.set.runs} runs kept.` : `${runs.length} runs done`) : no ?? '';
  return (
    <div class="bootview">
      {!settingsPage.value && <ConfirmBox />}
      <div class="bootbar">
        <Num label="Runs" v={s.runs} unit="" set={x => setBoot({ runs: Math.round(x) })} dis={on} />
        <Num label="On time" v={s.on} unit="s" set={x => setBoot({ on: x })} dis={on} />
        <Num label="Off time" v={s.off} unit="s" set={x => setBoot({ off: x })} dis={on} />
        {has('RELAY') && <label class="bfield"><span>Discharge between runs</span><button class={`tog ${s.discharge ? 'on' : ''}`} aria-label="Discharge between runs" aria-pressed={s.discharge} disabled={on} onClick={() => setBoot({ discharge: !s.discharge })}></button></label>}
        <label class="bfield"><span>Voltage</span><b>{v === null ? '-' : volts(v)}</b></label>
        {on ? <button class="btn2 pri" onClick={() => stopBoot()}>Stop, output off</button>
          : <button class="btn2 pri" disabled={!!no} title={no ?? undefined} onClick={ask}><Ico n="play" />Start</button>}
        <span class={`bstatus ${w?.state === 'stopped' && !on ? 'warn' : ''}`} role="status">{status}</span>
      </div>
      <div class="legend"><span class="eyebrow" style="margin-right:6px">CURRENT FROM SWITCH-ON</span>
        {runs.length > 0 && <span class="lg"><i style="background:var(--tr2);opacity:.45"></i>All runs</span>}
        {md !== null && <span class="lg"><i style="background:var(--tr2)"></i>Median, run {md + 1}</span>}
        {odd !== null && <span class="lg"><i style="height:0;border-top:2px dashed var(--accent)"></i>Differs most, run {odd + 1}</span>}
        <span class="lright"><button class={`chip ${logI.value ? 'on' : ''}`} aria-pressed={logI.value} onClick={() => (logI.value = !logI.value)}>Log I</button></span></div>
      <Plot w={w} log={logI.value} />
      <div class="boottables">
        <div class="bootfig">
          <table class="meas"><tbody><tr><th></th><th>Mean</th><th>Lowest</th><th>Highest</th><th title="Standard deviation">Spread</th></tr>
            {FIGURES.map(([k, name, u]) => { const t = stat(runs.map(r => r[k])); return <tr key={k}><td>{name}</td><td>{cell(t?.mean ?? null, u)}</td><td>{cell(t?.min ?? null, u)}</td><td>{cell(t?.max ?? null, u)}</td><td>{cell(t && t.n > 1 ? t.sd : null, u)}</td></tr>; })}
          </tbody></table>
          <div class="bootfoot"><button class="btn2 sm" disabled={!runs.length || on} onClick={() => void save()}><Ico n="save" />Export CSV</button>
            {runs.length > 0 && kept < runs.length && <span class="mut">Raw samples kept for {kept} of {runs.length} runs.</span>}</div>
        </div>
        <div class="bootruns">
          <table class="meas"><tbody><tr><th>Run</th><th>Peak</th><th>Charge</th><th>Settled after</th><th>Energy</th><th></th></tr>
            {runs.map((r, k) => { const not = noOpen(r); return <tr key={k} class={`${k === odd ? 'odd' : ''} ${not ? 'noraw' : ''}`} title={not ?? 'Open as a recording'} onClick={() => void openRun(k).catch(e => showToast(`Not opened: ${(e as Error).message}`, 5000, { kind: 'error' }))}>
              <td><button class="runlink" disabled={!!not}>{k + 1}</button></td><td>{cell(r.peak, 'A')}</td><td>{cell(r.charge, 'C')}</td><td>{cell(r.settle, 's')}</td><td>{cell(r.energy, 'J')}</td>
              <td class="mut">{[k === md ? 'Median' : k === odd ? 'Differs most' : '', r.missing > 1e-3 ? `${span(r.missing)} not read` : ''].filter(Boolean).join(', ')}</td></tr>; })}
          </tbody></table>
          {!runs.length && <div class="mut" style="padding:10px 0;font-size:12px">{on ? 'Measuring.' : 'No runs yet.'}</div>}
        </div>
      </div>
    </div>
  );
}
