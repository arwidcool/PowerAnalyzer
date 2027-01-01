// Parts of the row over a plot, the same for the live plot and a recording: the window's length and cursors A and B.
import { useEffect, useMemo, useState } from 'preact/hooks';
import { frameTick, zoomRev } from '@/state/stream';
import type { ColStats } from '@/state/pyramid';
import { WINDOWS } from '@/state/view';
import { eng, parseSpan, span } from './format';

type SpanStats = Pick<ColStats, 'a' | 'p' | 'q' | 'fine'>;

function WinFld({ w, set }: { w: number; set: (w: number) => void }) {
  const shown = span(w);
  const [txt, setTxt] = useState(shown);
  const [edit, setEdit] = useState(false);
  const [bad, setBad] = useState(false);
  useEffect(() => { if (!edit) setTxt(shown); }, [shown, edit]);
  return (
    <span class={`fld winfld ${bad ? 'bad' : ''} ${WINDOWS.some(x => x[1] === w) ? '' : 'on'}`} title="Type any length: 350 ms, 45 s, 3 min, 2 h">
      <input aria-label="Window" value={txt} onFocus={e => { setEdit(true); (e.target as HTMLInputElement).select(); }} onBlur={() => { setEdit(false); setBad(false); }}
        onInput={e => { setTxt((e.target as HTMLInputElement).value); setBad(false); }}
        onKeyDown={e => {
          const el = e.target as HTMLInputElement;
          if (e.key === 'Escape') { setTxt(shown); el.blur(); }
          if (e.key !== 'Enter') return;
          const v = parseSpan(txt);
          if (!isFinite(v) || v <= 0) { setBad(true); return; }
          set(v); el.blur();
        }} />
    </span>
  );
}

export function WinButtons({ w, set }: { w: number; set: (w: number) => void }) {
  return (
    <>
      <span class="lab" style="margin-left:6px">Window</span>
      <div class="seg sm">{WINDOWS.map(([lab, s]) => <button key={lab} class={Math.abs(w - s) < s * 1e-6 ? 'on' : ''} onClick={() => set(s)}>{lab}</button>)}</div>
      <WinFld w={w} set={set} />
    </>
  );
}

/** Between cursors A and B. `live`: more data comes, so it is counted again. */
export function CursorRead({ c: [A, B], stats, live }: { c: [number | null, number | null]; stats: (a: number, b: number) => SpanStats; live: boolean }) {
  const t = live ? Math.floor(frameTick.value / 15) : 0;
  const st = useMemo(() => (A !== null && B !== null ? stats(Math.min(A, B), Math.max(A, B)) : null), [A, B, t, zoomRev.value]);
  if (A === null || B === null || !st) return <span class="lg mut">{A === null ? 'Click A, Shift+click B' : 'Shift+click B'}</span>;
  return (
    <span class="lg curread" title="Between cursors A and B">
      A to B <b>{span(Math.abs(B - A))}</b>
      I <b>{eng(st.a[0], 'A', 4, st.fine)}</b>
      P <b>{eng(st.p[0], 'W', 4, st.fine)}</b>
      Q <b>{eng(st.q, 'C', 4)}</b>
    </span>
  );
}
