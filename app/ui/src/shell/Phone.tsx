// The phone layout (layout U2), in windows under 720 px and on a phone held sideways. App.tsx keeps its plot, banners,
// dialogs and menu bar; this adds the output row, the readings, the tabs under the plot, the thumb bar and the touch
// gestures, and styles/phone.css hides the desktop panes. Every control here runs the desktop's own command.
import '@/styles/phone.css';
import { signal, effect, untracked } from '@preact/signals';
import { useEffect } from 'preact/hooks';
import type { ComponentChildren } from 'preact';
import { pickedCols } from '@/state/recview';
import { readout, link, linkLost, readAvg, nowS, WIN_MIN, WIN_MAX, type windowCols } from '@/state/stream';
import { unit, trips, locked, rangeKept, rangeOver, ext } from '@/state/unit';
import { dock, dockAsked, hold, liveJump, cursorMode, liveCursors, DOCK_TABS, type DockTab } from '@/state/view';
import { PHONE_QUERY, NOT_ON_PHONE, panView, pinchView, clampView, peakAt } from '@/state/phone';
import { arr, shown } from '@/state/arrangeStore';
import { SECTION_IDS, SECTION_NAME, available, type SecId } from '@/state/arrange';
import { tabs, activeTab, closeTab, setView } from '@/state/capture';
import { rec } from '@/state/record';
import { viewNow } from '@/state/sel';
import { readoutLayout } from '@/state/ui';
import { readText, readParts } from '@/state/units';
import { eng, hms } from './format';
import { menuCommands, getCommand, runCommand, commandsVersion, titleOf, type Command } from './commands';
import { MENUS } from './MenuBar';
import { recName } from '@/state/recname';
import { OutBtn, Mode, InputVolts } from './Readouts';
import { SetBtn, MeanRow, HideMark } from './VoltBar';
import { voltParts, wattParts } from './livevolt';
import { ZeroBtn } from './ZeroBtn';
import { ReadRate } from './ReadMenu';
import { TripNote } from './Limits';
import { BatteryPanel, SelPanel } from './Selections';
import { BatteryRun } from './BatteryRun';
import { RefPanel } from './Refs';
import { ReviewPanels } from './Review';
import { openSec } from './Arrange';
import { PanelBoundary } from './ErrorBoundary';
import { fly } from './Dock';
import { openGuide } from './guide/state';
import { guideForEl } from './guide/context';
import { paneGeo, L, R } from './plot';
import { linkName } from '@/link/name';

/* ---------- is this a phone ---------- */
const mq = typeof matchMedia === 'function' ? matchMedia(PHONE_QUERY) : null;
export const phoneOn = signal(!!mq?.matches);
const mark = () => document.documentElement.classList.toggle('ph', phoneOn.peek());
if (mq) { mq.addEventListener('change', e => { phoneOn.value = e.matches; mark(); }); mark(); }

/* ---------- where the user is ---------- */
type Tab = 'Pulses' | 'Log' | 'Battery' | 'More';
const tab = signal<Tab>('Pulses');
/** A full width page over the layout: a key of `title()`, null when none. */
const page = signal<string | null>(null);
const sheet = signal(false);          // the range choices
const tools = signal(false);          // the plot's tools are out

/** A command or a banner asks for a dock tab. */
dockAsked.push(t => {
  if (!phoneOn.peek()) return;
  if (t === 'Pulses' || t === 'Log') { tab.value = t; page.value = null; }
  else page.value = `dock:${t}`;
  queueMicrotask(() => { fly.value = null; });
});
/** "Battery life" goes to the tab. */
let battRun: (() => void) | null = null;
function takeBattery() {
  const c = getCommand('ana.battery');
  if (!c || battRun === c.run) return;
  const desk = c.run;
  c.run = battRun = () => { if (!phoneOn.peek()) { desk(); return; } page.value = null; tab.value = 'Battery'; document.querySelector('.ph-tabs')?.scrollIntoView(); };
}
/** A tap that moves the plot (Show the moment, a log line, an event) or opens a recording brings the plot back. */
let lastCap = 0;
effect(() => {
  const id = activeTab.value;
  if (id === lastCap) return;
  lastCap = id;
  untracked(() => { page.value = null; if (phoneOn.peek()) requestAnimationFrame(() => document.querySelector('.app.ph .doctabs')?.scrollIntoView()); });
});

