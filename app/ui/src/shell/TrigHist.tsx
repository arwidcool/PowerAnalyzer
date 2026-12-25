// Dock tab Captures: every capture of the trigger with its figures, stepped through and laid over each other.
import { useEffect, useRef, useState } from 'preact/hooks';
import { clearHits, dropped, followHits, hits, keepN, picked, pickHit, setKeep, stepHit } from '@/state/trighist';
import { KEEPS, overlayAxes, spread, type Hit } from '@/state/trigmath';
import { trigTab } from '@/state/trigger';
import { copyText } from '@/state/clip';
import { tableText } from '@/state/selmath';
import { showToast } from '@/state/ui';
import { eng, span } from './format';
import { fmtQ } from './Selections';
import { Seg, Sel } from './LogicParts';
import { css } from './plot';

const clock = (d: Date) => `${d.toTimeString().slice(0, 8)}.${String(d.getMilliseconds()).padStart(3, '0')}`;
const cells = (h: Hit) => [eng(h.mean, 'A', 4, h.fine), eng(h.peak, 'A', 4, h.fine), fmtQ(h.charge), eng(h.vlow, 'V', 4), span(h.t1 - h.t0)];

export function CapturesPanel() {
  const list = hits.value, on = picked.value ?? list.at(-1)?.id, s = spread(list);
  const [what, setWhat] = useState<'a' | 'v'>('a'), body = useRef<HTMLTableSectionElement>(null);
  const over = useRef(false);
  // A row does not move away under the pointer.
  useEffect(() => { if (!over.current) body.current?.querySelector('tr.on')?.scrollIntoView({ block: 'nearest' }); }, [on]);
  const at = list.findIndex(h => h.id === on);
  const copy = () => void copyText(tableText(['Number', 'Time', 'Trigger', 'Mean', 'Peak', 'Charge', 'Lowest voltage', 'Length', 'Lost'], list.map(h => [String(h.id), clock(h.at), h.why, ...cells(h), String(h.lost)])))
    .then(ok => ok && showToast('Table copied.', 1500, { kind: 'ok' }));
  const range = (x: { lo: number; mid: number; hi: number } | null, f: (v: number) => string) => (x ? `${f(x.lo)} to ${f(x.hi)}` : '-');
  return (
    <div class="pulses caps">
      <div class="trighist">
        <div class="ptable" tabIndex={0} aria-label="Captures" onPointerEnter={() => (over.current = true)} onPointerLeave={() => (over.current = false)} onKeyDown={e => { if (e.key === 'ArrowDown' || e.key === 'ArrowUp') { e.preventDefault(); stepHit(e.key === 'ArrowDown' ? 1 : -1); } }}>
          <table class="dtbl"><thead><tr><th>Capture</th><th>Trigger</th><th>Mean</th><th>Peak</th><th>Charge</th><th>Lowest voltage</th><th>Length</th></tr></thead><tbody ref={body}>
            {list.map(h => (
              <tr key={h.id} class={h.id === on ? 'on' : ''} onClick={() => void pickHit(h)}>
                <td>{h.id}<span class="mut">{clock(h.at)}</span>{h.lost > 0 && <em class="lostmk">{h.lost} lost</em>}</td><td>{h.why}</td>
                {cells(h).map((x, i) => <td key={i}>{x}</td>)}
              </tr>))}
            {list.length === 0 && <tr><td colSpan={7} class="mut">No captures. Arm the trigger.</td></tr>}
          </tbody>
          {s.n > 1 && <tfoot><tr><td>Range of {s.n}</td><td></td><td>{range(s.mean, v => eng(v, 'A', 4))}</td><td>{range(s.peak, v => eng(v, 'A', 4))}</td><td>{range(s.charge, v => fmtQ(v))}</td><td>{range(s.vlow, v => eng(v, 'V', 4))}</td><td></td></tr></tfoot>}
          </table>
        </div>
        <Over list={list} on={on} what={what} />
      </div>
      <div class="pfoot">
        <button class="btn2 sm" disabled={at <= 0} onClick={() => stepHit(-1)}>Previous</button>
        <button class="btn2 sm" disabled={at < 0 || at >= list.length - 1} onClick={() => stepHit(1)}>Next</button>
        <button class="btn2 sm" disabled={picked.value === null} onClick={() => followHits(trigTab())}>Newest</button>
        <span class="mut">Keep</span><Sel v={keepN.value} label="Captures kept" opts={KEEPS.map(n => [n, String(n)] as [number, string])} set={setKeep} />
        {dropped.value > 0 && <span class="mut">{dropped.value} older dropped</span>}
        <button class="btn2 sm" disabled={!list.length} onClick={copy}>Copy</button>
        <button class="btn2 sm" disabled={!list.length} onClick={() => clearHits(trigTab())}>Clear</button>
        <span class="r"><Seg v={what} label="Overlay" opts={[['a', 'Current'], ['v', 'Voltage']]} set={setWhat} /></span>
      </div>
    </div>
  );
}

