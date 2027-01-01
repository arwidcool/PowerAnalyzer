// Every command of the app, in menu order. Menus, palette, toolbar and keys all read this list (commands.ts).
// Instrument is one for one from the approved mockup (screen 12, Instrument menu). A row the firmware has no SCPI
// command for is greyed with NO_FW, never faked; one the app has no screen for yet with NO_APP.
import { voltText, wattText } from './livevolt';
import { outs, togglePart } from '@/state/popout';
import { openSequence, openSweep } from './Sequence';
import { openBoot } from './BootRuns';
import { copyText } from '@/state/clip';
import { canZero, zeroWhy, zeroPress } from '@/state/zero';
import { registerAll, type Command } from './commands';
import { unit, send, faultList, trips, ext, noSet, locked, outLock, rangeKept } from '@/state/unit';
import { outputOn } from '@/state/volt';
import { startJob, Cancelled } from '@/state/job';
import { canBack, viewBack } from './viewBack';
import { dischargeNow } from './leftCtl';
import { link, readout, resetTotals, resetSince, resetTop, resetStats, disconnect } from '@/state/stream';
import { canReset } from './ResetBtn';
import { rec, recMode, recRate, setRecRate, startRecording, stopRecording } from '@/state/record';
import { tabs, activeTab, closeTab, groupParts, openParts, setView } from '@/state/capture';
import { trig, setTrig, trigState, arm, disarm } from '@/state/trigger';
import { busOn } from '@/state/trackh';
import { logI, hold, win, WINDOWS, showDock, settingsPage, tracks, tracksOn, setTrack, dock, ownOn, setOwn, relaysOn, setRelays, gapsOn, setGaps } from '@/state/view';
import { toggleMonitor, monOpen, selToDelete, removeSel, selCount, clearSels, mainSel, toolSel } from '@/state/sel';
import {
  openDialog, dialog, openMenu, libMini, THEMES, themeId, pickTheme, nextTheme, READOUTS, readoutLayout, uiSize, showToast,
  } from '@/state/ui';
import { layout, place, placeOf, forced, fly, resetLayout, resetPaneSizes, type PanelKey } from './Dock';
import { reviewCursors } from './Review';
import { eng } from './format';
import { updateOpen } from '@/update/state';
import { isDesktop } from '@/link/desktop';
import { setUiSize } from './uiSize';
import { keepLast, keeping } from './keepLast';
import { helpCommand } from './guide/context';
import { hasNews, openNews } from './WhatsNew';
import { noticesOpen, toggleNotices } from '@/state/notices';
import { allFit, toggleFit } from '@/state/yscale';
import { showBattery } from './Selections';
import { noteOff } from '@/state/offcause';

export const NO_FW = 'Not in the firmware yet.';
export const NO_APP = 'Not built yet.';

const hasLink = () => !!link.value;
const noLink = () => 'No instrument. Connect first.';
/** Nothing else drives the unit. */
const free = () => !locked.value;
const lockWhy = () => (hasLink() ? locked.value! : noLink());
const outOn = () => unit.value.output === true;
const tab = () => tabs.value.find(t => t.id === activeTab.value);
const cursors = () => { const t = tab(); return t && reviewCursors.value.id === t.id ? reviewCursors.value.c : [null, null]; };
const shown = (k: PanelKey) => placeOf(k) !== 'rail';
/** No room to dock it: the row slides it out instead, and nothing saved changes. */
const toggle = (k: PanelKey) => { if (forced(k)) fly.value = fly.peek()?.k === k ? null : { k, sec: '' }; else place(k, shown(k) ? 'rail' : 'dock'); };
const fault = () => trips.value.length > 0;