const RANGES = ['LOW', 'MID', 'HIGH'];
type Stats = ReturnType<typeof windowCols>['stats'] | null;

/* ---------- output row and readings ---------- */
function linkWord() {
  const l = link.value;
  return l ? (l.kind === 'demo' ? 'Demo' : linkName(l.where)) : linkLost.value ? 'Reconnecting' : 'No instrument';
}
const OutRow = () => (
  <div class="ph-out">
    <OutBtn />
    <Mode />
    <span class="ph-link" role="status"><i class={`dot ${link.value ? '' : 'off'}`}></i>{linkWord()}</span>
  </div>
);

function Reading({ cls, name, v, u, d, k, set, note }: { cls: string; name: string; v: number; u: 'V' | 'A' | 'W'; d: number; k: 'v' | 'a' | 'p'; set?: 'V' | 'I'; note?: ComponentChildren }) {
  const g = readout.value.fine;
  const [n, p] = !link.value ? ['-', ''] : u === 'V' ? voltParts(v, d) : u === 'W' ? wattParts(v, d, g) : readParts(v, u, d, readAvg.value, g);
  return (
    <div class={`ph-read ${cls}`} data-anchor={set}>
      <span class="qlab"><i></i>{name}{set && <TripNote k={set} />}</span>
      <span class="ph-fig"><b>{n}</b>{p && <u>{p}</u>}</span>
      <span class="ph-set">{set ? <SetBtn k={set} /> : note}</span>
      {set && note}
      <MeanRow k={k} u={u} d={u === 'V' ? 5 : 4} />
    </div>
  );
}

/** Output button and state, then voltage, current and power. */
export function PhoneHead() {
  useEffect(takeBattery);
  const r = readout.value, top = !!link.value && r.wattsMax > 0;
  return (
    <>
      <OutRow />
      <div class="ph-reads">
        <Reading cls="rd-v" name="Voltage" v={r.volts} u="V" d={5} k="v" set="V" />
        <Reading cls="rd-i" name="Current" v={r.amps} u="A" d={3} k="a" set="I" note={<HideMark />} />
        <Reading cls="rd-p" name="Power" v={r.watts} u="W" d={4} k="p" note={top ? <span class="ph-top">Largest <b>{readText(r.wattsMax, 'W', 3, undefined, r.maxRange)}</b></span> : null} />
        <InputVolts />
      </div>
    </>
  );
}

/** Over the plot, beside the recordings: brings the plot's tools out. */
export const PhonePlotBtn = () => <button class={`ph-tool ${tools.value ? 'on' : ''}`} aria-pressed={tools.value} onClick={() => (tools.value = !tools.value)}>Tools</button>;

/* ---------- menus and pages ---------- */
function Rows({ cmds }: { cmds: Command[] }) {
  let sub = '';
  return (
    <>{cmds.map(c => {
      const parts = c.menuPath?.split('/') ?? [], s = parts.length > 2 ? parts[1] : '';
      const head = s !== sub ? s : c.heading ?? '';
      sub = s;
      const dis = c.enabled ? !c.enabled() : false;
      return (
        <>
          {head && <div class="ph-grp">{head}</div>}
          <button key={c.id} class={`ph-row ${c.checked?.() ? 'on' : ''}`} data-cmd={c.id} disabled={dis} onClick={() => { page.value = null; c.run(); }}>
            <span>{c.label}{dis && c.disabledTitle?.() ? <small>{c.disabledTitle()}</small> : null}</span><b>{c.checked?.() ? '✓' : ''}</b>
          </button>
        </>);
    })}</>
  );
}
const cmdsOf = (ids: string[]) => ids.map(id => getCommand(id)).filter((c): c is Command => !!c);
/** A folding section comes open: it has the page to itself. */
const open = (k: string) => { if (k.startsWith('sec:')) openSec(SECTION_NAME[k.slice(4) as SecId]); page.value = k; };
const Link = ({ k, name, note }: { k: string; name: string; note?: string }) => (
  <button class="ph-row" data-page={k} onClick={() => open(k)}><span>{name}</span><b>{note ?? '›'}</b></button>
);

