// Live or Pause, Rate and Averaging over the live plot. They change the drawing only.
import { Avg } from '@/engine/types';
import { liveRate, liveAvg, setView, pickRate, VIEW_RATES, VIEW_AVGS } from '@/state/stream';
import { hold } from '@/state/view';
import { hotkeyParen } from './commands';

export const rateName = (r: number) => (r >= 1000 ? `${r / 1000} k` : String(r));

/** Over the live plot and over a recording: the same picks. */
export function ViewLists() {
  const rate = liveRate.value, avg = liveAvg.value;
  return (
    <>
      <span class="lab" style="margin-left:6px">Rate</span>
      <span class="dd sel"><select aria-label="Plot points per second" title="Plot points per second" value={String(rate)} onChange={e => pickRate(Number(e.currentTarget.value))}>
        {VIEW_RATES.map(r => <option key={r} value={String(r)}>{rateName(r)}{r >= 1000 ? 'SPS' : ' SPS'}</option>)}</select></span>
      <span class="dd sel"><select aria-label="Averaging per plot point" title="Averaging per plot point" value={String(avg)} onChange={e => setView(liveRate.peek(), Number(e.currentTarget.value))}>
        {VIEW_AVGS.map(([v, n]) => <option key={n} value={String(v)}>{n}</option>)}</select></span>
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
