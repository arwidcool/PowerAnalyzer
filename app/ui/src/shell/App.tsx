// The app window, built one for one from the approved mockup's live screen (mockups/pc-app/board/01-live, round 4c):
// menu bar, toolbar, left pane, live plot with the dock under it, right pane, status bar. Same markup and classes as
// the mockup (styles/app.css is its stylesheet). Values come from the engine and from the unit over SCPI; a value the
// unit cannot report yet shows its default greyed and cannot be edited.
import { named } from './named';
import { Avg } from '@/engine/types';
import { useEffect, useMemo, useRef, useState } from 'preact/hooks';
import { useSignal, computed, effect, untracked } from '@preact/signals';
import '@/state/unit'; // before the stream: loaded from inside it, its first effect found nothing yet and the app did not start
import {
  start, reconnect, link, linkLost, linkError, readout, counters, uncorrected, resetTotals, resetTotal1, frameTick, rates, totalsAt,
  windowCols, shownCols, plotCols, rangeBefore, spanStats, zoomRev, coarse, SPS, nowS, viewS, bufferFill, liveRate, liveAvg, WIN_MIN, WIN_MAX, deepest, rawStart, pointAt,
} from '@/state/stream';
import { voltParts, voltText, wattParts, wattText } from './livevolt';
import { unit, refresh, send, startPoll, faultList, trips, folded, faultLive, V_MAX, I_MAX, ext, why, noSet, extNum, locked, outLock, losses, rangeKept, rangeEnds, supply } from '@/state/unit';
import { RelayRows, rangeText } from './leftCtl';
import { digitsOf } from './digits';
import { SetWindow } from './SetWindow';
import { SafeCard } from './SafeCard';
import { BatteryRun } from './BatteryRun';
import { PlotVolt } from './PlotVolt';
import { plotFixed, gapYs, paneTops, drawPlot, columns, css, useCanvasSize, fontTick, renderTip, logRange, plotCached, hoverPlot, L as PL, R as PR } from './plot';
import { HistogramPanel, histRight, histOf } from './Histogram';
import { MathPanel, mathRight } from './MathPanel';
import { MeasurePanel, measureRight } from './MeasurePanel';
import { SpectrumPanel, spectrumRight } from './SpectrumPanel';
import { labSpan } from './labspan';
import { measOf } from '@/state/labset';
import { readAvg, readTick } from '@/state/stream';
import '@/state/recmark';
import { liveCursors, cursorMode } from '@/state/view';
import { PlotMenu } from './PlotMenu';
import { count, eng, hms, span, parseSpan, num, numIn } from './format';
import { Ico } from './icons';
import { Console } from './Console';
import { placeOf, layout, fly, gridStyle, PHead, PBtns, DockBtns, Rail, Flyout, Resizer, type PanelKey, fitted_, headSize } from './Dock';
import { fitHead } from './fitHead';
import type { ComponentChildren } from 'preact';
import { rec, recMode, recLength, recRate, setRecRate, recMax, recError, startRecording, stopRecording } from '@/state/record';
import { tabs, activeTab, closeTab, setView } from '@/state/capture';
import { REC_RATES, rateHint, rateName } from '@/state/rowfile';
import { ReviewPanels, ReviewCenter, ReviewRight, reviewCursors } from './Review';
import { TriggerPanel, TrigBanner, trigLabel } from './Trigger';
import { trigState } from '@/state/trigger';
import { CapturesPanel } from './TrigHist';
import { logI, hold, win, dock, WINDOWS, WIN_KEY, clampWin, showTrigger, settingsPage, showDock, type DockTab } from '@/state/view';
import { MenuBar } from './MenuBar';
import { Column, HiddenTray, DragLayer, columnIds, columnNames, reviewNames, inColumn, openSec } from './Arrange';
import { DockGroups } from './DockGroups';
import { arr, arranging, pickTab } from '@/state/arrangeStore';
import { SECTION_NAME, homeOf, tabName, type SecId } from '@/state/arrange';
import { registerCoreCommands, pickRecordings, openPicked, NO_FW } from './coreCommands';
import { Dialogs, lastUnit } from './Dialogs';
import { checkLeft } from '@/state/reopen';
import { installDrop } from './dropFiles';
import { newsAtStart } from './WhatsNew';
import { isDesktop } from '@/link/desktop';
import { LivePause, ViewLists } from './LiveView';
import { OutPart, OutNote, PopBtn, useRaise } from './popout';
import { outs, openPart, nextFrame } from '@/state/popout';
import { RecChip, TraceChips, LiveStrip } from './Legend';
import { AutoScale, BACK } from '@/state/autoscale';
import { Glide } from '@/state/glide';
import { startAgentPort } from '@/state/agent';
import { openGiven } from './openGiven';
import { drivenElsewhere, viewOnly } from '@/state/viewonly';
import { lossText } from '@/state/unitinfo';

void openGiven().catch(() => { /* an older desktop app */ });
void startAgentPort().catch(() => { /* shown in the Console tab */ });
import { installHotkeys, runCommand, titleOf, hotkeyOf, hotkeyParen } from './commands';
import { GuideHost } from './guide/Host';
import { toggleGuide } from './guide/state';
import { Toasts } from './Toasts';
import { NoticePanel } from './Notices';
import { DutSection } from './Limits';
import { TracksBtn, TrackHandles } from './Tracks';
import { weights, minPx, floorPx, plotNeed, rangeOn, rangeSize, RANGE_PX } from '@/state/trackh';
import { Fold } from './Fold';
import { PulsesPanel } from './Pulses';
import { ChecksPanel } from './Checks';
import { MarksPanel } from './MarksPanel';
import { RecMore } from './RecMore';
import { PlotMarks, checkLevels } from './PlotMarks';
import { busHeight, busRows, drawBus } from './busstrip';
import { busLive } from '@/state/buslog';
import { busOwn } from '@/state/busown';
import { busOn } from '@/state/trackh';
import { dec as busDec, port as busPort } from '@/state/logic';
import { readAs } from '@/state/logicview';
import { activeProfile } from '@/state/limits';
import { pinLevels } from '@/state/pins';
import { port as digPort } from '@/state/logic';
import { LogicPanel, logicRight } from './LogicPanel';
import { checks } from '@/state/analysis';
import { liveJump } from '@/state/view';
import '@/state/selstore';
import { sigFigs, clickClears, readParts, readText, type Quantity } from '@/state/units';
import { PortSection } from './Port';
import { PIN_COUNT } from '@/state/pins';
import { TabMenu, openTabMenu } from './TabMenu';
import { recName } from '@/state/recname';
import { ReadMenu } from './ReadMenu';
import { FaultMark } from './FaultMark';
import '@/state/lossnote';
import { registerArcRec } from './arcCommands';
import { registerPlotCommands } from './plotCommands';
import { ClockBtn, SnapBtn } from './PlotTools';
import { MarkLayer } from './MarkLayer';
import { pointer, setWindow, zoomBy } from './plotNav';
import { fitScale, followEnd, isDrag, leastHeight, NO_DATA, scaleSpan, wheelK, zoomAbout } from '@/state/plotmath';
import { withRaw } from '@/state/peakmath';
import { peakMode } from '@/state/peaks';
import { PeakBars } from './PeakBar';
import { SNAP_PX, snapper } from '@/state/snap';
import { clockOn, liveClock, plotClock } from '@/state/clock';
import { clockText } from '@/state/clocktext';
import { ArcRec } from './ArcRec';
import { arcBlocking } from '@/state/arcui';
import { PanelBoundary } from './ErrorBoundary';
import { HardwarePanel, hardwareRight, FaultsPanel, faultsRight, ActivityPanel, AccessSide, AgentBanner, DriverBanner, DisturbedBanner, FaultBanner } from './DockPanels';
import { ToolFold } from './ToolFold';
import { dialog, openMenu, showToast, themeId, openDialog, readoutLayout } from '@/state/ui';
import { BusyNote } from './BusyNote';
import { noteLive } from './viewBack';
import { LinkBanner } from './LinkBanner';
import { withPulse } from './pulseTip';
import { InstBar, InputVolts, ReadStrip, InstPanel, LeftTabs, StatsTab, TrigTab, EventsTab, Fig, modeNow } from './Readouts';
import { SideTabs, sideNames } from './SideTabs';
import { PortPanel } from './TrigPort';
import type { SideTab } from '@/state/sidetabs';
import { SequenceCenter, SeqTools, seqOpen, closeSequence, SEQ_TAB } from './Sequence';
import { BootCenter, BootDocTab, BOOT_TAB } from './BootRuns';
import { ConfirmBox } from './ConfirmBox';
import { applyUiSize } from './uiSize';
import { SelPanel, SelLayer, BatteryPanel, partsQ, partsE } from './Selections';
import { MiniRail } from './Mini';
import { Monitor } from './Monitor';
import { LogPanel } from './LogPanel';
import { monOpen, mainSel, toolSel, activeSel, selAt, viewNow, winStats } from '@/state/sel';
import { refKey, refList, refsFor, refSeries, refsHidden, withRefs, logWith, liveEdge, liveShift, alignDrag, dragRef, moveRef } from '@/state/refs';
import { yKey, yScale, yRange, yShown, isFixed } from '@/state/yscale';
import { RefPanel, RefChips } from './Refs';
import { YScaleBtn, AxisHandles } from './YScale';
import { libMini } from '@/state/ui';
import { tracks } from '@/state/view';

registerCoreCommands();
registerArcRec();
registerPlotCommands();
// A refused recording or a failed disk write: a toast, and the Activity tab keeps it.
effect(() => { const e = recError.value; if (e) showToast(e, 6000, { kind: 'error' }); });
import { Settings } from './Settings';
import { UpdatePanel } from '@/update/UpdatePanel';
import { CursorRead, WinButtons } from './PlotBar';
import { liveOwn } from '@/state/ownspan';
import { liveRelays } from '@/state/relays';
import { gapsOn, ownOn, relaysOn } from '@/state/view';
import { shownGaps } from '@/state/gapkind';
import { ZeroBtn } from './ZeroBtn';
import { tripSet, tripShown, tripSend } from '@/state/tripnote';
import { ResetBtn, recordingOpen, sinceText } from './ResetBtn';
import type { TotalQ } from '@/state/tally';
import { Phone, PhoneHead, PhonePlotBtn, phoneOn } from './Phone';
import { zeroAt, zeroBusy, zeroDrift, settling } from '@/state/zero';
import { linkName } from '@/link/name';