interface Slots {
  panel: (t: string) => ComponentChildren; right: (t: string) => ComponentChildren;
  section: (id: SecId) => ComponentChildren; rec: ComponentChildren; status: ComponentChildren; stats: Stats;
}

/** Sections with a page of their own name in More. */
const NAMED: SecId[] = ['selections', 'totals', 'prot', 'battlife'];
const otherSecs = () => SECTION_IDS.filter(id => id !== 'pulses' && !NAMED.includes(id) && available(id, readoutLayout.value));
const dockTabs = () => DOCK_TABS.filter(t => t !== 'Pulses' && t !== 'Log');

function More() {
  const faults = trips.value.length;
  return (
    <nav class="ph-list" aria-label="More">
      <button class="ph-row" data-page="settings" onClick={() => runCommand('settings')}><span>Settings</span><b>›</b></button>
      <Link k="recordings" name="Recordings" note={tabs.value.length ? `${tabs.value.length} ›` : undefined} />
      <Link k="sec:totals" name="Totals" />
      <Link k="selections" name="Selections" />
      <Link k="sec:prot" name="Protection" />
      <Link k="calibration" name="Calibration" />
      <button class="ph-row" data-page="guide" onClick={() => openGuide()}><span>Guide</span><b>›</b></button>
      <div class="ph-grp">Panels</div>
      {dockTabs().map(t => <Link key={t} k={`dock:${t}`} name={t} note={t === 'Faults' && faults ? `${faults} ›` : undefined} />)}
      {otherSecs().map(id => <Link key={id} k={`sec:${id}`} name={SECTION_NAME[id]} />)}
      <Link k="readings" name="Reading average" />
      <Link k="status" name="Status" />
      <div class="ph-grp">Menus</div>
      {MENUS.map(m => <Link key={m} k={`menu:${m}`} name={m} />)}
    </nav>
  );
}

const title = (k: string) => k.startsWith('dock:') || k.startsWith('menu:') ? k.slice(5) : k.startsWith('sec:') ? SECTION_NAME[k.slice(4) as SecId]
  : k === 'recordings' ? 'Recordings' : k === 'selections' ? 'Selections' : k === 'calibration' ? 'Calibration' : k === 'readings' ? 'Reading average' : 'Status';

function Body({ k, s }: { k: string; s: Slots }) {
  const cap = tabs.value.find(t => t.id === activeTab.value) ?? null, of = cap ? cap.id : 0;
  commandsVersion.value;
  if (k.startsWith('dock:')) {
    const t = k.slice(5);
    if (dock.peek() !== t) dock.value = t as DockTab;
    return <><div class="ph-acts dright">{s.right(t)}</div><div class="dock ph-dock"><div class="dockbody">{s.panel(t)}</div></div></>;
  }
  if (k.startsWith('sec:')) return <div class="ph-sec">{s.section(k.slice(4) as SecId)}</div>;
  if (k.startsWith('menu:')) return <div class="ph-list"><Rows cmds={menuCommands(k.slice(5)).filter(c => !NOT_ON_PHONE.test(c.id))} /></div>;
  if (k === 'selections') return <div class="ph-sec"><SelPanel shown={of} /><RefPanel shown={of} /></div>;
  if (k === 'calibration') return <div class="ph-list"><Rows cmds={cmdsOf(['unit.calibrate', 'unit.curcal', 'unit.zero', 'unit.selfTest'])} /></div>;
  if (k === 'readings') return <div class="ph-sec ph-rate"><ReadRate /></div>;
  if (k === 'status') return <div class="ph-sec ph-status">{s.status}</div>;
  return (
    <>
      <div class="ph-acts">{s.rec}</div>
      <div class="ph-list">
        <Rows cmds={cmdsOf(['file.open', 'file.export', 'ana.report', 'rec.info', 'file.close'])} />
        <div class="ph-grp">Open</div>
        <button class={`ph-row ${!cap ? 'on' : ''}`} onClick={() => { activeTab.value = 0; page.value = null; }}><span>Live</span><b>{!cap ? '✓' : ''}</b></button>
        {tabs.value.map(t => (
          <div class="ph-rec" key={t.id}>
            <button class={`ph-row ${activeTab.value === t.id ? 'on' : ''}`} onClick={() => { activeTab.value = t.id; page.value = null; }}><span>{recName(t.cap.name)}</span><b>{activeTab.value === t.id ? '✓' : ''}</b></button>
            <button class="ph-x" aria-label={`Close ${recName(t.cap.name)}`} onClick={() => closeTab(t.id)}>×</button>
          </div>
        ))}
      </div>
      {cap && <div class="ph-sec"><ReviewPanels tab={cap} /></div>}
    </>
  );
}

