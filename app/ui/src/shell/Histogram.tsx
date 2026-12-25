// Histogram dock tab, from the approved mockup 02 (review): current on a log axis in decades, samples per bin on a log
// axis, bars coloured by the current range. Owner rule: raw samples first. Every bin counts raw samples, never block
// means: live from the raw stream bytes kept for the last RAW_KEEP seconds, a capture from its rows when they are every
// sample or from its .pacap file. Zero and negative samples cannot sit on a log axis: they are counted and shown in red
// beside the plot, never dropped silently. Gap rows are not samples and are not counted.
import { signal } from '@preact/signals';
import { useEffect, useRef, useState } from 'preact/hooks';
import { fromRaw, empty, add, PER_DEC, LO_DEC, NB, type Hist } from '@/engine/hist';
import { coreHist } from '@/engine/live/client';
import { nowS, SPS, RAW_KEEP, RAW_HOLD } from '@/state/stream';
import type { Tab } from '@/state/capture';
import { themeId } from '@/state/ui';
import { css, prep, fontTick, useCanvasSize } from './plot';
import { span } from './format';
import { drawAbove } from './AbovePlot';

/** Histogram over the shown part or between the cursors. */
export const histOf = signal<'shown' | 'ab'>('shown');
export const histByRange = signal(true);
/** Sample counts, or the share of time above a current. */
export const histView = signal<'count' | 'above'>('count');

/** Live: the raw stream bytes held for the window (the last RAW_KEEP seconds at most). */
export async function liveHist(t0: number, t1: number): Promise<Hist> {
  const now = nowS(), from = Math.max(t0, now - RAW_HOLD, Math.min(now, t1) - RAW_KEEP);
  if (t1 <= from) return empty(`Raw samples are kept for the last ${RAW_HOLD} s only.`, t0, t1);
  const h = await coreHist(from, t1);
  if (!h) return empty('No raw samples yet.', t0, t1);
  if (from > t0 + 1e-9) h.note = `Counted: the last ${(Math.min(now, t1) - from).toFixed(0)} s.`;
  return h;
}

/** A capture: its rows when they are every sample, else its .pacap file read again. */
export async function capHist(tab: Tab, t0: number, t1: number): Promise<Hist> {
  const c = tab.cap;
  if (c.rate >= SPS) {
    const h = empty(null, t0, t1);
    for (let i = c.find(t0); i < c.n && c.t[i] <= t1; i++) {
      if (c.gaps[i]) continue;
      add(h, c.amin[i], c.range[i]);
      if (c.amax[i] !== c.amin[i]) add(h, c.amax[i], c.range[i]);
    }
    return h;
  }
  if (c.source) { const h = await fromRaw([c.source], t0 - c.shift, t1 - c.shift, null, true); h.t0 += c.shift; h.t1 += c.shift; return h; }
  if (c.means) return empty('This recording holds means, no raw samples.', t0, t1);
  return empty('This tab holds blocks, not raw samples. Open its .pacap file.', t0, t1);
}

const RANGE_NAMES = ['LOW', 'MID', 'HIGH', 'No range'];
const sumAt = (h: Hist, a: number, b: number) => { const r = [0, 0, 0, 0]; for (let k = 0; k < 4; k++) for (let i = a; i < b; i++) r[k] += h.n[k][i]; return r; };
const amps = (v: number) => {
  const P: [number, string][] = [[1, 'A'], [1e-3, 'mA'], [1e-6, 'µA'], [1e-9, 'nA'], [1e-12, 'pA']];
  const [m, u] = P.find(([m]) => v >= m * 0.9995) ?? P[P.length - 1];
  return `${+(v / m).toPrecision(3)} ${u}`;
};

interface Geo { x0: number; pw: number; d0: number; d1: number; per: number; bins: { a: number; b: number; r: number[]; tot: number }[] }

