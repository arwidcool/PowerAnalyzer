// The 0 to 15 V scale and the 1 uA to 3 A log scale (mockups 62, 63, 66): filled to the measured value, white handle
// at the set value, the device limit and the current peak drawn on it. Dragging moves a proposal only.
import { useRef, useState } from 'preact/hooks';
import { posOf, valueAt, text, topOf } from '@/state/volt';
import { maxOf, limitText, type LimitKind } from '@/state/limits';
import { eng } from './format';

const pct = (x: number) => `${(x * 100).toFixed(3)}%`;

export function Scale({ k, set, now, peak, fine, big, off, onMove, onPick }: {
  k: LimitKind; set: number | null; now: number; peak?: number; /** Finest range the peak may be from. */ fine?: number; big?: boolean; off?: boolean;
  /** While dragging, then once on release. */
  onMove?: (v: number) => void; onPick?: (v: number) => void;
}) {
  const [drag, setDrag] = useState<number | null>(null);
  const lim = maxOf(k), shown = drag ?? set;
  const at = (e: PointerEvent) => { const r = (e.currentTarget as HTMLElement).getBoundingClientRect(); return valueAt(k, (e.clientX - r.left) / r.width); };
  const ticks: [string, number][] = k === 'V' ? [['0', 0], ['3', 3], ['6', 6], ['9', 9], ['12', 12], ['15 V', 15]] : [['1 µA', 1e-6], ['1 mA', 1e-3], ['3 A', topOf('I')]];
  const known = isFinite(now);
  // The peak label sits left of its mark, right of it near the start, never past the end; a tick under it is left out.
  const el = useRef<HTMLDivElement>(null), w = el.current?.clientWidth ?? 300, has = peak !== undefined && isFinite(peak) && peak > 0;
  const plab = has ? `Peak ${eng(peak!, 'A', 4, fine)}` : '', pw = plab.length * 6.3 + 6, px = has ? posOf(k, peak!) * w : 0, right = px < pw;
  const a = right ? Math.max(0, Math.min(px, w - pw)) : px - pw, b = a + pw;
  const under = (t: string, v: number, j: number) => { const tw = t.length * 6.3, x = posOf(k, v) * w - (j === 0 ? 0 : j === ticks.length - 1 ? tw : tw / 2); return has && x < b + 4 && x + tw > a - 4; };
  return (
    <div ref={el} class={`scale ${big ? 'big' : ''} ${k === 'V' ? 'sv' : 'si'} ${off ? 'off' : ''}`} role="slider" tabIndex={off ? -1 : 0}
      aria-label={k === 'V' ? 'Voltage' : 'Current limit'} aria-valuemin={0} aria-valuemax={topOf(k)} aria-valuenow={shown ?? 0} aria-valuetext={shown === null ? '-' : text(k, shown)}
      onPointerDown={e => { if (off || e.button) return; e.preventDefault(); (e.currentTarget as HTMLElement).focus({ preventScroll: true }); (e.currentTarget as HTMLElement).setPointerCapture(e.pointerId); const v = at(e); setDrag(v); onMove?.(v); }}
      onPointerMove={e => { if (drag === null) return; const v = at(e); setDrag(v); onMove?.(v); }}
      onPointerUp={e => { if (drag === null) return; const v = at(e); setDrag(null); onPick?.(v); }}
      onPointerCancel={() => setDrag(null)}
      onKeyDown={e => {
        const d = e.key === 'ArrowRight' || e.key === 'ArrowUp' ? 1 : e.key === 'ArrowLeft' || e.key === 'ArrowDown' ? -1 : 0;
        if (!d || off) return;
        e.preventDefault(); e.stopPropagation();
        const v = k === 'V' ? (shown ?? 0) + d * 0.1 : Math.max(1e-6, shown ?? 0) * (d > 0 ? 1.1 : 1 / 1.1);
        onPick?.(valueAt(k, posOf(k, Math.min(topOf(k), Math.max(0, v)))));
      }}>
      <i class="trk"></i>
      {known && <i class="fill" style={`width:${pct(posOf(k, Math.abs(now)))}`}></i>}
      {has && <><i class="pk" style={`left:${pct(posOf(k, peak!))}`}></i>
        <span class={`pklab ${right ? 'r' : ''}`} style={`left:${right && a < px ? `${a}px` : pct(posOf(k, peak!))}`}>{plab}</span></>}
      {lim !== null && <><i class="lim" style={`left:${pct(posOf(k, lim))}`}></i>
        <span class={`limlab ${posOf(k, lim) > 0.7 ? 'r' : ''}`} style={`left:${pct(posOf(k, lim))}`}>Max {limitText(k, lim)}</span></>}
      {shown !== null && <i class="hnd" style={`left:${pct(posOf(k, shown))}`}></i>}
      {ticks.map(([t, v], j) => !under(t, v, j) && <span key={t} class={`tick ${j === 0 ? 'first' : j === ticks.length - 1 ? 'last' : ''}`} style={`left:${pct(posOf(k, v))}`}>{t}</span>)}
    </div>
  );
}
