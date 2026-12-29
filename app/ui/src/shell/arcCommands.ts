// Menu rows, keys and the tab menu rows of the recording screens: undo and history, projects, crop, downsample, info.
// Keys that differ from the mockup: Crop is Ctrl+Shift+K (Ctrl+K is the command palette) and Open project is
// Ctrl+Shift+O (Ctrl+O is Output off).
import { effect } from '@preact/signals';
import { registerAll, commandsVersion, hotkeyOf, type Command } from './commands';
import { tabs, activeTab } from '@/state/capture';
import { canUndo, canRedo, undoLabel, redoLabel, undo, redo } from '@/state/history';
import { canReopen } from '@/state/historyWatch';
import { confirmBox } from './ConfirmBox';
import { cropSpan, cropTab } from '@/state/recedit';
import { refOf, refsFull, removeRef, useAsRef } from '@/state/refs';
import { infoFor, downFor, renameFor, histOpen } from '@/state/arcui';
import { newProject, pickProject, saveProject, openRecent, recents, projName } from '@/state/project';
import { openDialog, showToast } from '@/state/ui';

const tabNow = () => tabs.value.find(t => t.id === activeTab.value);
const needTab = () => 'Open a recording first.';
/** Asked only when the open recordings are too large for Undo. */
const askNew = () => {
  const n = tabs.peek().length;
  if (!n || canReopen()) { newProject(); return; }
  confirmBox.value = { title: 'New project', text: `Closes ${n} recording${n === 1 ? '' : 's'}. This cannot be undone.`, act: 'Close', run: async () => newProject() };
};
const needSpan = () => 'Select a span first.';
const isField = (t: EventTarget | null) => t instanceof HTMLElement && (t.isContentEditable || /^(INPUT|TEXTAREA)$/.test(t.tagName));

/** Ctrl+Z, Ctrl+Y and Ctrl+Shift+Z in a text field stay the field's own: the registry never sees them there. */
let guarded = false;
function guardFields() {
  if (guarded) return; guarded = true;
  window.addEventListener('keydown', e => {
    if (!(e.ctrlKey || e.metaKey) || e.altKey || !isField(e.target)) return;
    const k = e.code;
    if (k === 'KeyZ' || k === 'KeyY') e.stopImmediatePropagation();
  }, true);
}

export function registerArcRec() {
  guardFields();
  const mk = (path: string, group: number, c: Omit<Command, 'menuPath' | 'group'>): Command => ({ ...c, menuPath: path, group });
  const recents8: Command[] = Array.from({ length: 8 }, (_, i) => mk('', 0, { id: `proj.recent.${i}`, label: '', run: () => {}, hidden: true }));
  const none = mk('File/Open recent/None', -2, { id: 'proj.recent.none', label: 'None', enabled: () => false, disabledTitle: () => 'No recent projects.', run: () => {}, hidden: true });
  const fillRecents = () => {
    const list = recents.value;
    recents8.forEach((c, i) => {
      const r = list[i];
      c.label = r?.name ?? ''; c.menuPath = r ? `File/Open recent/${r.name}` : undefined; c.group = -2;
      c.run = () => { if (r) void openRecent(r.name); };
    });
    none.menuPath = list.length ? undefined : 'File/Open recent/None';
  };
  fillRecents();
  const undoCmd: Command = mk('Edit/Undo', -2, { id: 'edit.undo', label: 'Undo', hotkey: 'Ctrl+Z', enabled: () => canUndo.value, disabledTitle: () => 'Nothing to undo.', run: () => { undo(); } });
  const redoCmd: Command = mk('Edit/Redo', -2, { id: 'edit.redo', label: 'Redo', hotkey: 'Ctrl+Y / Ctrl+Shift+Z', enabled: () => canRedo.value, disabledTitle: () => 'Nothing to redo.', run: () => { redo(); } });
  Object.defineProperty(undoCmd, 'label', { get: () => (canUndo.value ? `Undo ${undoLabel.value}` : 'Undo') });
  Object.defineProperty(redoCmd, 'label', { get: () => (canRedo.value ? `Redo ${redoLabel.value}` : 'Redo') });
  const cmds: Command[] = [
    undoCmd, redoCmd,
    mk('Edit/History...', -1, { id: 'edit.history', label: 'History...', hotkey: 'Ctrl+H', run: () => { histOpen.value = !histOpen.value; } }),

    mk('File/New project', -3, { id: 'proj.new', label: 'New project', hotkey: 'Ctrl+N', run: askNew }),
    mk('File/Open project...', -3, { id: 'proj.open', label: 'Open project...', hotkey: 'Ctrl+Shift+O', run: () => void pickProject() }),
    ...recents8, none,
    mk('File/Save project', -1.5, { id: 'proj.save', label: 'Save project', hotkey: 'Ctrl+S', hl: () => false, run: () => void saveProject(false) }),
    mk('File/Save project as...', -1.5, { id: 'proj.saveas', label: 'Save project as...', hotkey: 'Ctrl+Shift+S', run: () => void saveProject(true) }),

    mk('Analysis/Recording info', 2, { id: 'rec.info', label: 'Recording info', hotkey: 'I', enabled: () => !!tabNow(), disabledTitle: needTab, run: () => { infoFor.value = activeTab.value; } }),
    mk('Analysis/Crop to selection', 2, { id: 'rec.crop', label: 'Crop to selection', hotkey: 'Ctrl+Shift+K', enabled: () => !!tabNow() && !!cropSpan(activeTab.value), disabledTitle: () => (tabNow() ? needSpan() : needTab()), disabledHint: 'Select a span first.', run: () => void cropTab(activeTab.value) }),
    mk('Analysis/Downsample...', 2, { id: 'rec.down', label: 'Downsample...', enabled: () => !!tabNow(), disabledTitle: needTab, run: () => { downFor.value = activeTab.value; } }),
    mk('Analysis/Rename recording', 2, { id: 'rec.rename', label: 'Rename recording', hotkey: 'F2', enabled: () => !!tabNow(), disabledTitle: needTab, run: () => { infoFor.value = null; renameFor.value = activeTab.value; } }),
  ];
  registerAll(cmds);
  // The recents list follows the signal: the same objects are changed and the menus asked to draw again.
  effect(() => { void recents.value; void projName.value; fillRecents(); commandsVersion.value = commandsVersion.peek() + 1; });
}

/** Rows of a recording tab's menu (TabMenu): not registered, so their keys belong to the active-tab commands above. */
export function tabRows(id: number, c: (id: string, label: string, run: () => void, extra?: Partial<Command>, group?: number) => Command): Command[] {
  const span = () => cropSpan(id);
  return [
    c('rename', 'Rename', () => { infoFor.value = null; renameFor.value = id; }, { hotkey: hotkeyOf('rec.rename') }, 0),
    c('info', 'Recording info', () => { infoFor.value = id; }, { hotkey: hotkeyOf('rec.info') }, 0),
    c('crop', 'Crop to selection', () => void cropTab(id), { hotkey: hotkeyOf('rec.crop'), enabled: () => !!span(), disabledTitle: needSpan }, 1),
    c('down', 'Downsample...', () => { downFor.value = id; }, {}, 1),
    refOf(id) ? c('ref', 'Remove reference', () => removeRef(id), {}, 1)
      : c('ref', 'Use as reference', () => { useAsRef(id); }, { enabled: () => !refsFull(), disabledTitle: () => 'Five references at most.' }, 1),
    c('export', 'Export...', () => { activeTab.value = id; openDialog('export'); }, { hotkey: hotkeyOf('file.export') }, 2),
  ];
}
void showToast;