const RANGES = ['LOW', 'MID', 'HIGH'];


/** The live window, typed: "350 ms", "45 s", "3 min", "2 h". Enter sets it, Escape puts it back. */

const v4 = (v: number | null) => (v === null || !isFinite(v) ? '' : v.toFixed(4));

/** A number field that sends one SCPI command on Enter. Wheel or Up/Down step the last digit, Shift ten times more.
 *  `cmd` null: the firmware has no command for it, shows `hint` greyed. */
function Fld({ value, unit: u, cmd, scale = 1, hint, digits = 3, min = 0, max = Infinity, dis, send: as = (v: number) => v }: { value: number | null; unit: string; cmd: string | null; scale?: number; hint?: string; digits?: number; min?: number; max?: number; dis?: string; /** The value the unit is sent for the one typed. */ send?: (v: number) => number }) {
  const shown = value === null ? '' : (value * scale).toFixed(digits);
  const [txt, setTxt] = useState(shown);
  const [edit, setEdit] = useState(false);
  const tmr = useRef(0);
  useEffect(() => { if (!edit) setTxt(shown); }, [shown, edit]);
  const off = !cmd || !!locked.value || !!dis;
  const put = (v: number) => {
    if (!cmd) return;
    void send(`${cmd} ${+as(v / scale).toPrecision(9)}`).then(refresh).catch(() => undefined);
  };
  const stepBy = (dir: number, big: boolean) => {
    const cur = num(txt);
    if (off || !isFinite(cur)) return;
    const nv = Math.min(max * scale, Math.max(min * scale, +(cur + dir * Math.pow(10, -digits) * (big ? 10 : 1)).toFixed(digits)));
    setTxt(nv.toFixed(digits));
    clearTimeout(tmr.current);
    tmr.current = window.setTimeout(() => put(nv), 250);
  };
  return (
    <span class="fld" title={dis ?? (!cmd ? NO_FW : link.value ? locked.value : undefined)}>
      <input ref={named} value={txt} placeholder={hint} disabled={off}
        onFocus={() => setEdit(true)} onBlur={() => setEdit(false)}
        onInput={e => setTxt((e.target as HTMLInputElement).value)}
        onWheel={e => { if (off) return; e.preventDefault(); stepBy(e.deltaY < 0 ? 1 : -1, e.shiftKey); }}
        onKeyDown={e => {
          if (e.key === 'Escape') { setTxt(shown); (e.target as HTMLInputElement).blur(); }
          if (e.key === 'ArrowUp' || e.key === 'ArrowDown') { e.preventDefault(); stepBy(e.key === 'ArrowUp' ? 1 : -1, e.shiftKey); }
          if (e.key !== 'Enter' || !cmd) return;
          if (txt === shown && shown) { (e.target as HTMLInputElement).blur(); return; } // not changed: the field may show fewer digits than are set
          const v = numIn(txt, u);
          if (!isFinite(v)) { showToast(`Not a number: ${txt}. Type a value in ${u}.`, 4000, { kind: 'error' }); return; }
          if (v / scale < min * (1 - 1e-9) || v / scale > max * (1 + 1e-9)) { showToast(`Out of range: ${+(min * scale).toFixed(3)} to ${+(max * scale).toFixed(3)} ${u}.`, 4000, { kind: 'error' }); return; }
          put(v); (e.target as HTMLInputElement).blur();
        }} />
      <u>{u}</u>
    </span>
  );
}


function ToolBar() {
  const r = readout.value, u = unit.value, l = link.value, slim = readoutLayout.value !== 'C';
  const nodev = !l, out = u.output === true, fault = trips.value.length > 0 && !out;   // a fault never keeps the output from going off
  const lock = outLock(), blocked = nodev || fault || !!lock;
  const m = modeNow(), state = nodev ? 'No instrument' : fault ? 'Fault' : out ? folded.value ? 'Folded' : `On, ${m ?? 'CV'}` : 'Off';
  return (
    <ToolFold>
      <div class="tg" data-prio="0">
        <button class={`run ${blocked ? 'blocked' : ''}`} disabled={blocked} title={nodev ? 'No instrument. Connect first.' : lock ?? (fault ? 'Clear the fault first.' : out ? `Output off${hotkeyParen('unit.output')}` : 'Output on')}
          onClick={() => runCommand(out ? 'unit.output' : 'unit.outputOn')}>
          <Ico n="power" />{out ? 'Output off' : 'Output on'}
        </button>
        <span class={`statepill ${nodev ? '' : fault ? 'errp' : out ? 'okp' : ''}`}>
          <span class={`dot ${nodev ? 'off' : fault ? 'err' : out ? '' : 'off'}`}></span>{state}
        </span>
      </div>
      {!slim && <div class="tg" data-prio="1">
        <div class="read"><small>Set</small><Fld value={u.setV} unit="V" cmd="VOLT" digits={4} max={V_MAX} /></div>
        <div class="read"><small>Limit</small><Fld value={u.limitA} unit="mA" cmd="CURR:LIM" scale={1000} digits={1} max={I_MAX} /></div>
      </div>}
      {!slim && <div class="tg" data-prio="4">
        <div class="read" style="min-width:96px"><small>Voltage</small><span class="figure">{nodev ? '-' : voltText(r.volts)}</span></div>
        <div class="read" style="min-width:96px"><small>Current</small><span class="figure">{nodev ? '-' : readText(r.amps, 'A', 3, readAvg.value, r.fine)}</span></div>
      </div>}
      <div class="tg" data-prio="3">
        <span class="lab" style="margin-right:2px">Range</span><InputVolts />
        <div class="seg">
          <button class={u.rangeAuto !== false ? 'on' : ''} disabled={!!locked.value} title={titleOf('range.auto')} onClick={() => runCommand('range.auto')}>Auto</button>
          <button class={u.rangeAuto === false && (rangeKept.value >= 0 ? rangeKept.value : r.range) === 0 ? 'on' : ''} disabled={!!locked.value} title={titleOf('range.low')} onClick={() => runCommand('range.low')}>Low</button>
          <button class={u.rangeAuto === false && (rangeKept.value >= 0 ? rangeKept.value : r.range) === 1 ? 'on' : ''} disabled={!!locked.value} title={titleOf('range.mid')} onClick={() => runCommand('range.mid')}>Mid</button>
          <button class={u.rangeAuto === false && (rangeKept.value >= 0 ? rangeKept.value : r.range) === 2 ? 'on' : ''} disabled={!!locked.value} title={titleOf('range.high')} onClick={() => runCommand('range.high')}>High</button>
        </div>
      </div>
      <div class="tg" data-prio="5">
        <ZeroBtn />
      </div>
      <div class="tg" data-prio="2" style="border-right:0">
        <RecGroup />
      </div>
      <span class="tool-gap"></span>
      <ToolBtns />
      <PopBtn part="bar" cls="tbn ic" />
    </ToolFold>
  );
}

/** Trigger, export and settings: on the toolbar, and in the instrument bar of readouts C. */
function ToolBtns() {
  return (
    <>
      <button class={`tbn ${trigState.value !== 'off' ? 'on' : ''}`} data-prio="6" title="Trigger settings" onClick={() => { showTrigger(); }}><Ico n="cursor" />Trigger<b>{trigLabel()}</b></button>
      <button class={`tbn ${monOpen.value ? 'on' : ''}`} data-prio="6" title={titleOf('view.monitor')} aria-pressed={monOpen.value} onClick={() => runCommand('view.monitor')}><Ico n="monitor" /><span class="monl">Monitor</span></button>
      <button class="tbn" data-prio="6" title={titleOf('file.export')} disabled={activeTab.value === 0} onClick={() => runCommand('file.export')}><Ico n="download" />Export</button>
      <button class="tbn" data-prio="6" title={titleOf('settings')} onClick={() => (settingsPage.value = 'Output')}><Ico n="setup" />Settings</button>
    </>
  );
}

/** Record: raw stream to disk, timed or until stopped. F5 starts and stops. */
function RecGroup() {
  const on = !!rec.value, l = link.value;
  const secsSet = Math.min(recLength.value, recMax(recRate.value));
  const [txt, setTxt] = useState(span(secsSet));
  useEffect(() => setTxt(span(secsSet)), [secsSet]);
  const secs = on ? (Date.now() - rec.value!.started) / 1000 : 0, rate = on ? rec.value!.rate : recRate.value;
  return (
    <div class={`recgrp ${on ? 'on' : ''}`} title={recError.value ?? undefined}>
      <span class="part" style="cursor:pointer" onClick={() => { if (!on) { recMode.value = recMode.value === 'timed' ? 'manual' : 'timed'; localStorage.setItem('pa.recMode', recMode.value); } }}>
        <span class="dd">{recMode.value === 'timed' ? 'Timed' : 'Until stopped'}</span>
        {recMode.value === 'timed' && (
          <input class="recl" aria-label="Recording time" value={txt} disabled={on} title={on ? 'Recording.' : 'Recording time'} onClick={e => e.stopPropagation()}
            onInput={e => setTxt((e.target as HTMLInputElement).value)}
            onKeyDown={e => {
              if (e.key !== 'Enter') return;
              const v = parseSpan(txt);
              if (isFinite(v) && v > 0) { recLength.value = Math.min(recMax(recRate.value), v); localStorage.setItem('pa.recLength', String(recLength.value)); (e.target as HTMLInputElement).blur(); }
              else setTxt(span(secsSet));
            }} onBlur={() => setTxt(span(Math.min(recLength.peek(), recMax(recRate.peek()))))} />
        )}
      </span>
      <span class="part recrate" style={`border-left:1px solid var(--rule)${on ? '' : ';cursor:pointer'}`} title={rateHint(rate)} onClick={() => { if (!on) setRecRate(REC_RATES[(REC_RATES.indexOf(rate) + 1) % REC_RATES.length]); }}>
        <span class="lbl">Rate</span><b class={on ? '' : 'dd'}>{rateName(rate)}</b></span>
      <span class="part recsaved" style="border-left:1px solid var(--rule)">{on ? <>Saved <b>{(rec.value!.bytes / 1e6).toFixed(1)} MB</b></> : <>Avg <b>{rate ? 'Mean' : 'Off'}</b></>}</span>
      <button class="go" disabled={!l && !on} title={titleOf('rec.toggle')} onClick={() => (on ? stopRecording() : startRecording())}>
        <Ico n="rec" />{on ? `Stop ${hms(secs)}` : 'Record'}{hotkeyOf('rec.toggle') && <kbd>{hotkeyOf('rec.toggle')}</kbd>}
      </button>
      {!on && <RecMore />}
    </div>
  );
}