/** Every capture from its trigger, the picked one on top. Lowest to highest raw sample per column. */
function Over({ list, on, what }: { list: Hit[]; on: number | undefined; what: 'a' | 'v' }) {
  const ref = useRef<HTMLCanvasElement>(null), [size, setSize] = useState('');
  useEffect(() => {
    const cv = ref.current; if (!cv) return;
    const o = new ResizeObserver(() => setSize(`${cv.clientWidth}x${cv.clientHeight}`)); o.observe(cv);
    return () => o.disconnect();
  }, []);
  useEffect(() => {
    const cv = ref.current; if (!cv || !cv.clientWidth) return;
    const w = cv.clientWidth, h = cv.clientHeight, k = cv.ownerDocument.defaultView?.devicePixelRatio || 1;
    cv.width = Math.round(w * k); cv.height = Math.round(h * k);
    const c = cv.getContext('2d')!; c.setTransform(k, 0, 0, k, 0, 0); c.clearRect(0, 0, w, h);
    const ax = overlayAxes(list.map(x => ({ t: x.t, t0: x.t0, t1: x.t1, tr: x[what] }))); if (!ax) return;
    const L = 58, B = 20, T = 8, R = 8, X = (t: number) => L + (t - ax.x0) / (ax.x1 - ax.x0) * (w - L - R), Y = (v: number) => T + (h - T - B) * (1 - (v - ax.y0) / (ax.y1 - ax.y0));
    c.font = '500 10px Barlow, sans-serif'; c.fillStyle = css('--muted'); c.strokeStyle = css('--rule'); c.lineWidth = 1; c.textAlign = 'right'; c.textBaseline = 'middle';
    for (let i = 0; i <= 4; i++) { const v = ax.y0 + (ax.y1 - ax.y0) * i / 4, y = Math.round(Y(v)) + 0.5; c.beginPath(); c.moveTo(L, y); c.lineTo(w - R, y); c.stroke(); c.fillText(eng(v, what === 'a' ? 'A' : 'V', 3), L - 6, y); }
    c.textAlign = 'left'; c.fillText(span(Math.abs(ax.x0)) === '0 ms' ? '0' : `-${span(-ax.x0)}`, L, h - B / 2); c.textAlign = 'right'; c.fillText(span(ax.x1), w - R, h - B / 2);
    c.setLineDash([3, 3]); c.beginPath(); c.moveTo(X(0), T); c.lineTo(X(0), h - B); c.stroke(); c.setLineDash([]);
    const line = (x: Hit, color: string, alpha: number) => {
      const tr = x[what], n = tr.mx.length, dt = (x.t1 - x.t0) / n;
      c.strokeStyle = color; c.globalAlpha = alpha; c.beginPath();
      let pen = false;
      for (let i = 0; i < n; i++) {
        if (tr.mx[i] !== tr.mx[i]) { pen = false; continue; } // no sample: the line breaks
        const px = X(x.t0 - x.t + (i + 0.5) * dt), hi = Y(tr.mx[i]), lo = Y(tr.mn[i]);
        if (pen) c.lineTo(px, hi); else c.moveTo(px, hi);
        c.lineTo(px, lo); pen = true;
      }
      c.stroke();
    };
    const top = list.find(x => x.id === on);
    for (const x of list) if (x !== top) line(x, css('--muted'), list.length > 20 ? 0.25 : 0.5);
    if (top) line(top, css(what === 'a' ? '--tr2' : '--tr1'), 1);
    c.globalAlpha = 1;
  }, [list, on, what, size]);
  return <canvas ref={ref} class="trigover" aria-label="Captures laid over each other"></canvas>;
}
