// The legend row's recording control and trace chips (BetterSPICE TraceChip: a click hides or shows, a right click opens
// the trace menu), and the strip of the live history held.
import { useEffect, useRef, useState } from 'preact/hooks';
import { link, nowS, readAvg, shownCols, liveRate, liveAvg } from '@/state/stream';
import { rec, recError, stopRecording } from '@/state/record';
import { faultList, trips } from '@/state/unit';
import { tracks, tracksOn, setTrack, logI, hold, win, liveJump, type TrackId } from '@/state/view';
import { viewNow } from '@/state/sel';
import { openMenu, showToast, themeId } from '@/state/ui';
import { MenuItems } from './MenuBar';
import { titleOf, hotkeyParen, type Command } from './commands';
import { keepLast, keeping } from './keepLast';
import { KIND_NAME, KIND_WHY, LOST, NOT_MEASURED, NO_CURRENT, SKIPPED } from '@/state/gapkind';
import { OWN_NAME, OWN_WHY } from '@/state/ownspan';
import { RELAY_NAME, RELAY_WHY } from '@/state/relays';
import { ownOn, setOwn, relaysOn, setRelays } from '@/state/view';
import { drawPlot, gapsSeen, ownSeen, relaysSeen, logRange, columns, css, timeAt, useCanvasSize, fontTick } from './plot';
import { readText, type Quantity } from '@/state/units';
import { hms, span, parseSpan } from './format';
import { Ico } from './icons';

const ROWS: { k: TrackId; name: string; c: string; u: Quantity; d: number }[] = [
  { k: 'I', name: 'Current', c: 'var(--tr2)', u: 'A', d: 4 }, { k: 'V', name: 'Voltage', c: 'var(--tr1)', u: 'V', d: 5 }, { k: 'P', name: 'Power', c: 'var(--tr3)', u: 'W', d: 4 },
];

/** The marks at the top of the plot, named while the shown part has them. */
function GapKeys() {
  const g = gapsSeen.value, on = (k: number) => (g >> k & 1) === 1;
  return <>{ownSeen.value && <button class={`lg lgc gapkey own ${ownOn.value ? '' : 'off'}`} aria-pressed={ownOn.value} title={ownOn.value ? `${OWN_WHY} Click to hide.` : 'Show internal capacitor'} onClick={() => setOwn(!ownOn.value)}><i></i>{OWN_NAME}</button>}
    {relaysSeen.value && <button class={`lg lgc gapkey rly ${relaysOn.value ? '' : 'off'}`} aria-pressed={relaysOn.value} title={relaysOn.value ? `${RELAY_WHY} Click to hide.` : 'Show relays'} onClick={() => setRelays(!relaysOn.value)}><i></i>{RELAY_NAME}</button>}{[LOST, SKIPPED, NOT_MEASURED].filter(k => on(k) || (k === NOT_MEASURED && on(NO_CURRENT))).map(k => <span key={k} class={`lg gapkey k${k}`} title={KIND_WHY[k]}><i></i>{KIND_NAME[k]}</span>)}</>;
}

/** One chip per trace: the reading now, and the mean of the shown part. */
/** `fine`: the finest range of the reading and of the mean. */
export function TraceChips({ now, avg, fine }: { now?: Record<TrackId, number>; avg?: Record<TrackId, number>; fine?: [number, number] }) {
  const [menu, setMenu] = useState<{ k: TrackId; x: number; y: number } | null>(null);
  const v = (x: number | undefined, u: Quantity, d: number, secs: number, range?: number) => (x === undefined || !isFinite(x) ? '-' : readText(x, u, d, u === 'A' ? secs : undefined, range));
  const only = (k: TrackId) => { setTrack(k, true); ROWS.forEach(r => r.k !== k && setTrack(r.k, false)); };
  const c = (id: string, label: string, run: () => void, extra: Partial<Command> = {}): Command => ({ id: 'trace.' + id, label, group: 0, run, menuPath: 'Trace/' + label, ...extra });
  const cmds = (k: TrackId): Command[] => {
    const r = ROWS.find(x => x.k === k)!, on = tracks.value[k];
    return [
      c('show', `${on ? 'Hide' : 'Show'} ${r.name.toLowerCase()}`, () => setTrack(k, !on), { enabled: () => !on || tracksOn() > 1 }),
      c('only', `Only ${r.name.toLowerCase()}`, () => only(k), { enabled: () => !on || tracksOn() > 1 }),
      c('all', 'Show all', () => ROWS.forEach(x => setTrack(x.k, true)), { enabled: () => tracksOn() < 3 }),
      ...(k === 'I' ? [c('log', 'Log axis', () => (logI.value = !logI.value), { group: 1, checked: () => logI.value })] : []),
    ];
  };
  return (
    <>
      {ROWS.map(r => {
        const on = tracks.value[r.k], last = on && tracksOn() <= 1;
        return (
          <button key={r.k} class={`lg lgc ${on ? '' : 'off'}`} aria-pressed={on} title={last ? 'Keep one track shown.' : on ? `Hide ${r.name.toLowerCase()}` : `Show ${r.name.toLowerCase()}`}
            onClick={() => setTrack(r.k, !on)}
            onContextMenu={e => { e.preventDefault(); setMenu({ k: r.k, x: e.clientX, y: e.clientY }); openMenu.value = '__trace'; }}>
            <i style={`background:${r.c}`}></i>{r.name}{now && <b>{v(now[r.k], r.u, r.d - (r.k === 'I' ? 1 : 0), readAvg.value, fine?.[0])}</b>}{avg && <span class="av">Avg <b>{v(avg[r.k], r.u, r.d, win.value, fine?.[1])}</b></span>}
          </button>);
      })}
      <GapKeys />
      {menu && openMenu.value === '__trace' && <div class="drop ctxmenu" role="menu" aria-label="Trace" style={`position:fixed;left:${menu.x}px;top:${menu.y}px;z-index:60`}>
        <MenuItems cmds={cmds(menu.k)} onDone={() => { openMenu.value = null; setMenu(null); }} /></div>}
    </>
  );
}