interface SecCtx { stats: ReturnType<typeof windowCols>['stats'] | null; winLabel: string; onJump: (t: number) => void }

function InstSection({ card = false }: { card?: boolean }) {
  const u = unit.value, l = link.value, nd = !l;
  const where = l ? (l.kind === 'demo' ? 'Demo, no unit' : l.kind === 'device' || linkName(l.where) === 'USB' ? `${linkName(l.where)} · ${l.where}` : `Ethernet · ${u.address || l.where}`) : '';
  if (card) return <div class="kcard"><h4 class="nm">{nd ? 'No instrument' : `${u.model || 'PowerAnalyzer'} ${u.serial ?? ''}`}<span class={nd ? '' : 'okt'}>{nd ? 'Not connected' : 'Connected'}</span></h4><div class="kv"><span>Link</span><b>{nd ? linkError.value ?? 'Connecting' : where}</b><span>Firmware</span><b>{nd ? '-' : u.firmware || '-'}</b></div></div>;
  return (
    <div class="sec"><h3>Instrument<span class="r"><span class="pill sm"><i class={nd ? 'off' : ''}></i>{nd ? 'Not connected' : 'Connected'}</span></span></h3>
      {nd
        ? <div class="devcard"><span class="nm">No instrument</span><span></span><span class="sub">{linkError.value ?? 'Connecting'}</span></div>
        : <div class="devcard"><span class="nm">{u.model || 'PowerAnalyzer'}{u.serial ? ` ${u.serial}` : ''}</span><span></span>
          <span class="sub">{where}</span><span class="sub"></span>
          <span class="sub">{u.firmware ? `Firmware ${u.firmware}` : ''}</span><span class="sub"></span></div>}
    </div>
  );
}

/** One section, in whichever pane the layout puts it (`col` null: the bottom dock). */
function Section({ id, col, c }: { id: SecId; col: 'left' | 'right' | null; c: SecCtx }) {
  const u = unit.value, of = tabs.value.some(t => t.id === activeTab.value) ? activeTab.value : 0;
  switch (id) {
    case 'instrument': return <InstSection />;
    case 'device': return <Fold id="device" name="Device" sum={dutSum()} open={false}><DutSection /></Fold>;
    case 'relays': return <Fold id="relays" name="Relays" sum={u.output === null ? '-' : u.output ? 'Output closed' : 'Output open'}>
      <RelayRows />
      </Fold>;
    case 'range': return <Fold id="range" name="Auto-range" sum={rangeText()} open={false}>
      <div class="sec"><h3>Auto-range</h3>
        <div class="frow"><span>LOW up to</span><Fld value={extNum('CURR:RANG:LOW')} unit="µA" scale={1e6} digits={0} min={rangeEnds.value.low[0]} max={rangeEnds.value.low[1]} cmd="CURR:RANG:LOW" dis={noSet('ARANGE')} hint="-" /></div>
        <div class="frow"><span>MID up to</span><Fld value={extNum('CURR:RANG:MID')} unit="mA" scale={1e3} digits={0} min={rangeEnds.value.mid[0]} max={rangeEnds.value.mid[1]} cmd="CURR:RANG:MID" dis={noSet('ARANGE')} hint="-" /></div>
      </div>
      </Fold>;
    case 'port': return <Fold id="port" name="Logic pins" sum={digPort.value ? digPort.value.on ? 'On' : 'Off' : pinLevels.value ? `${PIN_COUNT} in` : 'No data yet'} open={false}><PortSection /></Fold>;
    case 'stats': return <LeftTabs stats={c.stats} winLabel={c.winLabel} onJump={c.onJump} />;
    case 'selections': return <SelPanel shown={of} />;
    case 'readings': return <ReadingsPanel stats={c.stats} winLabel={c.winLabel} />;
    case 'totals': return <TotalsPanel />;
    case 'battlife': return <BatteryPanel shown={of} />;
    case 'prot': return <ProtPanel sec={col === 'left'} />;
    case 'pulses': return <PulsesPanel side />;
  }
}

/** What a side tab holds. */
function SideBody({ t, c }: { t: SideTab; c: SecCtx }) {
  const u = unit.value, cap = tabs.value.find(x => x.id === activeTab.value) ?? null, of = cap?.id ?? 0, nd = !link.value, s = c.stats;
  switch (t) {
    case 'Output': return <RelayRows />;
    case 'Ranges': {
      const lo = extNum('CURR:RANG:LOW'), mid = extNum('CURR:RANG:MID'), at = (v: number | null, d: number) => Math.min(95, Math.max(5, (Math.log10(v && v > 0 ? v : d) + 6) / 6.477 * 100)), a = at(lo, 4e-4), b = at(mid, 4e-2);
      return <>
        <div class="kcard"><h4>Range<span>{nd ? '-' : u.rangeAuto === false ? 'Fixed' : 'Auto'}</span></h4>
          <div class="krng">{RANGES.map((n, i) => <i key={n} class={!nd && readout.value.range === i ? 'now' : ''} style={`flex:${[a, b - a, 100 - b][i]};background:var(--range-${['low', 'mid', 'high'][i]})`}>{n}</i>)}</div>
          <div class="kends"><span>1 µA</span><span style={`left:${a}%`}>{lo ? eng(lo, 'A', 3).replace(/\.0+(?= )/, '') : ''}</span><span style={`left:${b}%`}>{mid ? eng(mid, 'A', 3).replace(/\.0+(?= )/, '') : ''}</span><span>3 A</span></div></div>
        <div class="frow"><span>LOW up to</span><Fld value={lo} unit="µA" scale={1e6} digits={0} min={rangeEnds.value.low[0]} max={rangeEnds.value.low[1]} cmd="CURR:RANG:LOW" dis={noSet('ARANGE')} hint="-" /></div>
        <div class="frow"><span>MID up to</span><Fld value={mid} unit="mA" scale={1e3} digits={0} min={rangeEnds.value.mid[0]} max={rangeEnds.value.mid[1]} cmd="CURR:RANG:MID" dis={noSet('ARANGE')} hint="-" /></div></>;
    }
    case 'Limits': {
      const fl = faultList.value, v = nd || !s ? NaN : s.v[2], a = nd || !s ? NaN : s.a[2], oc = extNum('CURR:PROT'), lim = u.limitA ? u.limitA : oc !== null && tripSet('I', oc) ? oc : null;
      const bar = (n: string, x: number, of: number | null, unitOf: 'V' | 'A', c: string, lab: string) => { const p = of ? Math.min(100, Math.max(0, x / of * 100)) : 0; return <div class="kmeter"><div><span>{n}</span><b>{isFinite(x) ? readText(x, unitOf, 4, undefined, s?.fine) : '-'}</b></div><i><em style={`width:${isFinite(p) ? p : 0}%;background:${p >= 98 ? 'var(--danger)' : c}`} /></i><small>{of ? `${lab} ${eng(of, unitOf, 4)}` : 'No limit'}</small></div>; };
      return <><div class="kcard"><h4>Highest, last {c.winLabel}<span class={nd ? '' : fl.length ? 'err' : 'okt'}>{nd ? '-' : fl.length ? fl.map(f => `${f.name}, ${f.code}`).join(', ') : u.faults === null ? '-' : 'No faults'}</span></h4>
        {bar('Voltage', v, u.ovp !== null && tripSet('V', u.ovp) ? u.ovp : null, 'V', 'var(--tr1)', 'Trip')}{bar('Current', a, lim, 'A', 'var(--tr2)', u.limitA ? 'Limit' : 'Trip')}</div><ProtPanel rows /></>;
    }
    case 'Unit': return <><InstSection card /><DutSection /></>;
    case 'Statistics': return <StatsTab stats={c.stats} winLabel={c.winLabel} />;
    case 'Trigger': return <TrigTab />;
    case 'Port': return <PortPanel />;
    case 'Events': return <EventsTab onJump={c.onJump} />;
    case 'Pins': return <PortSection />;
    case 'Record': return cap ? <ReviewPanels tab={cap} bare /> : null;
    case 'Pulses': return <PulsesPanel side />;
    case 'Battery': return <BatteryPanel shown={of} />;
    case 'Active/Sleep': return <BatteryPanel shown={of} hand />;
    case 'Totals': return <TotalsPanel />;
    case 'Readings': return <ReadingsPanel stats={c.stats} winLabel={c.winLabel} />;
    default: return <SelPanel shown={of} />;
  }
}

function LeftPane({ head, buttons, stats, winLabel, onJump }: { head?: ComponentChildren; buttons?: ComponentChildren } & SecCtx) {
  if (!arranging.value) return <div class="lib tabbed">{head}<SideTabs right={false} buttons={buttons} body={t => <SideBody t={t} c={{ stats, winLabel, onJump }} />} /></div>;
  return (
    <div class="lib">{head}<div class="lbody" data-zone="left">
      <Column col="left" part={id => <Section id={id} col="left" c={{ stats, winLabel, onJump }} />} />
    </div></div>
  );
}

/** The folded Device line. */
function dutSum() {
  const p = activeProfile.value;
  const l = [p?.maxV != null ? eng(p.maxV, 'V', 3) : '', p?.maxA != null ? eng(p.maxA, 'A', 3) : ''].filter(Boolean).join(', ');
  return l || 'No limits';
}

