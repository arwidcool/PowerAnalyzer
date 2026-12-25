// Menu rows and keys of the plot's time tools: clock, snap, marks, moving about.
import { registerAll } from './commands';
import { activeTab } from '@/state/capture';
import { clockOn, clockWhy, setClock } from '@/state/clock';
import { snapOn, setSnap } from '@/state/snap';
import { addMark, startMarks } from '@/state/marks';
import { watchRunningMarks } from '@/state/record';
import { link } from '@/state/stream';
import { showToast } from '@/state/ui';
import { goEvent, markTime, pan, plotTab, zoomBy } from './plotNav';

/** The key that switched snap on or off, until it is let go. A long press puts it back. */
let held: { code: string; at: number; was: boolean } | null = null;
addEventListener('keyup', e => {
  if (!held || e.code !== held.code) return;
  if (performance.now() - held.at > 350) setSnap(held.was, false);
  else setSnap(!held.was);
  held = null;
}, true);
addEventListener('blur', () => { if (held) { setSnap(held.was, false); held = null; } });
function snapKey() {
  const e = window.event;
  if (!(e instanceof KeyboardEvent) || e.type !== 'keydown') { setSnap(!snapOn.peek()); return; }
  if (held) return;
  held = { code: e.code, at: performance.now(), was: snapOn.peek() };
  setSnap(!held.was, false);
}

export function registerPlotCommands() {
  startMarks(); watchRunningMarks();
  const none = { enabled: () => plotTab() !== null, disabledTitle: () => 'No plot open.' };
  const plot = { enabled: () => plotTab() !== null && (plotTab() !== 0 || !!link.value), disabledTitle: () => 'No plot open.' };
  registerAll([
    { id: 'plot.clock', label: 'Clock time', menuPath: 'View/Clock time', group: 2, checked: () => clockOn.value && !clockWhy(activeTab.value), enabled: () => !clockWhy(activeTab.value),
      disabledTitle: () => clockWhy(activeTab.value) ?? '', run: () => setClock(!clockOn.value) },
    { id: 'plot.snap', label: 'Snap to edges', hotkey: 'S', menuPath: 'View/Snap to edges', group: 2, checked: () => snapOn.value, run: snapKey },
    { id: 'plot.left', label: 'Pan left', hotkey: 'Left', menuPath: 'View/Move plot/Pan left', group: 2, ...none, run: () => pan(-0.2) },
    { id: 'plot.right', label: 'Pan right', hotkey: 'Right', menuPath: 'View/Move plot/Pan right', group: 2, ...none, run: () => pan(0.2) },
    { id: 'plot.zoomIn', label: 'Zoom in', hotkey: 'Up', menuPath: 'View/Move plot/Zoom in', group: 2, ...none, run: () => zoomBy(0.5) },
    { id: 'plot.zoomOut', label: 'Zoom out', hotkey: 'Down', menuPath: 'View/Move plot/Zoom out', group: 2, ...none, run: () => zoomBy(2) },
    { id: 'plot.prev', label: 'Previous event', hotkey: 'Shift+Left', menuPath: 'View/Move plot/Previous event', group: 2, ...none, run: () => goEvent(-1) },
    { id: 'plot.next', label: 'Next event', hotkey: 'Shift+Right', menuPath: 'View/Move plot/Next event', group: 2, ...none, run: () => goEvent(1) },
    { id: 'mark.add', label: 'Add mark', hotkey: 'M', menuPath: 'Edit/Add mark', group: 1, ...plot,
      run: () => { const m = markTime(); if (m) addMark(m.tab, m.t); else showToast('Point at the plot first.', 2500); } },
  ]);
}
