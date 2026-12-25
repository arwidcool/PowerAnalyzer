// Sequence steps from data: a CSV of time and voltage, or a recording's voltage. The steps, the data and the largest
// difference between them are shown before they are used. The sums run in seqfit.worker.ts.
import { signal } from '@preact/signals';
import { useEffect, useRef } from 'preact/hooks';
import FitWorker from '@/state/seqfit.worker.ts?worker&inline';
import type { FitJob, FitOut } from '@/state/seqfit.worker';
import { columnVolts, voltAt, type Fit } from '@/state/seqfit';
import { type Step } from '@/state/seqmath';
import { tabs, type Tab } from '@/state/capture';
import { mainSel } from '@/state/sel';
import { themeId } from '@/state/ui';
import { V_MAX } from '@/state/unit';
import { Dialog } from './Modal';
import { css, fontTick, useCanvasSize } from './plot';
import { eng, span } from './format';

interface File1 { name: string; text: string }
interface Src { file: File1 | null; name: string; span: [number, number] | null }
const open = signal<Src | null>(null);
const held = signal(false);
const got = signal<{ fit: Fit; draw: { mn: Float64Array; mx: Float64Array } } | null>(null);
const bad = signal<string | null>(null);
let worker: Worker | null = null, job = 0;

/** The recording the steps would come from: the selected one, else the newest tab. */
export const seqSource = (): Tab | undefined => tabs.value.find(t => t.id === mainSel.value?.tab) ?? tabs.value[tabs.value.length - 1];

/** Opens the window on a file, or on the recording. */
export function openSeqData(file: File1 | null) {
  const t = file ? undefined : seqSource();
  if (!file && !t) return;
  const s = t && mainSel.peek()?.tab === t.id ? mainSel.peek()! : null;
  open.value = { file, name: file?.name ?? t!.cap.name, span: file ? null : s ? [s.t0, s.t1] : [t!.cap.t0, t!.cap.t1] };
}
function close() { worker?.terminate(); worker = null; open.value = null; got.value = null; bad.value = null; }

async function run(src: Src, limit: number, tab: Tab | undefined) {
  worker?.terminate();
  got.value = null; bad.value = null;
  const n = ++job, w = worker = new FitWorker({ name: 'poweranalyzer-seqfit' });
  w.onmessage = (e: MessageEvent<FitOut>) => { const o = e.data; if (o.n !== job) return; if ('error' in o) bad.value = o.error; else got.value = { fit: o.fit, draw: o.draw }; };
  w.onerror = e => { if (n === job) bad.value = e.message || 'The worker stopped.'; };
  let m: FitJob;
  if (src.file) m = { n, limit, text: src.file.text, held: held.peek(), maxV: V_MAX };
  else {
    const c = tab!.cap, [a, b] = src.span!, rows = c.find(b) - c.find(a), cols = Math.max(1, Math.min(4096, rows)), dt = (b - a) / cols;
    // In parts, so the screen goes on.
    const v = { mn: new Float64Array(cols), mx: new Float64Array(cols) };
    for (let k = 0; k < cols; k += 1024) {
      const e = Math.min(cols, k + 1024), p = c.cols(a + k * dt, e === cols ? b : a + e * dt, e - k).volts;
      v.mn.set(p.mn, k); v.mx.set(p.mx, k);
      if (e < cols) await new Promise(r => setTimeout(r, 0));
      if (n !== job) return;
    }
    // A jump is placed at the row where the voltage passes its middle.
    const cross = (k: number, mid: number) => {
      const i0 = c.find(a + k * dt), i1 = Math.min(c.n, c.find(a + (k + 1) * dt) + 1), up = v.mx[k + 1] > mid;
      for (let i = i0; i < i1; i++) if (c.gaps[i] !== 1 && c.gaps[i] !== 2 && (c.v[i] > mid) === up) return Math.min((k + 1) * dt, Math.max(k * dt, c.t[i] - a));
      return (k + 1) * dt;
    };
    m = { n, limit, volts: columnVolts(v.mn, v.mx, b - a, cross) };
  }
  w.postMessage(m);
}

