// Log dock tab (mockup screen 45): time-stamped edges, range changes, output, trigger and fault events of the recording
// on screen. Live reads the stream's event list and the fault log; a recording reads its own rows (range changes, gaps)
// and its trigger point. UART, I2C and SPI messages of the logic port stand between them, each at its own current sample.
// A click moves the plot to that time and draws a dashed marker with the line's text. A Shift-click on another line
// selects the time between the two: the selection on the plot has its figures.
import { nSamples } from '@/state/samplecount';
import { useEffect, useMemo, useRef, useState } from 'preact/hooks';
import { events, nowS, link, SPS } from '@/state/stream';
import { faultLog } from '@/state/unit';
import { tabs, type Tab } from '@/state/capture';
import { logMark, logKinds, logFilter, mainSel, type LogKind } from '@/state/sel';
import { timeText } from '@/state/clock';
import { lostAt } from '@/state/pyramid';
import { marks, marksOf } from '@/state/marks';
import { busLive, useBusRec } from '@/state/buslog';
import { busOwn } from '@/state/busown';
import type { BusMsg } from '@/state/busmsg';
import { dec, port, usePort, whyPort } from '@/state/logic';
import { dropStretch, inStretch, selectStretch } from './stretch';
import { captureKind, KIND_NAME, KIND_WHY, LOST, NO_CURRENT, SKIPPED } from '@/state/gapkind';
import { gapsOn } from '@/state/view';

const RN = ['LOW', 'MID', 'HIGH'];
export interface LogLine { t: number; kind: LogKind; tag: string; text: string; warn?: boolean }
const MAX = 5000;

/** Last row of the run of lost ones that starts at i, and the points lost in it. */
const lostEnd = (c: Tab['cap'], i: number) => { while (i + 1 < c.n && captureKind(c, i + 1) === LOST) i++; return i; };
const lostPoints = (c: Tab['cap'], i: number, end: number) => { let s = 0; for (; i <= end; i++) s += lostAt(c, i); return s; };

/** Lines of a recording: range changes and gaps from its rows, and its trigger point. */
export function captureLines(tab: Tab): LogLine[] {
  const c = tab.cap, out: LogLine[] = [];
  let prev = -1, was = 0;
  for (let i = 0; i < c.n && out.length < MAX; i++) {
    if (c.gaps[i] === 2) continue;
    if (c.gaps[i]) {
      const k = captureKind(c, i), end = k === LOST ? lostEnd(c, i) : i;
      if (k === LOST) out.push({ t: c.t[i], kind: 'Events', tag: 'Lost', text: `${nSamples(lostPoints(c, i, end))} lost`, warn: true });
      else if (k !== was && (k === SKIPPED || gapsOn.peek())) out.push({ t: c.t[i], kind: 'Events', tag: KIND_NAME[k], text: k === NO_CURRENT ? 'Current not measured' : KIND_WHY[k].replace(/\.$/, '') });
      was = k; i = end;
      continue;
    }
    was = 0;
    const r = c.range[i];
    if (r < 0) continue;
    if (prev >= 0 && r !== prev) out.push({ t: c.t[i], kind: 'Range', tag: 'Range', text: `${RN[prev]} to ${RN[r]}` });
    prev = r;
  }
  if (tab.mark !== null) out.push(c.header?.powerOn === undefined ? { t: tab.mark, kind: 'Events', tag: 'Trigger', text: 'Trigger point' } : { t: tab.mark, kind: 'Events', tag: 'Output', text: 'Output on' });
  return out.sort((a, b) => a.t - b.t);
}