/** File > Open recording: a file picker made on the spot, so menus, palette and keys share it. */
export function pickRecordings() {
  const el = document.getElementById('pa-open') as HTMLInputElement | null;
  el?.click();
}
/** The file input's change: open each file as a tab, a toast for each one that fails. */
export async function openPicked(el: HTMLInputElement) { await openRecordings(Array.from(el.files ?? [])); el.value = ''; }
export async function openRecordings(files: File[]) {
  for (const g of groupParts(files)) {
    const nm = g.length > 1 ? `${g[0].name.replace(/-p\d{2,}\.pacap$/i, '')} (${g.length} parts)` : g[0].name;
    const j = startJob(`Opening ${nm}`);
    try { await openParts(g, j.at); } catch (x) {
      // Cancel stops the files still waiting too
      if (x instanceof Cancelled) { showToast(`${nm} not opened. Cancelled.`, 3000); break; }
      showToast(`${nm} not opened: ${(x as Error).message}`, 6000, { kind: 'error' });
    } finally { j.end(); }
  }
}
/** SYST:FAUL:CLE, then read back: a fault still there stays shown. The output stays off. */
export async function clearFault() {
  await send('SYST:FAUL:CLE');
  if (trips.value.length) showToast(`Fault still there: ${trips.value.map(f => f.name).join(', ')}.`, 5000, { kind: 'error' });
  else showToast('Fault cleared. Output stays off.', 3000, { kind: 'ok' });
}
const pickMode = (m: 'timed' | 'manual') => { recMode.value = m; try { localStorage.setItem('pa.recMode', m); } catch { /* session only */ } };
const toggleRecord = () => (rec.value ? stopRecording() : startRecording());

/** Record, then turn the output on: the recording holds the start-up from its first sample. */
async function recordFromPowerOn() {
  if (rec.value || unit.peek().output !== false) return;
  await startRecording(false, true);
  if (!rec.value) return;
  // samples from before the edge
  await new Promise(r => setTimeout(r, 300));
  if (rec.value) outputOn();
}
const fullScreen = () => void (document.fullscreenElement ? document.exitFullscreen() : document.documentElement.requestFullscreen().catch(() => showToast('Full screen refused by the browser.')));

/** *TST? answers how many of the checks the unit made at its start failed. */
async function selfTest() {
  try { const r = (await link.value!.scpi('*TST?')).trim(); const n = Number(r); if (!Number.isInteger(n) || n < 0) throw new Error(`answer not known: ${r}`); showToast(n ? `${n} of the start checks failed. See Faults.` : 'Start checks passed.', 5000, { kind: r === '0' ? 'ok' : 'error' }); }
  catch (e) { showToast(`Start checks not read: ${(e as Error).message}`, 5000, { kind: 'error' }); }
}

/** Ctrl+F6: focus moves to the next shown pane (Instrument, plot, dock, Readings). */
function nextPane() {
  const panes = ['.app > .lib', '.app > .canvas', '.app > .dock', '.app > .side'].map(q => document.querySelector<HTMLElement>(q)).filter((e): e is HTMLElement => !!e && e.offsetWidth > 40);
  if (!panes.length) return;
  const i = panes.findIndex(p => p.contains(document.activeElement));
  const p = panes[(i + 1) % panes.length];
  const f = p.querySelector<HTMLElement>('button:not(:disabled), input:not(:disabled), [tabindex="0"]');
  if (f) f.focus(); else { p.tabIndex = -1; p.focus(); }
}