/* ---------- thumb bar ---------- */
function Bar() {
  const l = link.value, on = !!rec.value, u = unit.value, auto = u.rangeAuto !== false, now = l ? readout.value.range : -1;
  const kept = rangeKept.value >= 0 ? rangeKept.value : now, at = auto ? now : kept, live = activeTab.value === 0;
  const secs = on ? (Date.now() - rec.value!.started) / 1000 : 0;
  const lo = Number(ext.value['CURR:RANG:LOW']), mid = Number(ext.value['CURR:RANG:MID']);
  const cap = [lo > 0 ? eng(lo, 'A', 3).replace(/\.0+(?= )/, '') : 'µA', mid > 0 ? eng(mid, 'A', 3).replace(/\.0+(?= )/, '') : 'mA', '3 A'];
  const pick = (id: string) => () => { runCommand(id); sheet.value = false; };
  return (
    <div class="ph-bar">
      {sheet.value && (
        <div class="ph-sheet" role="group" aria-label="Range">
          <button class={auto && l ? 'on' : ''} disabled={!!locked.value} onClick={pick('range.auto')}><b>AUTO</b></button>
          {RANGES.map((n, i) => <button key={n} class={!auto && kept === i ? 'on' : ''} disabled={!!locked.value} onClick={pick(['range.low', 'range.mid', 'range.high'][i])}><b>{n}</b><small>{cap[i]}</small></button>)}
        </div>
      )}
      <button class={`ph-rec-btn ${on ? 'on' : ''}`} disabled={!l && !on} title={titleOf('rec.toggle')} onClick={() => runCommand('rec.toggle')}><i></i>{on ? `Stop ${hms(secs)}` : 'Record'}</button>
      <button class={hold.value ? 'on' : ''} aria-pressed={hold.value} disabled={!live} onClick={() => (hold.value = !hold.value)}>{hold.value ? 'Paused' : 'Pause'}</button>
      <span class="ph-zero"><ZeroBtn /></span>
      <button class={`ph-range ${rangeOver.value && !auto ? 'over' : ''} ${sheet.value ? 'on' : ''}`} aria-expanded={sheet.value} onClick={() => (sheet.value = !sheet.value)}>
        <small>{rangeOver.value && !auto ? 'Over range' : auto ? 'Auto' : 'Range'}</small>{RANGES[at] ?? '-'}</button>
    </div>
  );
}