/** Record in the legend row: always in view, with the time, the size, and why it cannot start. */
export function RecChip() {
  const r = rec.value, l = link.value, no = !l ? 'No instrument' : faultList.value.length ? trips.value.length ? 'Clear the fault first' : 'Disturbed' : null;
  if (r) return <span class="recchip on"><i></i>REC<b>{hms((Date.now() - r.started) / 1000)}</b><span>{(r.bytes / 1e6).toFixed(1)} MB</span><button title={titleOf('rec.toggle')} onClick={() => void stopRecording()}>Stop</button></span>;
  return (
    <span class="recchip"><button disabled={!l || keeping.value} title={`Raw samples of the last 30 s in a new tab${hotkeyParen('cap.keep')}`} onClick={() => void keepLast()}>Keep last 30 s</button>
      {no && <em>{no}</em>}{recError.value && <em class="bad">{recError.value}</em>}</span>
  );
}

/** The live history held, like the strip under a recording: drag moves the plot, the right end follows live. */
export function LiveStrip() {
  const cv = useRef<HTMLCanvasElement>(null), size = useCanvasSize(cv), [n, tick] = useState(0);
  const [txt, setTxt] = useState('');
  useEffect(() => { const t = setInterval(() => tick(x => x + 1), 500); return () => clearInterval(t); }, []);
  const jump = liveJump.value, held = nowS();
  useEffect(() => {
    const c = cv.current, t1 = nowS(); if (!c || !(t1 > 0)) return;
    // Lowest and highest are the same from longer rows: with eight to a column this read up to 150,000 of them twice a second.
    const w = shownCols(0, t1, columns(c), 1), v = viewNow.live;
    drawPlot(c, { t0: 0, t1, xlabels: false, sel: v ?? undefined, panes: [{ unit: 'A', log: true, ...logRange(w.amps), ticks: [], fmt: () => '', series: [{ c: css('--muted'), w: 1, cols: w.amps }] }] });
  }, [n, size, jump, hold.value, win.value, fontTick.value, themeId.value, liveRate.value, liveAvg.value]);
  const go = (t: number) => {
    const now = nowS(), w = win.peek(), t1 = Math.max(Math.min(w, now), t + w / 2);
    if (t1 >= now) { hold.value = false; tick(x => x + 1); return; }
    liveJump.value = { t1, w }; setTimeout(() => tick(x => x + 1), 30);
  };
  const down = (e: PointerEvent) => {
    if (e.button !== 0) return;
    const c = cv.current!, r = c.getBoundingClientRect(), at = (m: PointerEvent) => go(timeAt(m.clientX - r.left, r.width, 0, nowS()));
    at(e);
    const up = () => { removeEventListener('pointermove', at); removeEventListener('pointerup', up); };
    addEventListener('pointermove', at); addEventListener('pointerup', up);
  };
  const back = () => { const s = parseSpan(txt); if (!(s >= 0)) { showToast('Type a time, like 30 s.', 3000, { kind: 'error' }); return; } go(nowS() - s); };
  return (
    <div class="lstrip">
      <div class="plot" onPointerDown={e => down(e as unknown as PointerEvent)}><canvas ref={cv} style="cursor:pointer" title="Drag to look back"></canvas></div>
      <div class="lsr"><span>Held <b>{link.value ? span(held) : '-'}</b></span>
        <label>Go back <input value={txt} placeholder="30 s" aria-label="Go back" onInput={e => setTxt((e.target as HTMLInputElement).value)} onKeyDown={e => { if (e.key === 'Enter') back(); }} /></label></div>
    </div>
  );
}