function ReadingsPanel({ stats, winLabel }: { stats: SecCtx['stats']; winLabel: string }) {
  const r = readout.value, u = unit.value, nd = !link.value;
  if (readoutLayout.value === 'C') return null;
  const big = readoutLayout.value === 'A' ? null : true;
  const [vn, vu] = nd ? ['-', ''] : voltParts(r.volts);
  const [an, au] = nd ? ['-', ''] : readParts(r.amps, 'A', 3, readAvg.value, r.fine);
  const [pn, pu] = nd ? ['-', ''] : wattParts(r.watts, 4, r.fine);
  const s = stats, f = (v: number, q: Quantity, d: number) => (nd || !s || !isFinite(v) ? '-' : readText(v, q, d, undefined, s.fine));
  return (
    <div class="panel"><h2>Readings<span class="r"><span class={`dot ${nd || !u.output ? 'off' : ''}`}></span>{nd ? 'No instrument' : u.output ? 'Live' : 'Output off'}</span></h2>
      {big && <><div class="insp-read">
        <div class="stat"><small>Voltage</small><div class="big">{vn}{vu && <u>{vu}</u>}</div><div class="sub">Set {v4(u.setV) || '-'}</div></div>
        <div class="stat"><small>Current</small><div class="big">{an}{au && <u>{au}</u>}</div><div class="sub">Limit {u.limitA === null ? '-' : u.limitA === 0 ? 'not set' : eng(u.limitA, 'A', 3)}</div></div>
        <div class="stat"><small>Power</small><div class="big">{pn}{pu && <u>{pu}</u>}</div><div class="sub">Range {RANGES[r.range] ?? '-'}</div></div>
      </div>
      <div style="height:12px"></div></>}
      <table class="meas"><tbody>
        <tr><th>Last {winLabel}</th><th>Mean</th><th>Min</th><th>Max</th></tr>
        <tr><td><i class="sw" style="background:var(--tr2)"></i>I</td><td>{f(s?.a[0] ?? NaN, 'A', 4)}</td><td>{f(s?.a[1] ?? NaN, 'A', 3)}</td><td>{f(s?.a[2] ?? NaN, 'A', 4)}</td></tr>
        <tr><td><i class="sw" style="background:var(--tr1)"></i>V</td><td>{f(s?.v[0] ?? NaN, 'V', 5)}</td><td>{f(s?.v[1] ?? NaN, 'V', 5)}</td><td>{f(s?.v[2] ?? NaN, 'V', 5)}</td></tr>
        <tr><td><i class="sw" style="background:var(--tr3)"></i>P</td><td>{f(s?.p[0] ?? NaN, 'W', 4)}</td><td>{f(s?.p[1] ?? NaN, 'W', 3)}</td><td>{f(s?.p[2] ?? NaN, 'W', 4)}</td></tr>
      </tbody></table>
    </div>
  );
}

/** Over the tabs of the right pane, while there is something: references and a battery that runs. */
const RightOver = ({ meanA }: { meanA: number }) => <div class="sover"><RefPanel shown={tabs.value.some(t => t.id === activeTab.value) ? activeTab.value : 0} /><BatteryRun meanA={meanA} /></div>;
function RightPane({ stats, winLabel, head, buttons, onJump }: { head?: ComponentChildren; buttons?: ComponentChildren } & SecCtx) {
  if (!arranging.value && readoutLayout.value !== 'B') return <div class="side tabbed">{head}<SideTabs right buttons={buttons} over={<RightOver meanA={stats?.a[0] ?? NaN} />} body={t => <SideBody t={t} c={{ stats, winLabel, onJump }} />} /></div>;
  const own = <><RefPanel shown={0} /><BatteryRun meanA={stats?.a[0] ?? NaN} /><Column col="right" part={id => <Section id={id} col="right" c={{ stats, winLabel, onJump }} />} /></>;
  if (readoutLayout.value === 'B') return <InstPanel stats={stats} head={head} winLabel={winLabel} totals={<div class="zonebox" data-zone="right">{own}</div>} />;
  return <div class="side">{head}<div class="sbody" data-zone="right">{own}</div></div>;
}

/** Under a recording's panels: the sections moved to the right pane, and Protection. */
function ReviewMore({ c }: { c: SecCtx }) {
  if (arranging.value) return <div class="zonebox" data-zone="right"><Column col="right" part={() => null} /></div>;
  const ids = columnIds('right').filter(id => id === 'prot' || homeOf(id, readoutLayout.value) === 'left');
  return <>{ids.map(id => homeOf(id, readoutLayout.value) === 'right' ? <Section key={id} id={id} col="right" c={c} /> : <div key={id} class="lsec"><Section id={id} col="right" c={c} /></div>)}</>;
}

function TotalsPanel() {
  const nd = !link.value, at = totalsAt.value.at;
  // Hold freezes the figures on screen, marked with their time. The unit and the totals keep counting.
  const [held, setHeld] = useState<{ r: typeof readout.value; at: number } | null>(null);
  useEffect(() => setHeld(null), [link.value, at]);
  const r = held?.r ?? readout.value, now = held?.at ?? Date.now();
  const [qn, qu] = nd ? ['-', ''] : partsQ(r.coulombs, sigFigs.value);
  const [en, eu] = nd ? ['-', ''] : partsE(r.joules, sigFigs.value);
  const meanS = (now - at.mean) / 1000;
  const card = (k: TotalQ, name: string, v: string, cls = 'kmid') => <div class="kcard"><h4>{name}<ResetBtn tip={`Reset ${name.toLowerCase()}`} run={() => resetTotal1(k)} /></h4><Fig v={v} cls={cls} />{!nd && <small class="ksince">{sinceText(at[k])}</small>}</div>;
  return (
    <div class="panel"><h2>Totals<span class="r">{nd ? '' : held ? `held at ${new Date(held.at).toTimeString().slice(0, 8)}` : faultLive.value ? 'stopped by the fault' : ''}</span></h2>
      <div class="kgrid">{card('charge', 'Charge', `${qn} ${qu}`.trim(), 'kmid xl')}{card('energy', 'Energy', `${en} ${eu}`.trim(), 'kmid xl')}
        {card('mean', 'Mean current', nd || !(meanS > 0) ? '-' : readText(r.meanQ / meanS, 'A', 4))}{card('time', 'Run time', nd ? '-' : hms(Math.max(0, now - at.time) / 1000))}</div>
      <div style="margin-top:12px;display:flex;gap:8px">{!recordingOpen() && <button class="btn2 sm" disabled={nd} onClick={resetTotals}><Ico n="reset" />Reset all</button>}<button class={`btn2 sm ${held ? 'on' : ''}`} aria-pressed={!!held} disabled={nd} onClick={() => setHeld(held ? null : { r: readout.value, at: Date.now() })}>{held ? 'Resume' : 'Hold'}</button></div>
    </div>
  );
}

/** Protection limits: in the right pane, or at the bottom of the left pane in readouts B. */
export function ProtPanel({ sec = false, rows = false }: { sec?: boolean; /** Only the settings. */ rows?: boolean }) {
  const u = unit.value, nd = !link.value, trip = extNum('CURR:PROT');
  const fl = faultList.value, fault = fl.length ? fl.map(f => `${f.name}, ${f.code}`).join(', ') : null;
  const body = <>
    {!sec && !rows && <div class="kv"><span>Faults</span>{nd ? <b>-</b> : fault ? <b class="err">{fault}</b> : u.faults === null ? <b>-</b> : <b class="ok">None</b>}</div>}
    <div class="frow" title="0: not set."><span>Over-voltage trip</span><Fld value={u.ovp === null ? null : tripShown('V', u.ovp)} unit="V" cmd="VOLT:PROT" digits={3} send={v => tripSend('V', v)} /></div>
    <div class="frow" title="0: not set."><span>Over-current trip</span><Fld value={trip === null ? null : tripShown('I', trip)} unit="mA" scale={1e3} digits={1} cmd="CURR:PROT" dis={noSet('PROT')} hint="-" send={v => tripSend('I', v)} /></div>
    <div class="frow"><span>Trip delay</span><Fld value={extNum('CURR:PROT:DEL')} unit="ms" scale={1e3} digits={digitsOf((extNum('CURR:PROT:DEL') ?? 0) * 1e3, 0)} cmd="CURR:PROT:DEL" dis={noSet('PROT')} hint="-" /></div>
    <div class="frow" title={noSet('PROT')}><span>Short guard</span><button class={`tog ${ext.value['OUTP:PROT:SHOR'] === '1' ? 'on' : ''}`} role="switch" aria-checked={ext.value['OUTP:PROT:SHOR'] === '1'} aria-label="Short guard" disabled={!!noSet('PROT')}
      onClick={() => void send(`OUTP:PROT:SHOR ${ext.value['OUTP:PROT:SHOR'] === '1' ? 'OFF' : 'ON'}`)}></button></div>
    <div class="frow"><span>LDO power limit</span><Fld value={extNum('POW:LIM')} unit="W" digits={1} cmd="POW:LIM" dis={noSet('PROT')} hint="-" /></div>
  </>;
  if (rows) return body;
  return sec
    ? <div class="sec"><h3>Protection<span class="r"><span class="pill sm"><i class={nd ? 'off' : fault ? 'err' : ''}></i>{nd ? '-' : fault ?? 'No faults'}</span></span></h3>{body}</div>
    : <div class="panel prot"><h2>Protection</h2>{body}</div>;
}

/** Zeroed or not, with the drift read while the output is off. */
function ZeroMark() {
  const z = zeroAt.value, d = zeroDrift.value;
  const tip = d !== null ? 'Reading with the output off. Zero the current.' : z ? `Zeroed at ${new Date(z.at).toTimeString().slice(0, 8)}` : 'No zero for this voltage and range.';
  return <span title={tip}>Zero <b class="fx" style={`min-width:74px${d !== null ? ';color:var(--warn)' : ''}`}>{!link.value ? '-' : zeroBusy.value ? 'Zeroing' : d !== null ? `${eng(d, 'A', 3)} off` : z ? 'Zeroed' : 'Not zeroed'}</b></span>;
}