/* ---------- tabs under the plot, pages, bar ---------- */
export function Phone(s: Slots) {
  useEffect(gestures, []);
  useEffect(() => { if (liveJump.value) page.value = null; }, [liveJump.value]);
  const t = tab.value, k = page.value, cap = activeTab.value;
  // the pulse list and the log follow the dock's tab
  if ((t === 'Pulses' || t === 'Log') && !k && dock.peek() !== t) dock.value = t;
  const btn = (n: Tab) => <button key={n} role="tab" aria-selected={t === n} class={t === n ? 'on' : ''} onClick={() => (tab.value = n)}>{n}</button>;
  void [arr.value, shown.value];
  return (
    <>
      <div class="ph-tabs" role="tablist">{(['Pulses', 'Log', 'Battery', 'More'] as const).map(btn)}</div>
      <div class="ph-panel">
        <PanelBoundary name={t}>
          {t === 'More' ? <More />
            : t === 'Battery' ? <div class="ph-sec"><BatteryRun meanA={s.stats?.a[0] ?? NaN} /><BatteryPanel shown={cap} /><BatteryPanel shown={cap} hand /></div>
              : !k && <div class="dock ph-dock"><div class="dockbody">{s.panel(t)}</div></div>}
        </PanelBoundary>
      </div>
      <Bar />
      {k && (
        <div class="ph-page" role="region" aria-label={title(k)} data-page={k}>
          <div class="ph-head"><button class="ph-back" onClick={() => (page.value = null)}>‹ Back</button><h2>{title(k)}</h2><button class="ph-help" aria-label="Guide to this page" onClick={e => guideForEl((e.currentTarget as HTMLElement).closest('.ph-page')!)}>?</button></div>
          <OutRow />
          <div class="ph-body"><PanelBoundary name={title(k)}><Body k={k} s={s} /></PanelBoundary></div>
        </div>
      )}
    </>
  );
}

/* ---------- touch on the plot: one finger pans, two zoom, a tap shows the value, a long press the plot menu ---------- */
const PLOT = '.app.ph .plot.scroll';
const current = (): [number, number] | null => { const c = tabs.peek().find(t => t.id === activeTab.peek()); return c ? c.view : viewNow.live; };
function show(a: number, b: number) {
  const c = tabs.peek().find(t => t.id === activeTab.peek());
  if (c) { setView(c.id, clampView(a, b, c.cap.t0, c.cap.t1, WIN_MIN)); return; }
  const w = Math.min(WIN_MAX, Math.max(WIN_MIN, b - a)), t1 = Math.min(nowS(), a + w);
  liveJump.value = { t1, w, pan: true };
}
const fire = (el: EventTarget, type: string, x: number, y: number, o: PointerEventInit = {}) =>
  el.dispatchEvent(new PointerEvent(type, { bubbles: type !== 'pointerleave', cancelable: true, pointerType: 'mouse', pointerId: 1, clientX: x, clientY: y, ...o }));

/** The column of a peak near the finger, else the finger's own place. */
function peakX(cv: HTMLCanvasElement, x: number, y: number): number {
  const box = cv.getBoundingClientRect(), cx = x - box.left, cy = y - box.top, pw = box.width - L - R;
  const pane = paneGeo(cv).find(g => cy >= g.top - 14 && cy <= g.top + g.ph);
  const part = pane?.label.startsWith('CURRENT') ? 'amps' : pane?.label.startsWith('POWER') ? 'watts' : null;
  const cap = tabs.peek().find(t => t.id === activeTab.peek());
  const cols = !part ? null : cap ? pickedCols(cap, cap.view[0], cap.view[1], Math.floor(pw))[part]
    : (globalThis as { __paWin?: { w: ReturnType<typeof windowCols> } }).__paWin?.w[part];
  if (!pane || !cols || !(cols.mx.length > 1) || !(pw > 0)) return x;
  const step = pw / (cols.mx.length - 1), i = Math.min(cols.mx.length - 1, Math.max(0, Math.round((cx - L) / step)));
  // only a peak that stands out of what is under the finger
  const k = peakAt(cols.mx, i, Math.round(14 / step), (pane.max - pane.min) * 0.15);
  return k === i ? x : box.left + L + k * step;
}

function tap(cv: HTMLCanvasElement, x0: number, y: number) {
  const x = peakX(cv, x0, y), c = liveCursors.peek();
  // as a click: picks a selection, or sets cursor A then B
  fire(cv, 'pointerdown', x, y, { button: 0, shiftKey: cursorMode.peek() && c[0] !== null && c[1] === null });
  fire(window, 'pointerup', x, y, { button: 0 });
  requestAnimationFrame(() => fire(cv.closest('.plot')!, 'pointermove', x, y));
}