export function registerCoreCommands() {
  const g = (menu: string) => {
    let n = 0;
    return (group: number, c: Omit<Command, 'menuPath' | 'group'> & { sub?: string }, heading?: string): Command => {
      n++;
      const { sub, ...rest } = c;
      return { ...rest, menuPath: `${menu}/${sub ? sub + '/' : ''}${c.label.replace(/\//g, '-')}`, group, heading };
    };
  };
  const F = g('File'), E = g('Edit'), V = g('View'), I = g('Instrument'), C = g('Capture'), A = g('Analysis'), T = g('Tools'), H = g('Help');
  const range = (label: string, amps: number, r: number): Command => I(4, {
    id: `range.${label.toLowerCase()}`, label, enabled: free, disabledTitle: lockWhy,
    checked: () => unit.value.rangeAuto === false && (rangeKept.value >= 0 ? rangeKept.value : readout.value.range) === r, run: () => void send(`CURR:RANG ${amps}`),
  });
  const reset = (id: string, label: string, run: () => void): Command => A(2, { id, sub: 'Reset statistics', label, enabled: canReset, disabledTitle: () => (hasLink() ? 'Open the Live tab first.' : noLink()), run });
  const cmds: Command[] = [
    /* File */
    F(0, { id: 'file.open', label: 'Open recording...', run: pickRecordings }),
    F(0, { id: 'rec.toggle', label: 'Record', hotkey: 'F5', enabled: () => !!rec.value || hasLink(), disabledTitle: noLink, disabledHint: 'No instrument. Connect first.', run: toggleRecord, checked: () => !!rec.value }),
    F(0, { id: 'rec.powerOn', label: 'Record from power-on', enabled: () => !rec.value && free() && unit.value.output === false && !fault(), disabledTitle: () => (rec.value ? 'Already recording.' : !free() ? lockWhy() : fault() ? 'Clear the fault first.' : 'Turn the output off first.'), run: () => void recordFromPowerOn() }),
    F(0, { id: 'file.close', label: 'Close recording', hotkey: 'Ctrl+W', enabled: () => activeTab.value !== 0, disabledTitle: () => 'No recording open.', run: () => closeTab(activeTab.value) }),
    F(1, { id: 'file.export', label: 'Export...', hotkey: 'Ctrl+E', enabled: () => !!tab(), disabledTitle: () => 'Open a recording first.', disabledHint: 'Open a recording first.', run: () => openDialog('export') }),
    ...(isDesktop() ? [F(2, { id: 'app.quit', label: 'Quit', hotkey: 'Ctrl+Q', run: () => window.close() })] : []),

    /* Edit */
    E(0, { id: 'edit.copyReadings', label: 'Copy readings', enabled: () => hasLink() && isFinite(readout.value.volts), disabledTitle: () => 'No readings.',
      run: () => { const r = readout.value; void copyText(`${voltText(r.volts, 6)}\t${eng(r.amps, 'A', 5)}\t${wattText(r.watts, 5)}`).then(ok => ok && showToast('Readings copied.', 1800, { kind: 'ok' })); } }),

    E(1, { id: 'edit.deleteSel', label: 'Delete selection', hotkey: 'Del', enabled: () => selToDelete(activeTab.value) !== null, disabledTitle: () => 'No selection.',
      run: () => { const id = selToDelete(activeTab.peek()); if (id !== null) removeSel(id); } }),
    E(1, { id: 'edit.clearSels', label: 'Delete all selections', enabled: () => selCount(activeTab.value) > 0, disabledTitle: () => 'No selection.', run: () => clearSels(activeTab.peek()) }),

    /* View */
    V(0, { id: 'view.live', label: 'Live', checked: () => activeTab.value === 0, run: () => (activeTab.value = 0) }),
    ...WINDOWS.map(([lab, s], i) => V(1, { id: `view.win.${s}`, label: lab, checked: () => win.value === s, run: () => (win.value = s) }, i === 0 ? 'Window' : undefined)),
    V(2, { id: 'view.logI', label: 'Log current', checked: () => logI.value, run: () => (logI.value = !logI.value) }),
    V(2, { id: 'view.fitY', label: 'Fit Y', hotkey: 'Y', checked: () => allFit.value, run: toggleFit }),
    V(2, { id: 'view.hold', label: 'Pause plot', hotkey: 'Space', checked: () => hold.value, enabled: () => activeTab.value === 0, disabledTitle: () => 'Open the Live tab first.', run: () => (hold.value = !hold.value) }),
    V(2, { id: 'view.back', label: 'Previous view', hotkey: 'Backspace', enabled: canBack, disabledTitle: () => 'No earlier view.', run: viewBack }),
    ...READOUTS.map(r => V(2, { id: `view.read.${r.id}`, sub: 'Readouts', label: `${r.id}: ${r.label}`, checked: () => readoutLayout.value === r.id, run: () => (readoutLayout.value = r.id) })),
    V(3, { id: 'view.lib', label: 'Instrument pane', hotkey: 'Ctrl+B', checked: () => shown('lib'), run: () => toggle('lib') }, 'Panels'),
    V(3, { id: 'view.side', label: 'Readings pane', hotkey: 'Ctrl+Shift+B', checked: () => shown('side'), run: () => toggle('side') }),
    V(3, { id: 'view.dock', label: 'Bottom panel', hotkey: 'Ctrl+J', checked: () => shown('dock'), run: () => toggle('dock') }),
    V(3, { id: 'view.mini', label: 'Instrument rail', checked: () => libMini.value, enabled: () => layout.value.lib.p === 'dock', disabledTitle: () => 'Dock the Instrument pane first.', run: () => (libMini.value = !libMini.value) }),
    V(3, { id: 'view.nextPane', label: 'Next pane', hotkey: 'Ctrl+F6', run: nextPane }),
    V(3, { id: 'view.resetLayout', label: 'Reset layout', run: resetLayout }),
    V(3, { id: 'view.resetSizes', label: 'Reset pane sizes', run: resetPaneSizes }),
    ...THEMES.map(t => V(4, { id: `theme.${t.id}`, sub: 'Theme', label: t.label, checked: () => themeId.value === t.id, run: () => pickTheme(t.id) })),
    V(4, { id: 'theme.next', label: 'Next theme', hotkey: 'Ctrl+Shift+L', hidden: false, run: () => { nextTheme(); showToast(`Theme: ${THEMES.find(x => x.id === themeId.value)!.label}`, 1500); }, priority: true }),
    ...(isDesktop() ? [0.8, 0.9, 1, 1.1, 1.25, 1.5] : []).map(z => // a browser has its own zoom
      V(4, { id: `ui.size.${z}`, sub: 'Interface size', label: `${Math.round(z * 100)} %`, checked: () => Math.abs(uiSize.value - z) < 0.001, run: () => setUiSize(z) })),
    ...([['I', 'Current'], ['V', 'Voltage'], ['P', 'Power']] as const).map(([k, n]) => V(5, { id: `view.track.${k}`, sub: 'Tracks', label: n, checked: () => tracks.value[k],
      enabled: () => !tracks.value[k] || tracksOn() > 1, disabledTitle: () => 'Keep one track shown.', run: () => setTrack(k, !tracks.value[k]) })),
    V(5, { id: 'view.track.own', sub: 'Tracks', label: 'Internal capacitor', checked: () => ownOn.value, run: () => setOwn(!ownOn.value) }),
    V(5, { id: 'view.track.relays', sub: 'Tracks', label: 'Relays', checked: () => relaysOn.value, run: () => setRelays(!relaysOn.value) }),
    V(5, { id: 'view.track.logic', sub: 'Tracks', label: 'Logic', checked: () => busOn.value, run: () => (busOn.value = !busOn.value) }),
    V(5, { id: 'view.track.gaps', sub: 'Tracks', label: 'Not measured', checked: () => gapsOn.value, run: () => setGaps(!gapsOn.value) }),
    // no menu row: View > Tracks has Logic for the track, Tools > Logic opens the panel
    { id: 'view.track.D', label: 'Logic panel', checked: () => shown('dock') && dock.value === 'Logic',
      run: () => { if (shown('dock') && dock.value === 'Logic') place('dock', 'rail'); else { place('dock', 'dock'); showDock('Logic'); } } },
    V(5, { id: 'view.notices', label: 'Notices', hotkey: 'Ctrl+I', checked: () => noticesOpen.value, run: toggleNotices, priority: true }),
    V(5, { id: 'view.plotOut', label: 'Plot in own window', checked: () => !!outs.value.plot, run: () => togglePart('plot') }),
    V(5, { id: 'view.barOut', label: 'Controls in own window', checked: () => !!outs.value.bar, run: () => togglePart('bar') }),
    V(5, { id: 'view.libOut', label: 'Instrument in own window', checked: () => !!outs.value.lib, run: () => togglePart('lib') }),
    V(5, { id: 'view.sideOut', label: 'Readings in own window', checked: () => !!outs.value.side, run: () => togglePart('side') }),
    V(5, { id: 'view.dockOut', label: 'Bottom panel in own window', checked: () => !!outs.value.dock, run: () => togglePart('dock') }),
    V(5, { id: 'view.monitor', label: 'Monitor', hotkey: 'Ctrl+M', checked: () => monOpen.value, run: toggleMonitor }),
    V(5, { id: 'view.full', label: 'Full screen', hotkey: 'F11', run: fullScreen, priority: true }),
    V(5, { id: 'palette', label: 'Command palette', hotkey: 'Ctrl+K', run: () => openDialog(dialog.value === 'palette' ? null : 'palette'), priority: true }),

    /* Instrument (mockup screen 12) */
    I(0, { id: 'unit.connect', label: 'Connect...', hotkey: 'Ctrl+L', run: () => openDialog('connect') }),
    I(0, { id: 'unit.disconnect', label: 'Disconnect', enabled: hasLink, disabledTitle: () => 'Not connected.', run: disconnect }),
    I(1, { id: 'unit.output', label: 'Output off', hotkey: 'Ctrl+O', hl: outOn, enabled: () => hasLink() && outOn() && !outLock(), disabledTitle: () => (hasLink() ? outLock() && outOn() ? outLock()! : 'Output is off.' : noLink()), run: () => { noteOff('by you'); void send('OUTP OFF'); }, priority: true }),
    { id: 'unit.outputOn', label: 'Output on', enabled: () => free() && !outOn() && !fault(), disabledTitle: () => (!free() ? lockWhy() : fault() ? 'Clear the fault first.' : 'Output is on.'), run: outputOn },
    I(1, { id: 'unit.zero', label: 'Zero current', hotkey: 'Z', enabled: canZero, disabledTitle: zeroWhy, run: zeroPress, priority: true }),
    I(1, { id: 'unit.curcal', label: 'Calibrate current...', enabled: () => canZero() && !noSet('CURCAL'), disabledTitle: () => zeroWhy() || (noSet('CURCAL') ?? ''), run: () => openDialog('curcal') }),
    I(1, { id: 'unit.dischargeNow', label: 'Discharge now', enabled: () => !noSet('RELAY') && !outOn(), disabledTitle: () => noSet('RELAY') ?? 'Turn the output off first.', run: () => void dischargeNow() }),
    I(2, { id: 'relay.output', label: 'Output relay closed', checked: () => ext.value['OUTP:REL'] === 'CLOS' || (ext.value['OUTP:REL'] !== 'OPEN' && outOn()), enabled: () => !noSet('RELAY') && (outOn() || ext.value['OUTP:REL'] === 'OPEN'), disabledTitle: () => noSet('RELAY') ?? 'Turn the output on first.',
      run: () => void send(`OUTP:REL ${ext.value['OUTP:REL'] === 'OPEN' ? 'AUTO' : 'OPEN'}`) }, 'Relays'),
    I(2, { id: 'relay.chargeFirst', label: 'Charge first', checked: () => ext.value['OUTP:REL:CHAR'] === '1', enabled: () => !noSet('CHARGE1'), disabledTitle: () => noSet('CHARGE1')!, run: () => void send(`OUTP:REL:CHAR ${ext.value['OUTP:REL:CHAR'] === '1' ? 'OFF' : 'ON'}`) }),
    I(2, { id: 'relay.discharge', label: 'Discharge relay closed', checked: () => unit.value.discharge === true, enabled: () => free() && !outOn(), disabledTitle: () => (free() ? 'Turn the output off first.' : lockWhy()), run: () => void send(`OUTP:DISC ${unit.value.discharge ? 'OFF' : 'ON'}`) }),
    I(2, { id: 'relay.autoDischarge', label: 'Auto discharge', checked: () => ext.value['OUTP:DISC:AUTO'] === '1', enabled: () => !noSet('RELAY'), disabledTitle: () => noSet('RELAY')!, run: () => void send(`OUTP:DISC:AUTO ${ext.value['OUTP:DISC:AUTO'] === '1' ? 'OFF' : 'ON'}`) }),
    I(4, { id: 'range.auto', label: 'Auto', hotkey: 'A', checked: () => unit.value.rangeAuto === true, enabled: free, disabledTitle: lockWhy, run: () => void send('CURR:RANG:AUTO ON') }, 'Current range'),
    range('Low', 0.0001, 0), range('Mid', 0.01, 1), range('High', 3, 2),
    I(5, { id: 'unit.calibrate', label: 'Calibrate...', run: () => openDialog('calibrate') }),
    I(5, { id: 'unit.selfTest', label: 'Start checks', enabled: hasLink, disabledTitle: noLink, run: () => void selfTest() }),
    I(5, { id: 'unit.firmware', label: 'Update firmware...', run: () => openDialog('firmware') }),
    { id: 'unit.clearFault', label: 'Clear fault', enabled: () => free() && fault(), disabledTitle: () => (fault() ? lockWhy() : 'No fault.'), run: () => void clearFault() },
    I(6, { id: 'settings', label: 'Settings...', hotkey: 'Ctrl+,', run: () => (settingsPage.value = 'Output') }),

    /* Capture */
    C(0, { id: 'cap.record', label: 'Record or stop', enabled: () => !!rec.value || hasLink(), disabledTitle: noLink, run: toggleRecord, hidden: true }),
    C(1, { id: 'cap.timed', label: 'Timed', checked: () => recMode.value === 'timed', enabled: () => !rec.value, disabledTitle: () => 'Recording.', run: () => pickMode('timed') }, 'Record mode'),
    C(1, { id: 'cap.manual', label: 'Until stopped', checked: () => recMode.value === 'manual', enabled: () => !rec.value, disabledTitle: () => 'Recording.', run: () => pickMode('manual') }),
    C(1, { id: 'cap.every', label: 'Every sample', checked: () => recRate.value === 0, enabled: () => !rec.value, disabledTitle: () => 'Recording.', run: () => setRecRate(0) }, 'Record rate'),
    C(1, { id: 'cap.means10k', label: '10 k means', checked: () => recRate.value === 10000, enabled: () => !rec.value, disabledTitle: () => 'Recording.', run: () => setRecRate(10000) }),
    C(1, { id: 'cap.means1k', label: '1 k means', checked: () => recRate.value === 1000, enabled: () => !rec.value, disabledTitle: () => 'Recording.', run: () => setRecRate(1000) }),
    C(1, { id: 'cap.means100', label: '100 means', checked: () => recRate.value === 100, enabled: () => !rec.value, disabledTitle: () => 'Recording.', run: () => setRecRate(100) }),
    C(2, { id: 'trig.arm', label: 'Arm or stop trigger', enabled: () => trigState.value !== 'off' || hasLink(), disabledTitle: noLink, run: () => (trigState.value !== 'off' ? disarm() : arm()) }, 'Trigger'),
    C(2, { id: 'trig.single', label: 'Single capture', checked: () => trig.value.mode === 'single', enabled: hasLink, disabledTitle: noLink, run: () => { setTrig({ mode: 'single' }); arm(); } }),
    C(2, { id: 'trig.settings', label: 'Trigger settings', run: () => showDock('Trigger') }),
    C(2, { id: 'trig.history', label: 'Trigger captures', run: () => showDock('Captures') }),
    { id: 'cap.keep', label: 'Keep last 30 s', enabled: () => hasLink() && !keeping.value, disabledTitle: () => (hasLink() ? 'Keeping.' : noLink()), run: () => void keepLast() },
    C(3, { id: 'cap.sequence', label: 'Sequence editor', run: () => openSequence() }),
    C(3, { id: 'cap.sweep', label: 'I/V sweep', run: () => openSweep() }),
    C(3, { id: 'cap.boot', label: 'Repeat start-up...', run: () => openBoot() }),

    /* Analysis */
    A(0, { id: 'ana.whole', label: 'Whole record', enabled: () => !!tab(), disabledTitle: () => 'Open a recording first.', run: () => { const t = tab()!; setView(t.id, [t.cap.t0, t.cap.t1]); } }),
    A(0, { id: 'ana.zoomAB', label: 'Zoom to A and B', enabled: () => { const c = cursors(); return c[0] !== null && c[1] !== null; }, disabledTitle: () => 'Set cursors A and B first.',
      run: () => { const t = tab()!, c = cursors() as [number, number]; setView(t.id, [Math.min(c[0], c[1]), Math.max(c[0], c[1])]); } }),
    A(1, { id: 'ana.battery', label: 'Battery life', run: showBattery }),
    A(1, { id: 'ana.hist', label: 'Histogram', run: () => showDock('Histogram') }),
    A(1, { id: 'ana.report', label: 'Recording report', enabled: () => !!tab(), disabledTitle: () => 'Open a recording first.', run: () => openDialog('recreport') }),
    A(1, { id: 'ana.math', label: 'Math', run: () => showDock('Math') }),
    A(1, { id: 'ana.measure', label: 'Measure', run: () => showDock('Measure') }),
    A(1, { id: 'ana.spectrum', label: 'Spectrum', run: () => showDock('Spectrum') }),
    reset('reset.all', 'Reset all', () => { for (const k of ['v', 'a', 'p'] as const) resetSince(k, 'all'); resetTop(); resetStats('all'); resetTotals(); }),
    reset('reset.v', 'Reset voltage', () => resetSince('v', 'all')),
    reset('reset.a', 'Reset current', () => resetSince('a', 'all')),
    reset('reset.p', 'Reset power', () => { resetSince('p', 'all'); resetTop(); }),
    reset('reset.stats', 'Reset window statistics', () => resetStats('all')),
    reset('edit.resetTotals', 'Reset totals', resetTotals),

    /* Tools */
    T(0, { id: 'tools.console', label: 'Console', hotkey: 'Ctrl+`', run: () => showDock('Console') }),
    T(0, { id: 'tools.logic', label: 'Logic', run: () => showDock('Logic') }),
    T(0, { id: 'tools.trigger', label: 'Trigger', run: () => showDock('Trigger') }),
    T(0, { id: 'tools.hardware', label: 'Hardware', run: () => showDock('Hardware') }),
    T(0, { id: 'tools.log', label: 'Log', run: () => showDock('Log') }),
    T(0, { id: 'tools.faults', label: 'Faults', run: () => showDock('Faults') }),
    T(0, { id: 'tools.activity', label: 'Activity', run: () => showDock('Activity') }),
    ...(isDesktop() ? [T(1, { id: 'tools.agents', label: 'Agent access', run: () => openDialog('agents') })] : []),
    T(1, { id: 'tools.settings', label: 'Settings...', run: () => (settingsPage.value = 'Output'), hidden: true }),

    /* Help */
    H(0, { id: 'help.guide', label: 'Guide', hotkey: 'F1', run: helpCommand, priority: true, keepFocus: true }),
    H(0, { id: 'help.keys', label: 'Keyboard shortcuts', hotkey: '?', run: () => openDialog('keys') }),
    H(0, { id: 'help.palette', label: 'Command palette', run: () => openDialog('palette'), hidden: true }),
    H(0, { id: 'help.news', label: "What's new", enabled: hasNews, disabledTitle: () => 'No list for this version.', run: openNews }),
    H(1, { id: 'help.update', label: 'Check for updates', run: () => (updateOpen.value = true) }),
    H(1, { id: 'help.report', label: 'Report a problem...', run: () => openDialog('report') }),
    H(1, { id: 'help.about', label: 'About PowerAnalyzer', run: () => openDialog('about') }),

    /* keys with no menu row */
    { id: 'esc', label: 'Close menu or dialog', hotkey: 'Esc', hidden: true, priority: true,
      run: () => { if (openMenu.value) openMenu.value = null; else if (dialog.value) dialog.value = null; else if (settingsPage.value) settingsPage.value = null; else if (updateOpen.value) updateOpen.value = false;
        else if (mainSel.value?.tab === activeTab.value) removeSel('main'); else if (toolSel.value !== null) toolSel.value = null; } },
    { id: 'menu.f10', label: 'Open the menu bar', hotkey: 'F10', hidden: true,
      run: () => { openMenu.value = 'File'; requestAnimationFrame(() => document.querySelector<HTMLButtonElement>('.menu .drop button:not(:disabled)')?.focus()); } },
  ];
  registerAll(cmds);
}