/** Lost: what the unit says about it, when it does. */
const lossTip = () => {
  const l = losses.value, s = counters.value.away, away = s >= 0.05 ? ` Unit away for ${span(s)}, not counted.` : '';
  return (l?.length ? `Samples lost since connecting. ${lossText(l.slice(0, 2))}.` : 'Samples lost on the way to the app.') + away;
};
function StatusBar() {
  const l = link.value, c = counters.value, r = readout.value;
  const rt = rates.value;
  const nf = faultList.value.length;
  const kind = l ? (l.kind === 'demo' ? 'Demo' : linkName(l.where)) : linkLost.value ? 'Reconnecting' : 'None';
  return (
    <div class="status" role="status">
      <span title={l ? `Link to ${l.where}` : 'No instrument. Instrument > Connect.'}>Link <b>{kind}{l && viewOnly.value ? ', view only' : drivenElsewhere.value ? ', reading only' : ''}</b></span>
      <span title="Stream bytes per second">Stream <b class="fx" style="min-width:58px">{l ? `${(rt.bytes / 1e6).toFixed(2)} MB/s` : '-'}</b></span>
      <span class="opt" title="Rate of the live plot. The same at every zoom.">Live <b>{liveRate.value >= 1000 ? `${liveRate.value / 1000} k` : `${liveRate.value} `}SPS {liveAvg.value === 2 ? 'min/max' : liveAvg.value === 1 ? 'mean' : 'every point'}</b></span>
      <span class="opt" title="What a recording saves">Record <b>{recRate.value ? `${recRate.value >= 1000 ? `${recRate.value / 1000} k` : recRate.value} means/s` : '400 kSPS'}</b></span>
      <span class="opt" title="Live history held">Buffer <b class="fx" style="min-width:32px">{Math.round(bufferFill() * 100)} %</b></span>
      <span title={lossTip()}>Lost <b style={c.lost ? 'color:var(--danger)' : ''}>{count(c.lost)}</b></span>
      <span title="Samples the unit skipped while setting the output voltage">Skipped <b style={c.drop ? 'color:var(--warn)' : ''}>{count(c.drop)}</b></span>
      {gapsOn.value && <span class="opt" title="Range changes, zero and supply checks. Nothing lost.">Not measured <b>{count(c.blank)}</b></span>}
      <span title="Current range now">Range <b class="fx" style="min-width:28px">{l ? RANGES[r.range] ?? '-' : '-'}</b></span>
      <ZeroMark />
      {settling.value && <span title="5 s after a voltage step">Voltage <b style="color:var(--warn)">Settling</b></span>}
      {l && uncorrected.value && <span title="No calibration applied">Readings <b style="color:var(--danger)">Uncorrected</b></span>}
      <button class={`sbtn ${nf ? 'bad' : ''}`} title={nf ? 'Show faults' : 'No faults'} onClick={() => showDockTab('Faults')}>
        Faults <b>{!l ? '-' : nf ? <span class="pillc">{nf}</span> : 'none'}</b></button>
      <span class="opt" title="Screen frames per second">Render <b class="fx" style="min-width:42px">{Math.round(rt.fps)} fps</b></span>
      <span class="right"><span>{__PA_DEVICE__ ? 'Web app' : 'App'} {__PA_VERSION__}</span>
        <button class="sbtn f1" title="Guide. F1 explains what the pointer is on." onClick={toggleGuide}><kbd>F1</kbd>help</button></span>
    </div>
  );
}

/** Live cursors A and B in the legend: the span, and the mean current, mean power and charge over every row in it
 *  (each row the mean of its raw samples). Counted again four times a second, not per frame. */

const showDockTab = (t: DockTab) => { showDock(t); if (outs.value.dock) openPart('dock'); };

/** What moves with the live plot: selections, the voltage line, pulse marks. Follows every frame. */
function LiveMarks({ cv, at }: { cv: HTMLCanvasElement | null; at: { current: { t0: number; t1: number } | null } }) {
  frameTick.value;
  const t0 = at.current?.t0 ?? 0, t1 = at.current?.t1 ?? 0;
  return <><SelLayer cv={cv} tab={0} t0={t0} t1={t1} /><MarkLayer cv={cv} tab={0} t0={t0} t1={t1} /><PlotVolt cv={cv} /><PlotMarks cv={cv} tab={0} t0={t0} t1={t1} /><FaultMark cv={cv} t0={t0} t1={t1} /><PeakBars cv={cv} onWindow={(a, b) => { liveJump.value = { t1: b, w: b - a }; }} /></>;
}

/** Everything said on the logic port, listened to or by the unit itself. */
const busMsgs = computed(() => (busOwn.value.length ? [...busLive.value.msgs, ...busOwn.value].sort((a, b) => a.t0 - b.t0) : busLive.value.msgs));
const busShown = computed(() => busOn.value && (busMsgs.value.length > 0 || (!!busPort.value?.on && (busPort.value.listen !== 'OFF' || busPort.value.mode !== 'OFF'))));
const busLanes = computed(() => { const p = busPort.value, now = p?.on ? (p.listen !== 'OFF' ? readAs(busDec.value, p.listen) : p.mode) : 'OFF'; return busRows(busMsgs.value, now === 'OFF' ? undefined : now); });
/** A number for each new list: the kept picture of the plot is of one. */
let busSeen: unknown = null, busN = 0;
const busRev = (m: unknown) => { if (m !== busSeen) { busSeen = m; busN++; } return busN; };

/** The history strip shows when the tracks fit without scrolling beside it. */
const STRIP_H = 46; let stripOn = true;
const stripRoom = (need: number, h: number) => (stripOn = !h || need + STRIP_H <= h + (stripOn ? STRIP_H : 0) + 0.5);