function liveLines(): LogLine[] {
  const out: LogLine[] = events.value.filter(e => e.kind !== 'fault').map(e => e.kind === 'range'
    ? { t: e.t, kind: 'Range' as const, tag: 'Range', text: e.text.replace(/^Range /, '') }
    : { t: e.t, kind: 'Events' as const, tag: e.kind === 'output' ? 'Output' : e.kind === 'trigger' ? 'Trigger' : 'Event', text: e.text, warn: e.warn });
  const now = nowS(), wall = Date.now();
  for (const f of faultLog.value) {
    out.push({ t: f.cut && f.link === link.value ? f.cut.t : now - (wall - f.at) / 1000, kind: 'Faults', tag: 'Fault', text: f.name, warn: true });
    if (f.cleared !== null) out.push({ t: now - (wall - f.cleared) / 1000, kind: 'Faults', tag: 'Fault', text: `${f.name} cleared` });
  }
  return out.sort((a, b) => a.t - b.t);
}

/** A message of a bus as a line. Its time is that of a current sample. */
const busLine = (m: BusMsg): LogLine => ({ t: m.t0 / SPS, kind: 'Logic', tag: m.bus === 'UART' ? `UART ${m.lane ? 'RX' : 'TX'}` : m.bus, text: m.err ? `${m.text}  ${m.err}` : m.text, warn: !!m.err });
const short = (s: string) => (s.length > 48 ? `${s.slice(0, 47)}…` : s);

const KINDS: LogKind[] = ['Logic', 'Range', 'Events', 'Faults'];