/** Bars: fine bins merged so a bar is about 6 px, x from the lowest to the highest decade that holds samples. */
function draw(cv: HTMLCanvasElement, h: Hist | null, byRange: boolean, hover: number | null): { geo: Geo | null; tip: string | null } {
  const [g, W, H] = prep(cv);
  const L = 96, R = 22, T = 8, B = 26;
  g.fillStyle = css('--scope-bg'); g.fillRect(0, 0, W, H);
  const rule = css('--rule'), muted = css('--muted');
  g.font = '500 10px Barlow, sans-serif'; g.textBaseline = 'middle';
  const pw = W - L - R, ph = H - T - B;
  g.strokeStyle = rule; g.lineWidth = 1; g.strokeRect(L + 0.5, T + 0.5, pw - 1, ph - 1);
  g.fillStyle = muted; g.textAlign = 'right'; g.fillText('Samples', L - 10, T + 8); g.fillText('log', L - 10, T + 22);
  if (!h || h.total - h.zeroOrBelow <= 0 || pw < 40 || ph < 20) return { geo: null, tip: null };
  let lo = NB, hi = -1;
  for (let k = 0; k < 4; k++) for (let i = 0; i < NB; i++) if (h.n[k][i]) { if (i < lo) lo = i; if (i > hi) hi = i; }
  const d0 = Math.floor(lo / PER_DEC), d1 = Math.max(d0 + 1, Math.ceil((hi + 1) / PER_DEC));
  const decPx = pw / (d1 - d0);
  const per = [1, 2, 4, 5, 10, 20, 25, 50, 100].find(p => decPx * p / PER_DEC >= 6) ?? 100;
  const bins: Geo['bins'] = [];
  let top = 1;
  for (let a = d0 * PER_DEC; a < d1 * PER_DEC; a += per) {
    const r = sumAt(h, a, a + per), tot = r[0] + r[1] + r[2] + r[3];
    bins.push({ a, b: a + per, r, tot }); if (tot > top) top = tot;
  }
  const xOf = (fine: number) => L + (fine / PER_DEC - d0) * decPx;
  const yOf = (n: number) => T + ph - Math.log10(1 + n) / Math.log10(1 + top) * (ph - 6);
  // decade lines and labels
  g.textAlign = 'center';
  for (let d = d0; d <= d1; d++) {
    const x = Math.round(xOf(d * PER_DEC)) + 0.5;
    if (d > d0 && d < d1) { g.strokeStyle = rule; g.beginPath(); g.moveTo(x, T); g.lineTo(x, T + ph); g.stroke(); }
    g.fillStyle = muted; g.fillText(amps(Math.pow(10, d + LO_DEC)), Math.min(Math.max(x, L + 16), L + pw - 16), H - B / 2);
  }
  const shade = [css('--faint'), css('--muted'), css('--text'), css('--muted')];
  const one = css('--tr2');
  const gap = per * decPx / PER_DEC > 4 ? 1 : 0;
  for (const bn of bins) {
    if (!bn.tot) continue;
    const xa = Math.round(xOf(bn.a)), xb = Math.round(xOf(bn.b)) - gap, y = Math.round(yOf(bn.tot));
    let k = 0; for (let j = 1; j < 4; j++) if (bn.r[j] > bn.r[k]) k = j;
    g.fillStyle = byRange ? shade[k] : one;
    g.fillRect(xa, y, Math.max(1, xb - xa), T + ph - y);
  }
  let tip: string | null = null;
  if (hover != null && hover >= L && hover < L + pw) {
    const bn = bins.find(b => hover >= xOf(b.a) && hover < xOf(b.b));
    if (bn) {
      const x = Math.round(xOf(bn.a));
      g.strokeStyle = muted; g.setLineDash([3, 3]); g.beginPath(); g.moveTo(x + 0.5, T); g.lineTo(x + 0.5, T + ph); g.stroke(); g.setLineDash([]);
      const v0 = Math.pow(10, bn.a / PER_DEC + LO_DEC), v1 = Math.pow(10, bn.b / PER_DEC + LO_DEC);
      const parts = bn.r.map((n, k) => (n ? `${RANGE_NAMES[k]} ${n.toLocaleString('en')}` : '')).filter(Boolean).join(', ');
      tip = `${amps(v0)} to ${amps(v1)}: ${bn.tot.toLocaleString('en')} samples${parts ? ` (${parts})` : ''}`;
    }
  }
  return { geo: { x0: L, pw, d0, d1, per, bins }, tip };
}