export function App() {
  const main = useRef<HTMLCanvasElement>(null);
  const scales = useRef<{ key: string; s: Record<string, AutoScale>; back: ReturnType<typeof windowCols> | null; at: number }>({ key: '', s: {}, back: null, at: 0 });
  const msize = useCanvasSize(main);
  // Track heights: the plot's own box, and the height the shown tracks need at their least size (scrolls when more)
  const plotEl = useRef<HTMLDivElement>(null);
  const psize = useCanvasSize(plotEl as never);
  const wt = weights.value, shownTr = (['I', 'V', 'P'] as const).filter(k => tracks.value[k]);
  const rangeH = RANGE_PX[rangeSize.value];
  const fixedH = plotFixed(shownTr.length, rangeOn.value, true, rangeH, busShown.value ? busHeight(busLanes.value) : 0), lowest = psize.h > 0 ? floorPx(psize.h, fixedH, shownTr.map(k => wt[k]), minPx.value) : minPx.value;
  const need = psize.h > 0 ? plotNeed(psize.h, fixedH, shownTr.map(k => wt[k]), lowest) : null;
  // what the tracks need at the set least height, for the fit of the panes
  const least = plotNeed(0, fixedH, shownTr.map(k => wt[k]), floorPx(0, fixedH, shownTr.map(k => wt[k]), minPx.value)).height;
  useEffect(() => { const h = headSize.peek(), v = Math.ceil(least); if (v > 0 && h.plot !== v) headSize.value = { ...h, plot: v }; }, [least]);
  // The pointer draws the plot, not the page: as state it rendered the whole app again with every move.
  const hover = useRef<[number, number] | null>(null), hoverDue = useRef(false);
  const setHov = (at: [number, number] | null) => { hover.current = at; if (hoverDue.current) return; hoverDue.current = true; nextFrame(() => { hoverDue.current = false; paint.current(); }); };
  const heldT1 = useRef(0);
  const tip = useRef<HTMLDivElement>(null);
  const [box, setBox] = useState<[number, number, number, number] | null>(null);
  const [ctx, setCtx] = useState<{ x: number; y: number; px: number } | null>(null);
  useEffect(() => installHotkeys(() => !!dialog.value || !!openMenu.value || !!settingsPage.value || arcBlocking.value), []);
  useEffect(() => { applyUiSize(); installDrop(); void checkLeft().then(newsAtStart); }, []);
  // Browser and the unit's page: leaving while a recording runs asks first (the desktop app asks in Rust).
  useEffect(() => {
    if (isDesktop()) return;
    const ask = (e: BeforeUnloadEvent) => { if (rec.value) { e.preventDefault(); e.returnValue = ''; } };
    addEventListener('beforeunload', ask);
    return () => removeEventListener('beforeunload', ask);
  }, []);
  const [stats, setStats] = useState<ReturnType<typeof windowCols>['stats'] | null>(null);

  useEffect(() => {
    const q = new URLSearchParams(location.search);
    const target = q.has('demo') || q.has('unit') || __PA_DEVICE__ ? undefined : lastUnit();
    const named = target ?? (q.has('demo') ? undefined : q.get('unit') ?? (__PA_DEVICE__ ? location.host : undefined));
    start(target).then(ok => {
      if (!ok && named && named !== 'demo') void reconnect(named);
      if (link.value) { void refresh(); startPoll(); }
    });
  }, []);

  // One draw per screen frame, from the rows the engine handed over this frame. The static layer is cached under a key
  // of everything it shows: while held, a pointer move only copies it and draws the crosshair (BetterSPICE baseCv).
  // The interface itself renders when a figure changes, 10 times a second, not with every frame.
  const glide = useRef({ I: new Glide(), L: new Glide(), V: new Glide(), P: new Glide() });
  const paint = useRef<() => void>(() => {}), statAt = useRef<unknown>(null);
  paint.current = () => {
    const cv = main.current, tick = frameTick.peek(), hov = hover.current;
    if (!cv) {   // another tab is in front: the figures in the header go on
      if (hold.value || statAt.current === readTick.peek()) return;
      statAt.current = readTick.peek();
      const e = viewS(), st = windowCols(e - win.value, e, 2).stats; setStats(st); winStats.value = st; return;
    }
    // Hold keeps the window where it was; a resize or the pointer still draws it again
    // The following view moves by whole columns: a sample stays in its column, so a narrow peak is not redrawn another way each frame
    const step = win.value / columns(cv), was = lastWin.current, on = hold.value && heldT1.current ? heldT1.current : 0;
    // Held and moved at the same length: by whole columns from where it was, for the same reason.
    const t1 = !on ? followEnd(viewS(), step) : was && Math.abs((was.t1 - was.t0) / win.value - 1) < 1e-9 ? was.t1 + Math.round((on - was.t1) / step) * step : on;
    heldT1.current = t1;
    const cur = cursorMode.value ? liveCursors.value : null;
    // following: new rows every frame; held: the same rows, so the layer is drawn again twice a second at most
    const tr = tracks.value;
    const gl = glide.current, key = [busShown.value ? busRev(busMsgs.value) : -1, busLanes.value.names.length, busDec.value.show, gl.I.moving || gl.L.moving || gl.V.moving || gl.P.moving ? tick : '', peakMode.value, ownOn.value, relaysOn.value, gapsOn.value, clockOn.value, zoomRev.value, hold.value ? `h${t1}|${Math.floor(tick / 30)}` : `t${tick}`, liveRate.value, liveAvg.value, win.value, yKey.value, logI.value, cur?.[0], cur?.[1], fontTick.value, themeId.value, refKey(), tr.I, tr.V, tr.P, weights.value.I, weights.value.V, weights.value.P, minPx.value, rangeOn.value, rangeH, dock.value, checks.value.map(c => `${c.kind}${c.limit}`)].join('|');
    if (plotCached(cv, key)) { const s = lastWin.current; renderTip(tip.current, s ? withPulse(hoverPlot(cv, hov?.[0], hov?.[1]), 0, s.t0, s.t1, cv) : null); return; }
    const t0 = t1 - win.value, n = columns(cv);
    pointAt(hold.value && hov ? t0 + Math.min(1, Math.max(0, (hov[0] - PL) / (cv.clientWidth - PL - PR))) * win.value : null);
    const w = plotCols(t0, t1, n, hold.value, !hold.value && statAt.current !== readTick.peek());
    if (statAt.current !== readTick.peek()) { statAt.current = readTick.peek(); const st = hold.value ? spanStats(t0, t1) : w.stats; setStats(st); winStats.value = st; }
    viewNow.live = [t0, t1];
    noteLive(t0, t1);
    liveEdge(t0, hold.value);
    const rd = refsFor(0, t0, t1, n), lg = logI.value;
    // One scale for the last seconds while following (state/autoscale.ts): read 8 times a second. Fit, a changed Y scale or another link starts it afresh.
    const sk = `${yKey.value}|${logI.value}|${refKey()}|${link.value?.where}|${peakMode.value}`, sc = scales.current, live = !hold.value;
    if (sc.key !== sk) scales.current = { key: sk, s: {}, back: null, at: 0 };
    if (!live || win.value >= BACK) scales.current.back = null;
    else if (!scales.current.back || performance.now() - scales.current.at > 120) scales.current = { ...scales.current, back: shownCols(Math.max(0, t1 - BACK), t1, 64), at: performance.now() };
    const back = scales.current.back;
    const still = (k: string, data: [number, number], want: [number, number]): [number, number] => (scales.current.s[k] ??= new AutoScale()).step(data, want, win.value, live);
    const fit = (k: string, part: 'amps' | 'volts' | 'watts', none: [number, number]): [number, number] => {
      const all = yScale.value[k as 'I'].mode === 'max' || peakMode.value === 'scale';
      let sp = scaleSpan(w[part], w.gaps, all); if (all) { sp = withRaw(sp, w[part]); if (back) sp = withRaw(sp, back[part]); }
      const [a, b] = withRefs(rd, part, ...sp);
      return isFinite(a) ? still(k, [a, b], fitScale(a, b, none, leastHeight(k as 'I', a, b, w.range, liveAvg.value === Avg.Mean ? SPS / liveRate.value : 1, readout.peek().volts), !all)) : none;
    };
    const [vlo, vhi] = yRange(0, 'V', false, () => fit('V', 'volts', NO_DATA.V));
    let [plo, phi] = yRange(0, 'P', false, () => { const [a, b] = fit('P', 'watts', NO_DATA.P); return [Math.min(0, a), b]; });
    let [alo, ahi] = lg ? [0, 3] : yRange(0, 'I', false, () => fit('I', 'amps', NO_DATA.I));
    // a check's limit line stays on the plot
    const lim = checkLevels(), lr = logWith(rd, logRange(w.amps));
    if (lg) [lr.min, lr.max] = yRange(0, 'I', true, () => { const d: [number, number] = [Math.log10(lr.min), Math.log10(lr.max)], q = still('L', d, d); return [10 ** q[0], 10 ** q[1]]; });
    const fx = { I: isFixed('I', lg), V: isFixed('V') };
    if (!fx.I) for (const v of lim.a) { if (v > ahi) ahi = v * 1.08; if (v < alo) alo = v; lr.max = Math.max(lr.max, v * 1.3); }
    let vmin = vlo;
    if (!fx.V) for (const v of lim.v) if (v < vmin) vmin = v - (vhi - v) * 0.08;
    let vtop = vhi;
    const tg = performance.now() / 1000;
    if (lg) { const [a, b] = gl.L.step([Math.log10(lr.min), Math.log10(lr.max)], tg, win.value, fx.I); lr.min = 10 ** a; lr.max = 10 ** b; } else [alo, ahi] = gl.I.step([alo, ahi], tg, win.value, fx.I);
    [vmin, vtop] = gl.V.step([vmin, vhi], tg, win.value, fx.V); [plo, phi] = gl.P.step([plo, phi], tg, win.value, isFixed('P'));
    yShown.I = lg ? [lr.min, lr.max] : [alo, ahi]; yShown.V = [vmin, vtop]; yShown.P = [plo, phi];
    lastWin.current = { t0, t1, w }; (globalThis as { __paWin?: unknown }).__paWin = lastWin.current; // read by the page tests
    const ia = [{ c: css('--tr2'), cols: w.amps, name: 'I' }, ...refSeries(rd, 'amps')];
    const peaks = (part: 'amps' | 'volts' | 'watts') => ({ cols: w[part], mode: part === 'volts' ? 'labels' as const : peakMode.value, button: part !== 'volts', detail: (a: number, b: number, c: number) => shownCols(a, b, c)[part] });
    const info = drawPlot(cv, {
      t0, t1, range: rangeOn.value ? w.range : undefined, rangeAt: w.before ?? rangeBefore(t0), rangeH, bus: busShown.value ? { h: busHeight(busLanes.peek()), names: busLanes.peek().names, draw: (g, x, y, w) => drawBus(g, busMsgs.peek(), busLanes.peek(), t0, t1, x, y, w, busDec.peek().show === 'hex') } : undefined, gaps: shownGaps(w.gaps, gapsOn.value), own: liveOwn, ownOff: !ownOn.value, relays: liveRelays, relaysOff: !relaysOn.value, now: clockOn.value ? clockText(liveClock.at(t1), 2) : `${t1.toFixed(2)} s`, xoff: t1, wall0: plotClock(0, t0), hover: hov?.[0], hoverY: hov?.[1],
      cursors: cur ?? undefined, minPane: lowest,
      panes: [
        tr.I ? (logI.value
          ? { unit: 'A', log: true, ...lr, edge: true, peaks: peaks('amps'), h: weights.value.I, series: ia, label: 'CURRENT' }
          : { unit: 'A', min: alo, max: ahi, edge: true, peaks: peaks('amps'), h: weights.value.I, series: ia, label: 'CURRENT' }) : null,
        tr.V ? { unit: 'V', min: vmin, max: vtop, edge: true, peaks: peaks('volts'), h: weights.value.V, series: [{ c: css('--tr1'), cols: w.volts, name: 'V' }, ...refSeries(rd, 'volts')], label: 'VOLTAGE' } : null,
        tr.P ? { unit: 'W', min: plo, max: phi, edge: true, peaks: peaks('watts'), h: weights.value.P, series: [{ c: css('--tr3'), cols: w.watts, name: 'P' }, ...refSeries(rd, 'watts')], label: 'POWER' } : null,
      ].filter((x): x is NonNullable<typeof x> => !!x),
    }, key);
    renderTip(tip.current, withPulse(info, 0, t0, t1, cv));
  };
  useEffect(() => effect(() => { frameTick.value; zoomRev.value; untracked(() => paint.current()); }), []);
  useEffect(() => paint.current(), [peakMode.value, ownOn.value, relaysOn.value, gapsOn.value, clockOn.value, win.value, liveRate.value, liveAvg.value, yKey.value, logI.value, hold.value, activeTab.value, msize, fontTick.value, themeId.value, liveCursors.value, cursorMode.value, refList.value, tracks.value, weights.value, minPx.value, psize, rangeOn.value, rangeSize.value, dock.value, checks.value]);


  const r = readout.value, nd = !link.value;
  const winLabel = span(win.value);
  useEffect(() => { try { localStorage.setItem(WIN_KEY, String(win.value)); } catch { /* storage off */ } }, [win.value]);
  const zoom = (k: number) => (win.value = clampWin(win.value * k));
  /* Live plot gestures (BetterSPICE WaveView): wheel zooms about the pointer once held (about now while following),
     left drag draws a zoom box, Shift, Ctrl, middle or right drag pans, double-click follows now again, right click
     opens the plot menu. Any zoom or pan holds the view. */
  const plotGeo = (e: { clientX: number; clientY: number }, el: HTMLElement) => {
    const r = el.getBoundingClientRect(), pw = r.width - PL - PR;
    return { x: e.clientX - r.left, y: e.clientY - r.top + el.scrollTop, pw, f: Math.min(1, Math.max(0, (e.clientX - r.left - PL) / pw)) };
  };
  const viewEnd = () => (hold.value && heldT1.current ? heldT1.current : viewS());
  /** Where the raw samples are gone the zoom stops at what is still there, and a deep zoom moves no further back. */
  const holdAt = (t1: number, w: number) => {
    const least = main.current ? deepest(t1 - w, columns(main.current)) : 0;
    if (w < least) { if (w < win.value) { const to = Math.min(win.value, least); t1 += (to - w) / 2; w = to; } else t1 = Math.max(t1, Math.min(viewEnd(), rawStart() + w)); }
    win.value = clampWin(w); heldT1.current = Math.min(nowS(), t1); hold.value = true; };
  /** Another time at the same length: the references go with the view. A zoom or a pan leaves them on the data. */
  const moveTo = (t1: number) => { const was = viewEnd(); holdAt(t1, win.value); liveShift(heldT1.current - was); };
  const onWheel = (e: WheelEvent) => {
    e.preventDefault();
    if (e.altKey) { (e.currentTarget as HTMLElement).scrollTop += e.deltaY; return; }   // tracks taller than the plot: Alt+wheel scrolls
    const k = wheelK(e.deltaY);
    if (!hold.value) { zoom(k); return; }
    const g = plotGeo(e, e.currentTarget as HTMLElement), w = win.value, t0 = viewEnd() - w;
    let [a, b] = zoomAbout(t0, w, g.f, k, WIN_MIN, WIN_MAX);
    if (b - a < w && main.current) [a, b] = zoomAbout(t0, w, g.f, k, Math.max(WIN_MIN, Math.min(w, deepest(a, columns(main.current)))), WIN_MAX);
    holdAt(b, b - a);
  };
  const onDown = (e: PointerEvent) => {
    const el = e.currentTarget as HTMLElement, g0 = plotGeo(e, el);
    if (g0.x < PL) return;
    const pan = e.button === 1 || e.button === 2 || e.shiftKey || e.ctrlKey;
    const zoomBox = !pan && e.altKey;
    const dr = !pan && !zoomBox && alignDrag.value ? dragRef(0) : undefined, align = !!dr;
    const off0 = dr?.off ?? 0;
    const t1 = viewEnd(), w = win.value;
    const tAt = (x: number) => t1 - w + Math.min(1, Math.max(0, (x - PL) / g0.pw)) * w;
    let moved = false;
    // both ends go to an edge near by when snap is on
    const tol = SNAP_PX * w / g0.pw, ends = [tAt(g0.x), tAt(g0.x)];
    const draw = () => { if (ends[0] !== ends[1]) mainSel.value = { tab: 0, t0: Math.min(ends[0], ends[1]), t1: Math.max(ends[0], ends[1]), o: t1 - w }; };
    const snapA = snapper(0, t => { ends[0] = t; draw(); }), snapB = snapper(0, t => { ends[1] = t; draw(); });
    const mv = (m: PointerEvent) => {
      const g = plotGeo(m, el), was = moved;
      if (isDrag(g.x - g0.x, g.y - g0.y)) moved = true;
      if (!moved) return;
      if (pan) holdAt(t1 - (g.x - g0.x) / g.pw * w, w);
      else if (zoomBox) setBox([g0.x, g0.y, g.x, g.y]);
      else if (align) moveRef(dr!.tab, off0 + (g.x - g0.x) / g.pw * w);
      else {
        // drag: the main selection. The view holds while it is drawn, so its times stay under the pointer.
        if (!hold.value) holdAt(t1, w);
        if (!was) snapA(tAt(g0.x), tol);
        snapB(tAt(g.x), tol);
      }
    };
    const up = (u: PointerEvent) => {
      removeEventListener('pointermove', mv); removeEventListener('pointerup', up);
      setBox(null);
      if (!moved) {
        if (e.button === 2) { setCtx({ x: u.clientX, y: u.clientY, px: g0.x }); openMenu.value = '__ctx'; }
        else if (e.button === 0 && cursorMode.value) {
          // cursors A and B as in Review: click A, Shift+click B; they stay at their stream time
          // a cursor holds the view so it stays on screen; double-click follows now again
          const t = t1 - w + g0.f * w;
          if (!hold.value) holdAt(t1, w);
          snapper(0, x => { const c = liveCursors.peek(); liveCursors.value = e.shiftKey ? [c[0], x] : [x, c[1]]; })(t, tol);
        } else if (e.button === 0 && !e.shiftKey && !e.altKey) {
          // a click picks the saved selection under it, elsewhere it clears the one being drawn
          const hit = selAt(0, t1 - w + g0.f * w, 5 * w / g0.pw);
          if (typeof hit === 'number') { toolSel.value = hit; activeSel.value = hit; }
          else { if (toolSel.value !== 'main') toolSel.value = null; if (mainSel.value?.tab === 0 && clickClears.value) mainSel.value = null; }
        }
        return;
      }
      if (pan || align) return;
      const g = plotGeo(u, el), a = Math.min(g0.x, g.x), b = Math.max(g0.x, g.x);
      if (zoomBox) {
        if (b - a < 6) return;
        holdAt(tAt(b), tAt(b) - tAt(a));
        return;
      }
      if (b - a < 6) mainSel.value = null;
    };
    addEventListener('pointermove', mv); addEventListener('pointerup', up);
  };
  const lastWin = useRef<{ t0: number; t1: number; w: ReturnType<typeof windowCols> } | null>(null);
  // Zoom, Go to fail: move the live plot and hold it
  useEffect(() => { const j = liveJump.value; if (j) { liveJump.value = null; if (!j.pan && Math.abs(j.w - win.value) < 1e-9) moveTo(j.t1); else holdAt(j.t1, j.w); } }, [liveJump.value]);
  useRaise();
  void outs.value;
  const ph = phoneOn.value;
  const L = layout.value;
  const capTab = tabs.value.find(t => t.id === activeTab.value) ?? null;
  /** Cursors A and B of what is on screen: the live plot's, or the open capture's. */
  const abNow = (): [number | null, number | null] => capTab ? (reviewCursors.value.id === capTab.id ? reviewCursors.value.c : [null, null]) : cursorMode.value ? liveCursors.value : [null, null];
  const hasAB = () => { const c = abNow(); return c[0] !== null && c[1] !== null; };
  /** Histogram span: the shown part, or A to B. */
  const histSpan = (): [number, number] | null => {
    if (histOf.value === 'ab' && hasAB()) { const c = abNow() as [number, number]; return [Math.min(c[0], c[1]), Math.max(c[0], c[1])]; }
    if (capTab) return capTab.view;
    const v = lastWin.current; return v ? [v.t0, v.t1] : [nowS() - win.value, nowS()];
  };
  const labOf = (of: 'shown' | 'ab' | 'auto') => labSpan(of, abNow(), capTab ? capTab.id : 0, capTab ? capTab.view : lastWin.current ? [lastWin.current.t0, lastWin.current.t1] : null);
  const labFollow = (of: 'shown' | 'ab' | 'auto') => !capTab && !hold.value && labOf(of)?.how === 'shown';
  const jumpSec = (t: number) => { if (capTab) jumpTo(t); else { activeTab.value = 0; moveTo(t + win.value / 2); } };
  const secCtx = () => ({ stats, winLabel, onJump: jumpSec });
  const panel = (t: string) => t.startsWith('sec:')
    ? <div class="secdock"><div class="seccol"><Section id={t.slice(4) as SecId} col={null} c={secCtx()} /></div></div>
    : t === 'Logic' ? <LogicPanel span={() => capTab ? capTab.view : lastWin.current ? [lastWin.current.t0, lastWin.current.t1] : null} tab={capTab} follow={!capTab && !hold.value} />
    : t === 'Pulses' ? <PulsesPanel />
    : t === 'Marks' ? <MarksPanel />
    : t === 'Checks' ? <ChecksPanel />
    : t === 'Trigger' ? <TriggerPanel />
    : t === 'Captures' ? <CapturesPanel />
    : t === 'Histogram' ? <HistogramPanel span={histSpan} tab={capTab} liveRun={!capTab && !hold.value && histOf.value === 'shown'} />
    : t === 'Math' ? <MathPanel span={() => labOf('auto')} tab={capTab} follow={labFollow('auto')} />
    : t === 'Measure' ? <MeasurePanel span={() => labOf(measOf.value)} tab={capTab} follow={labFollow(measOf.value)} />
    : t === 'Spectrum' ? <SpectrumPanel span={() => labOf('auto')} tab={capTab} follow={labFollow('auto')} />
    : t === 'Hardware' ? <HardwarePanel />
    : t === 'Log' ? <LogPanel tab={activeTab.value} onJump={jumpTo} />
    : t === 'Faults' ? <FaultsPanel />
    : t === 'Activity' ? <ActivityPanel />
    : <><Console /><AccessSide /></>;
  const panelRight = (t: string) => t === 'Logic' ? logicRight() : t === 'Histogram' ? histRight(hasAB()) : t === 'Math' ? mathRight()
    : t === 'Measure' ? measureRight(!!labOf('ab')) : t === 'Spectrum' ? spectrumRight() : t === 'Hardware' ? hardwareRight() : t === 'Faults' ? faultsRight() : null;
  const pickDock = (n: string) => arr.value.groups.forEach((g, i) => { const t = g.find(x => tabName(x) === n); if (t) pickTab(i, t); });
  const dockPanel = (btns: boolean | 'own') => (
    <div class="dock">{btns === true && <Resizer k="dock" />}<DockGroups render={panel} right={panelRight} buttons={btns === 'own' ? <span class="dkb"><PopBtn part="dock" cls="" /></span> : btns ? <DockBtns k="dock" /> : null} /></div>
  );
  const LIB_SECS = sideNames(false);
  const SIDE_SECS = readoutLayout.value !== 'B' ? sideNames(true) : ['Readings', ...(capTab ? reviewNames() : columnNames('right'))];
  const DOCK_NAMES = arr.value.groups.flat().map(tabName);
  const left = (k: 'dock' | 'out' | 'own') => <PanelBoundary name="Instrument pane"><LeftPane stats={stats} winLabel={winLabel} onJump={t => { if (capTab) jumpTo(t); else { activeTab.value = 0; moveTo(t + win.value / 2); } }} head={<>{k === 'dock' && <Resizer k="lib" />}{arranging.value && <PHead k="lib" name="Instrument" out={k === 'out'} own={k === 'own'} />}</>} buttons={<PBtns k="lib" out={k === 'out'} own={k === 'own'} />} /></PanelBoundary>;
  const rhead = (k: 'dock' | 'out' | 'own') => <>{k === 'dock' && <Resizer k="side" />}<PHead k="side" name="Readings" out={k === 'out'} own={k === 'own'} /></>;
  const right = (k: 'dock' | 'out' | 'own') => <PanelBoundary name="Readings pane">{readoutLayout.value !== 'B' && !arranging.value ? <RightPane stats={stats} winLabel={winLabel} head={k === 'dock' && <Resizer k="side" />} buttons={<PBtns k="side" out={k === 'out'} own={k === 'own'} />} onJump={jumpSec} /> : capTab ? readoutLayout.value === 'B' ? <InstPanel stats={stats} head={rhead(k)} winLabel={winLabel} totals={<><ReviewPanels tab={capTab} /><ReviewMore c={secCtx()} /></>} /> : <ReviewRight tab={capTab} head={rhead(k)} more={<ReviewMore c={secCtx()} />} /> : <RightPane stats={stats} winLabel={winLabel} head={rhead(k)} onJump={jumpSec} />}</PanelBoundary>;
  /** Log tab: move the plot so the time is in view. */
  const jumpTo = (t: number) => {
    if (!capTab) { const w = win.value; if (t < viewEnd() - w || t > viewEnd()) moveTo(t + w / 2); return; }
    const [a, b] = capTab.view, w = b - a;
    if (t < a || t > b) { const na = Math.max(capTab.cap.t0, Math.min(t - w / 2, capTab.cap.t1 - w)); setView(capTab.id, [na, na + w]); }
  };
  const slot = (k: PanelKey, docked: ComponentChildren, railNames: string[], pick?: (n: string) => void) =>
    placeOf(k) === 'dock' && !outs.value[k] ? docked : <Rail k={k} names={railNames} onPick={pick} />;
  return (
    <div class="win"><div class={`app ${ph ? 'ph' : ''}`} style={ph ? undefined : gridStyle()}>
      <MenuBar />
      {!ph && <OutPart part="bar" note={<div class="tool barout"><OutNote part="bar" /><span class="tool-gap"></span><ToolBtns /><RecGroup /></div>}>
        {readoutLayout.value === 'C' ? <InstBar stats={stats} rec={<RecGroup />} tools={<ToolBtns />} /> : <ToolBar />}
      </OutPart>}
      {ph && <PhoneHead />}
      {!ph && slot('lib', libMini.value && !arranging.value ? <div class="lib mini"><MiniRail /></div> : left('dock'), LIB_SECS, openSec)}
      <div class={`canvas ${!ph && fitted_().fold ? 'fold' : ''}`} ref={fitHead}>
        <AgentBanner />
        <LinkBanner />
        <DriverBanner />
        <DisturbedBanner />
        <FaultBanner />
        <TrigBanner />
        <HiddenTray />
        <OutPart part="plot" note={<OutNote part="plot" />}>
        <div class="doctabs">
          <span class={`doctab ${activeTab.value === 0 ? 'on' : ''}`} onClick={() => (activeTab.value = 0)}><i class={`livedot ${nd ? 'off' : ''}`}></i>Live</span>
          {tabs.value.map(t => (
            <span key={t.id} class={`doctab ${activeTab.value === t.id ? 'on' : ''}`} onClick={() => (activeTab.value = t.id)} onContextMenu={e => openTabMenu(t.id, e as unknown as MouseEvent)} title={t.cap.name}>
              {recName(t.cap.name)}<span class="x" onClick={e => { e.stopPropagation(); closeTab(t.id); }}>×</span>
            </span>
          ))}
          {seqOpen.value && <span class={`doctab ${activeTab.value === SEQ_TAB ? 'on' : ''}`} onClick={() => (activeTab.value = SEQ_TAB)}>Sequence<span class="x" onClick={e => { e.stopPropagation(); closeSequence(); }}>×</span></span>}
          <BootDocTab />
          <button class="doctab add" title="Open recording" onClick={pickRecordings}>+</button>
          {activeTab.value === SEQ_TAB ? <span class="tright"><SeqTools /></span> : <span class="tright">
            <button class="dtool" title="Shorter window" onClick={() => zoomBy(0.5)}><Ico n="zin" /></button><button class="dtool" title="Longer window" onClick={() => zoomBy(2)}><Ico n="zout" /></button>
            <button class={`dtool ${cursorMode.value ? 'on' : ''}`} aria-pressed={cursorMode.value}
              title={cursorMode.value ? 'Cursors off' : 'Cursors A and B: click A, Shift+click B'}
              onClick={() => { cursorMode.value = !cursorMode.value; if (!cursorMode.value) liveCursors.value = [null, null]; }}><Ico n="cursor" /></button>
            <YScaleBtn />
            <TracksBtn />
            <SnapBtn tab={capTab?.id ?? 0} />
            <ClockBtn tab={capTab?.id ?? 0} />
            <button class="dtool" title={capTab ? 'Whole recording' : 'Follow live'} aria-label="Fit" onClick={() => { if (capTab) setView(capTab.id, [capTab.cap.t0, capTab.cap.t1]); else hold.value = false; }}><Ico n="fit" /></button>
            
          </span>}
          {ph && <PhonePlotBtn />}
          <PopBtn part="plot" cls="dtool popb" />
        </div>
        <PanelBoundary name="Plot">{activeTab.value === BOOT_TAB ? <BootCenter /> : activeTab.value === SEQ_TAB ? <SequenceCenter /> : capTab ? <>{readoutLayout.value === 'A' && <ReadStrip stats={stats} />}<ReviewCenter tab={capTab} logI={logI.value} onLogI={() => (logI.value = !logI.value)} chip={<RecChip />} /></> :
        <div class="plotwrap">
          {readoutLayout.value === 'A' && <ReadStrip stats={stats} />}
          <div class="legend">{readoutLayout.value !== 'C' && <LivePause />}<RecChip />
            <TraceChips now={nd ? undefined : { I: r.amps, V: r.volts, P: r.watts }} avg={nd || !stats ? undefined : { I: stats.a[0], V: stats.v[0], P: stats.p[0] }} fine={[r.fine, stats?.fine ?? -1]} />
            {cursorMode.value && <CursorRead c={liveCursors.value} stats={spanStats} live />}
            <RefChips shown={0} />
            <span class="lright">
              {logI.value && lastWin.current && (logRange(lastWin.current.w.amps).hidden || refsHidden(0)) && <span class="lg" style="color:var(--danger)" title="A log axis cannot show them. Turn Log I off.">Zero or below not shown</span>}
              <span class={`chip ${logI.value ? 'on' : ''}`} onClick={() => (logI.value = !logI.value)}>Log I</span>
              <ViewLists />
              <WinButtons w={win.value} set={setWindow} />
              {cursorMode.value && liveCursors.value[0] !== null && liveCursors.value[1] !== null && <span class="chip" onClick={() => { const [a, b] = liveCursors.peek() as [number, number]; liveJump.value = { t1: Math.max(a, b), w: Math.abs(b - a), pan: true }; }}>A to B</span>}
            </span>
          </div>
          <div class="plot scroll" data-plot ref={plotEl} onWheel={onWheel as never} onPointerDown={onDown as never} onDblClick={() => { hold.value = false; }}
            onContextMenu={e => e.preventDefault()}
            onPointerMove={e => { const r = (main.current ?? e.currentTarget as HTMLElement).getBoundingClientRect(); setHov(e.buttons ? null : [e.clientX - r.left, e.clientY - r.top]); const f = (e.clientX - r.left - PL) / (r.width - PL - PR); pointer.at = f >= 0 && f <= 1 ? { tab: 0, f } : null; }} onPointerLeave={() => { setHov(null); pointer.at = null; }}>
            <div class="plot-in" style={need && need.height > psize.h + 0.5 ? `height:${Math.round(need.height)}px` : 'height:100%'}>
            <canvas ref={main} style="cursor:crosshair"></canvas>
            <LiveMarks cv={main.current} at={lastWin} />
            <div class="wave-tip" ref={tip} style="display:none"></div>
            {coarse.value > 0 && <div class="wave-old" role="status">Raw samples gone. Shown: {span(coarse.value / SPS)} steps.</div>}
            {box && <div class="zoombox" style={`left:${Math.min(box[0], box[2])}px;top:${Math.min(box[1], box[3])}px;width:${Math.abs(box[2] - box[0])}px;height:${Math.abs(box[3] - box[1])}px`}></div>}
            {need && <AxisHandles keys={shownTr} tops={paneTops(shownTr.map(k => wt[k]), need.ppw)} />}
            {need && shownTr.length > 1 && <TrackHandles ys={gapYs(shownTr.map(k => wt[k]), need.ppw)} keys={shownTr} ppw={need.ppw} />}
            </div>
          </div>
          {stripRoom(need?.height ?? 0, psize.h) && <LiveStrip />}
          {ctx && openMenu.value === '__ctx' && <PlotMenu x={ctx.x} y={ctx.y} px={ctx.px} canvas={main.current} view={() => lastWin.current} cursor={(side, t) => { cursorMode.value = true; if (!hold.value) hold.value = true; const c = liveCursors.peek(); liveCursors.value = side ? [c[0], t] : [t, c[1]]; }} />}
        </div>}</PanelBoundary>
        </OutPart>
      </div>
      {ph && <Phone panel={panel} right={panelRight} section={id => <Section id={id} col={null} c={secCtx()} />} rec={<RecGroup />} status={<StatusBar />} stats={stats} />}
      {!ph && slot('dock', dockPanel(true), DOCK_NAMES, pickDock)}
      {!ph && slot('side', right('dock'), SIDE_SECS, openSec)}
      {!ph && <StatusBar />}
    </div>
      <Flyout k="lib">{left('out')}</Flyout>
      <Flyout k="side">{right('out')}</Flyout>
      <Flyout k="dock">{dockPanel(false)}</Flyout>
      <input id="pa-open" type="file" accept=".pacap" multiple style="display:none" onChange={e => void openPicked(e.target as HTMLInputElement)} />
      <Settings />
      {!settingsPage.value && <ConfirmBox />}
      <SetWindow />
      <SafeCard />
      <UpdatePanel />
      <Dialogs />
      <BusyNote />
      <TabMenu />
      <ReadMenu />
      <ArcRec />
      <Monitor />
      <Toasts />
      <GuideHost />
      <NoticePanel />
      <DragLayer />
      {outs.value.lib && <OutPart part="lib" note={null}>{left('own')}</OutPart>}
      {outs.value.side && <OutPart part="side" note={null}>{right('own')}</OutPart>}
      {outs.value.dock && <OutPart part="dock" note={null}>{dockPanel('own')}</OutPart>}
    </div>
  );
}