/** `tab` 0 is Live. `onJump` moves the plot to a time. */
export function LogPanel({ tab, onJump }: { tab: number; onJump: (t: number) => void }) {
  const cap = tabs.value.find(t => t.id === tab) ?? null;
  const ev = tab === 0 ? events.value : null, fl = faultLog.value, nrows = cap?.cap.n ?? 0;
  const rows = useMemo(() => (cap ? captureLines(cap) : liveLines()), [cap, nrows, ev, fl]);
  const logic = logKinds.value.includes('Logic'), rec = useBusRec(cap, logic), bus = tab === 0 ? busLive.value : rec;
  usePort(tab === 0 && logic);
  const lines = useMemo(() => [...rows, ...bus.msgs.map(busLine), ...(tab === 0 ? busOwn.value.map(busLine) : []), ...marksOf(tab).map(m => ({ t: m.t, kind: 'Events' as const, tag: 'Mark', text: m.text }))].sort((a, b) => a.t - b.t), [rows, bus.msgs, busOwn.value, marks.value, tab]) as LogLine[];
  const q = logFilter.value.trim().toLowerCase(), on = logKinds.value, mark = logMark.value;
  const shown = lines.filter(l => on.includes(l.kind) && (!q || `${l.tag} ${l.text}`.toLowerCase().includes(q)));
  // counts from where the plot does
  const stamp = (t: number) => timeText(tab, t, s => `${s.toFixed(3)} s`);
  const box = useRef<HTMLDivElement>(null);
  // Follows the newest line, but not under the pointer and not away from a line that was picked.
  const stick = useRef(true), over = useRef(false);
  // Only the rows in sight are made.
  const [top, setTop] = useState(0), [vh, setVh] = useState(400), h = useRef(25);
  useEffect(() => { const el = box.current; if (!el) return; const ro = new (el.ownerDocument.defaultView!.ResizeObserver)(() => setVh(el.clientHeight)); ro.observe(el); return () => ro.disconnect(); }, []);
  useEffect(() => { const r = box.current?.querySelector('tr.ln')?.getBoundingClientRect().height; if (r && Math.abs(r - h.current) > 0.01) { h.current = r; setTop(x => x + 1e-6); } });
  const a = Math.max(0, Math.min(Math.floor(top / h.current), shown.length - 1) - 6), b = Math.min(shown.length, a + Math.ceil(vh / h.current) + 13);
  useEffect(() => { const el = box.current; if (el && stick.current && !over.current && tab === 0) el.scrollTop = el.scrollHeight; }, [shown.length, tab]);
  const flip = (k: LogKind) => { logKinds.value = on.includes(k) ? on.filter(x => x !== k) : KINDS.filter(x => x === k || on.includes(x)); };
  // A selection drawn on the plot brings its first line into sight.
  const own = useRef<unknown>(null), sel = mainSel.value;
  useEffect(() => {
    const el = box.current; if (!el || !sel || sel.tab !== tab || own.current === sel) return;
    const i = shown.findIndex(l => l.t >= sel.t0 && l.t <= sel.t1), y = i * h.current;
    if (i >= 0 && (y < el.scrollTop || y > el.scrollTop + el.clientHeight - h.current)) el.scrollTop = Math.max(0, y - h.current);
  }, [sel]);
  const from = useRef<{ tab: number; t: number } | null>(null);
  const go = (l: LogLine, more: boolean) => {
    stick.current = false;
    if (more && from.current?.tab === tab && from.current.t !== l.t) { selectStretch(tab, from.current.t, l.t); own.current = mainSel.peek(); return; }
    from.current = { tab, t: l.t };
    if (sel && sel === own.current) dropStretch(tab);
    const text = `${stamp(l.t)} ${short(l.text || l.tag)}`;
    if (mark && mark.tab === tab && mark.t === l.t) { logMark.value = null; return; }
    logMark.value = l.tag === 'Mark' ? null : { tab, t: l.t, text };
    onJump(l.t);
  };
  const listens = !!port.value?.on && port.value.listen !== 'OFF';
  // While it listens the lines come in, also in a page that may only look.
  const off = tab !== 0 || !link.value || listens ? null : whyPort('DIGLIST') ?? (port.value ? `Press Read ${dec.value.proto} in the Logic tab.` : null);
  const why = !logic ? [] : [...(off ? [off] : bus.notes), ...(bus.part !== null ? [`Reading ${Math.round(bus.part * 100)} %`] : [])];
  return (
    <div class="logwrap">
      <div class="loglist" ref={box} onPointerEnter={() => (over.current = true)} onPointerLeave={() => (over.current = false)} onMouseDown={e => { if (e.shiftKey) e.preventDefault(); }} onScroll={e => { const el = e.currentTarget as HTMLElement; setTop(el.scrollTop); stick.current = el.scrollHeight - el.scrollTop - el.clientHeight < 24; }}>
        {shown.length === 0
          ? <div class="logempty">{tab === 0 && !link.value ? 'No instrument.' : lines.length ? 'No line matches.' : 'None yet.'}</div>
          : <table class="logtbl"><tbody>
            {a > 0 && <tr style={`height:${a * h.current}px`}></tr>}
            {shown.slice(a, b).map((l, i) => (
              <tr key={a + i} class={`ln ${(mark && mark.tab === tab && mark.t === l.t) || inStretch(tab, l.t) ? 'act' : ''}`} title={timeText(tab, l.t, s => `${s.toFixed(6)} s`, 1e-6)} onClick={e => go(l, e.shiftKey)}>
                <td class="t">{stamp(l.t)}</td><td class={`k ${l.warn ? 'warn' : ''}`}>{l.tag}</td><td>{l.text}</td></tr>))}
            {b < shown.length && <tr style={`height:${(shown.length - b) * h.current}px`}></tr>}
          </tbody></table>}
      </div>
      <div class="logside">
        <div class="lab">FILTER</div>
        <span class="fld"><input aria-label="Filter" value={logFilter.value} placeholder="Text" onInput={e => (logFilter.value = (e.target as HTMLInputElement).value)} /></span>
        <div class="chips">{KINDS.map(k => <span key={k} class={`chip ${on.includes(k) ? 'on' : ''}`} role="button" aria-pressed={on.includes(k)} onClick={() => flip(k)}>{k}</span>)}</div>
        <div class="hint">Click a line to show its time in the plot.</div>
        <div class="hint">Shift-click another to select the time between.</div>
        {why.map(t => <div key={t} class="hint">{t}</div>)}
      </div>
    </div>
  );
}