/** The dock tab's controls, right of the tabs (mockup: Of Whole record / A to B, Colour by range). */
export function histRight(hasAB: boolean) {
  const up = histView.value === 'above';
  return <>
    <div class="seg sm" style="margin-right:10px" role="group" aria-label="View">
      <button class={up ? '' : 'on'} aria-pressed={!up} onClick={() => (histView.value = 'count')}>Samples</button>
      <button class={up ? 'on' : ''} aria-pressed={up} onClick={() => (histView.value = 'above')}>Time above</button></div>
    <span class="lab">Of</span><div class="seg sm">
      <button class={histOf.value === 'shown' ? 'on' : ''} onClick={() => (histOf.value = 'shown')}>Shown</button>
      <button class={histOf.value === 'ab' ? 'on' : ''} disabled={!hasAB} title={hasAB ? undefined : 'Set cursors A and B first.'} onClick={() => (histOf.value = 'ab')}>A to B</button></div>
    {!up && <span class={`chip ${histByRange.value ? 'on' : ''}`} style="margin-left:6px" role="checkbox" aria-checked={histByRange.value} tabIndex={0}
      onClick={() => (histByRange.value = !histByRange.value)} onKeyDown={e => { if (e.key === ' ') { e.preventDefault(); histByRange.value = !histByRange.value; } }}>Colour by range</span>}
  </>;
}

/** The histogram panel. `span` gives the time span to count now (null: nothing to count); `liveRun` true while the
 *  live view follows now, so it is counted again each second. */
export function HistogramPanel({ span: getSpan, tab, liveRun }: { span: () => [number, number] | null; tab: Tab | null; liveRun: boolean }) {
  const cv = useRef<HTMLCanvasElement>(null);
  const size = useCanvasSize(cv);
  const [h, setH] = useState<Hist | null>(null);
  const [hov, setHov] = useState<number | null>(null);
  const [tip, setTip] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);
  const want = getSpan();
  const key = want ? `${tab?.id ?? 0}|${want[0].toFixed(6)}|${want[1].toFixed(6)}` : '';
  useEffect(() => {
    let alive = true, timer = 0;
    const run = async () => {
      const s = getSpan();
      if (!s) { setH(null); return; }
      const t = performance.now();
      setBusy(true);
      try {
        const r = tab ? await capHist(tab, s[0], s[1]) : await liveHist(s[0], s[1]);
        if (alive) setH(r);
      } catch (e) { if (alive) setH(empty(`Histogram failed: ${(e as Error).message}`)); }
      if (alive) setBusy(false);
      // Live: again each second, or slower when counting takes long (a 30 s window is 12 million samples).
      if (alive && liveRun && !tab) timer = window.setTimeout(run, Math.max(1000, (performance.now() - t) * 5));
    };
    void run();
    return () => { alive = false; clearTimeout(timer); };
  }, [liveRun ? 'run' : key, tab, liveRun]);
  useEffect(() => {
    if (!cv.current) return;
    setTip(histView.value === 'above' ? drawAbove(cv.current, h, hov, amps) : draw(cv.current, h, histByRange.value, hov).tip);
  }, [h, size, hov, histView.value, histByRange.value, themeId.value, fontTick.value]);
  const valid = h ? h.total - h.zeroOrBelow : 0;
  return (
    <div style="flex:1;display:flex;flex-direction:column;min-width:0">
      <div class="histinfo">
        <span>{h ? `${h.total.toLocaleString('en')} raw samples` : busy ? 'Counting' : '-'}</span>
        {h && h.total > 0 && <span>{span(Math.max(0, h.t1 - h.t0))}</span>}
        {h && h.zeroOrBelow > 0 && <span style="color:var(--danger)" title="A log axis cannot show them.">{h.zeroOrBelow.toLocaleString('en')} at zero or below</span>}
        {h?.note && <span style="color:var(--warn)">{h.note}</span>}
        {h && !h.note && h.total > 0 && valid === 0 && <span>No sample above zero.</span>}
        {tip && <span class="histtip">{tip}</span>}
      </div>
      <div class="plot" style="flex:1" onPointerMove={e => { const r = (e.currentTarget as HTMLElement).getBoundingClientRect(); setHov(e.clientX - r.left); }} onPointerLeave={() => setHov(null)}>
        <canvas ref={cv} data-testid="hist"></canvas>
      </div>
    </div>
  );
}
