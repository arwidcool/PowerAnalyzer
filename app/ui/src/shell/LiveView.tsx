// Live or Pause, Rate and Averaging over the live plot. They change the drawing only.
import { Avg } from '@/engine/types';
import { recAvg, recRate, setRecView } from '@/state/recview';
import { SPS, liveRate, liveAvg, setView, pickRate, VIEW_RATES, VIEW_AVGS } from '@/state/stream';
import { hold } from '@/state/view';
import { hotkeyParen } from './commands';

export const rateName = (r: number) => (r >= 1000 ? `${r / 1000} k` : String(r));

/** `rec`: over a recording. It has no single picked samples below the full rate. */
export function ViewLists({ rec = false }: { rec?: boolean }) {
  const rate = rec ? recRate.value : liveRate.value, avg = rec ? recAvg.value : liveAvg.value, all = rec && rate >= SPS;
  return (
    <>
      <span class="lab" style="margin-left:6px">Rate</span>
      <span class="dd sel"><select aria-label="Plot points per second" title="Plot points per second" value={String(rate)} onChange={e => { const r = Number(e.currentTarget.value); if (rec) setRecView(r, Avg.Mean); else pickRate(r); }}>
        {VIEW_RATES.map(r => <option key={r} value={String(r)}>{rateName(r)}{r >= 1000 ? 'SPS' : ' SPS'}</option>)}</select></span>
      <span class="dd sel"><select aria-label="Averaging per plot point" title="Averaging per plot point" value={String(all ? Avg.Off : avg)} disabled={all} onChange={e => { const a = Number(e.currentTarget.value); if (rec) setRecView(rate, a); else setView(liveRate.peek(), a); }}>
        {VIEW_AVGS.filter(([v]) => !rec || all || v !== Avg.Off).map(([v, n]) => <option key={n} value={String(v)}>{n}</option>)}</select></span>
    </>
  );
}

/** Live or paused plot. Only the drawing stops: the unit, a recording and the totals go on. */
export function LivePause() {
  const p = hold.value;
  return (
    <div class="lpause" role="group" aria-label="Plot">
      <button class={p ? '' : 'live'} aria-pressed={!p} title={`Follow live${hotkeyParen('view.hold')}`} onClick={() => (hold.value = false)}><i></i>Live</button>
      <button class={p ? 'paused' : ''} aria-pressed={p} title={`Pause the plot${hotkeyParen('view.hold')}`} onClick={() => (hold.value = true)}><svg width="10" height="12" viewBox="0 0 10 12" aria-hidden="true"><path d="M0 0h3.4v12H0zM6.6 0H10v12H6.6z" fill="currentColor" /></svg>{p ? 'Paused' : 'Pause'}</button>
    </div>
  );
}