function Draw() {
  const cv = useRef<HTMLCanvasElement>(null), size = useCanvasSize(cv), g0 = got.value;
  useEffect(() => {
    const c = cv.current; if (!c) return;
    c.width = Math.round(size.w * size.k); c.height = Math.round(size.h * size.k);
    const g = c.getContext('2d')!, W = c.width, H = c.height, k = size.k;
    g.clearRect(0, 0, W, H);
    if (!g0) return;
    const { fit, draw } = g0, n = draw.mn.length, L = 64 * k, R = 14 * k, T = 10 * k, B = 22 * k;
    let lo = Infinity, hi = -Infinity;
    for (let i = 0; i < n; i++) if (draw.mn[i] <= draw.mx[i]) { lo = Math.min(lo, draw.mn[i]); hi = Math.max(hi, draw.mx[i]); }
    for (const s of fit.steps) { lo = Math.min(lo, s.v); hi = Math.max(hi, s.v); }
    const pad = Math.max(0.005, (hi - lo) * 0.08); lo -= pad; hi += pad;
    const x = (t: number) => L + t / fit.seconds * (W - L - R), y = (v: number) => H - B - (v - lo) / (hi - lo) * (H - T - B);
    g.font = `${11 * k}px Barlow, sans-serif`; g.strokeStyle = css('--rule'); g.fillStyle = css('--muted'); g.lineWidth = 1;
    for (let i = 0; i <= 4; i++) {
      const v = lo + (hi - lo) * i / 4, t = fit.seconds * i / 4;
      g.beginPath(); g.moveTo(L, y(v)); g.lineTo(W - R, y(v)); g.stroke();
      g.textAlign = 'right'; g.fillText(`${v.toFixed(3)} V`, L - 8 * k, y(v) + 4 * k);
      g.textAlign = i === 4 ? 'right' : i ? 'center' : 'left'; g.fillText(i ? span(t) : '0 s', x(t), H - 6 * k);
    }
    g.fillStyle = css('--faint');
    for (let i = 0; i < n; i++) if (draw.mn[i] <= draw.mx[i]) { const a = y(draw.mx[i]), b = y(draw.mn[i]); g.fillRect(x(i / n * fit.seconds), a - 2 * k, (W - L - R) / n + 0.5, b - a + 4 * k); }
    g.strokeStyle = css('--tr1'); g.lineWidth = 1.5 * k; g.beginPath();
    let t = 0, prev = fit.steps[0].v;
    g.moveTo(x(0), y(prev));
    for (const s of fit.steps) { if (s.shape === 'Ramp') g.lineTo(x(t + s.ramp), y(s.v)); else { g.lineTo(x(t), y(prev)); g.lineTo(x(t), y(s.v)); } t += s.ramp + s.hold; g.lineTo(x(t), y(s.v)); prev = s.v; }
    g.stroke();
    // where the difference is largest
    if (fit.err > 0) { g.strokeStyle = css('--danger'); g.beginPath(); g.arc(x(fit.at), y(voltAt(fit.steps, Math.min(fit.at, fit.seconds * 0.999999))), 6 * k, 0, 7); g.stroke(); }
  }, [size, g0, fontTick.value, themeId.value]);
  return <div class="plot seqdraw"><canvas ref={cv}></canvas></div>;
}

export function SeqData({ take, limit }: { take: (s: Step[], from: string) => void; limit: number }) {
  const s = open.value, h = held.value;
  useEffect(() => { if (s) run(s, limit, s.file ? undefined : seqSource()); }, [s, h]);
  useEffect(() => {
    if (!s) return;
    const key = (e: KeyboardEvent) => { if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); close(); } };
    addEventListener('keydown', key, true); return () => removeEventListener('keydown', key, true);
  }, [s]);
  useEffect(() => close, []);
  if (!s) return null;
  const r = got.value?.fit;
  return (
    <Dialog title="Steps from data" sub={<span class="mut seqfrom">{s.name}</span>} width={720} onClose={close}
      foot={<><span class="fl">Current limit {eng(limit, 'A', 3)} for every step</span><button class="btn2" onClick={close}>Cancel</button>
        <button class="btn2 pri" disabled={!r} onClick={() => { const f = got.peek()!.fit; close(); take(f.steps, s.name); }}>Use steps</button></>}>
      <div class="dlg-b seqdata">
        <div class="legend"><span class="lg"><i style="background:var(--faint)"></i>Data</span><span class="lg"><i style="background:var(--tr1)"></i>Steps</span>
          {s.file && <span class="lright"><span class="lab">Between points</span><div class="seg sm">{([[false, 'Ramp'], [true, 'Hold']] as [boolean, string][]).map(([v, n]) => <button key={n} class={h === v ? 'on' : ''} aria-pressed={h === v} onClick={() => (held.value = v)}>{n}</button>)}</div></span>}</div>
        <Draw />
        {bad.value ? <div class="seqres" role="alert"><div class="bad">{bad.value}</div></div> : !r ? <div class="mut" role="status">Working.</div> :
          <div class="kv" role="status"><span>Steps</span><b>{r.steps.length} of 256</b><span>Run time</span><b>{span(r.seconds)}</b>
            <span>Largest error</span><b>{r.err ? `${eng(r.err, 'V', 3)} at ${span(r.at)}` : 'None'}</b>
            {r.edges > 0 && <><span>Jumps</span><b title="Their time is right to one row of the recording. Not counted in the error.">{r.edges}</b></>}
            {r.lost > 0 && <><span>No voltage</span><b class="err">{span(r.lost)}, held</b></>}</div>}
      </div>
    </Dialog>
  );
}