export function gestures() {
  interface G { cv: HTMLCanvasElement; t0: number; w: number; x: number; y: number; d: number; f: number; mode: 'wait' | 'pan' | 'pinch' | 'off'; timer: number }
  const pts = new Map<number, [number, number]>();
  let g: G | null = null, tipped: HTMLElement | null = null;
  const stop = () => { if (g) clearTimeout(g.timer); };
  const geo = (cv: HTMLCanvasElement) => { const r = cv.getBoundingClientRect(); return { left: r.left + L, pw: Math.max(1, r.width - L - R) }; };
  const two = () => { const [a, b] = [...pts.values()]; return { d: Math.max(24, Math.hypot(a[0] - b[0], a[1] - b[1])), x: (a[0] + b[0]) / 2 }; };
  const down = (e: PointerEvent) => {
    if (e.pointerType !== 'touch') return;
    const el = e.target as HTMLElement, plot = el.closest?.(PLOT) as HTMLElement | null;
    if (!plot || !(el.tagName === 'CANVAS' || el.classList.contains('plot-in'))) {
      if (tipped && !el.closest?.(PLOT)) { fire(tipped, 'pointerleave', 0, 0); tipped = null; }
      return;
    }
    e.stopPropagation();
    const cv = plot.querySelector('canvas')!, v = current();
    if (!v) return;
    pts.set(e.pointerId, [e.clientX, e.clientY]);
    if (pts.size === 1) {
      const x = e.clientX, y = e.clientY;
      g = { cv, t0: v[0], w: v[1] - v[0], x, y, d: 0, f: 0, mode: 'wait', timer: window.setTimeout(() => {
        if (!g || g.mode !== 'wait') return;
        g.mode = 'off'; fire(cv, 'pointerdown', x, y, { button: 2 }); fire(window, 'pointerup', x, y, { button: 2 });
      }, 550) };
    } else if (g && pts.size === 2) {
      stop();
      const { left, pw } = geo(cv), m = two(), now = current()!;
      g = { ...g, t0: now[0], w: now[1] - now[0], d: m.d, f: (m.x - left) / pw, mode: 'pinch' };
    }
  };
  const move = (e: PointerEvent) => {
    if (e.pointerType !== 'touch' || !pts.has(e.pointerId) || !g) return;
    e.stopPropagation();
    pts.set(e.pointerId, [e.clientX, e.clientY]);
    const { left, pw } = geo(g.cv);
    if (g.mode === 'pinch') {
      if (pts.size < 2) return;
      const m = two();
      show(...pinchView(g.t0, g.w, g.d, g.f, m.d, (m.x - left) / pw, WIN_MIN, WIN_MAX));
      return;
    }
    const dx = e.clientX - g.x, dy = e.clientY - g.y;
    if (g.mode === 'wait' && Math.hypot(dx, dy) > 8) { stop(); g.mode = Math.abs(dx) >= Math.abs(dy) ? 'pan' : 'off'; }
    if (g.mode === 'pan') show(...panView(g.t0, g.w, dx, pw));
  };
  const end = (e: PointerEvent) => {
    if (e.pointerType !== 'touch' || !pts.delete(e.pointerId) || !g) return;
    e.stopPropagation();
    stop();
    if (e.type === 'pointerup' && g.mode === 'wait') { tipped = g.cv.closest('.plot') as HTMLElement; tap(g.cv, g.x, g.y); }
    if (pts.size) g.mode = 'off'; else g = null;
  };
  // the card of a tap stays after the finger is gone
  const leave = (e: PointerEvent) => { if (e.pointerType === 'touch' && (e.target as HTMLElement).closest?.(PLOT)) e.stopPropagation(); };
  const all: [string, (e: PointerEvent) => void][] = [['pointerdown', down], ['pointermove', move], ['pointerup', end], ['pointercancel', end], ['pointerleave', leave]];
  for (const [n, f] of all) document.addEventListener(n, f as EventListener, true);
  return () => { stop(); for (const [n, f] of all) document.removeEventListener(n, f as EventListener, true); };
}
