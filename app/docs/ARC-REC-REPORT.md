# ARC-REC report: crop, downsample, undo, projects, recording info

2026-12-21, agent B. Mockups 48 to 51. Code in `app/ui/src/`. No git, no board.
Build folder `D:/pio-build/PowerAnalyzer-app/ui-agentB`, card folder `dist-agentB`, my server on 5324 (stopped by PID).
Checks: `typecheck` 0 errors, `test` 42 of 42 pass (arc.test.mjs adds 8), `device` pass.
Shots (2558x1270, demo unit): `D:/pio-build/PowerAnalyzer-app/shots/impl-48.png` (also `-menu`, `-cropped`, `-down`), `impl-49.png` (`-toast`, `-menu`, `-back`), `impl-50.png` (`-menu`, `-warn`, `-reopened`), `impl-51.png` (`-renamed`). Scripts `impl-48.mjs` to `impl-51.mjs` and `arcB-common.mjs` in the same folder.
[V] = run in headless Chrome. [I] = code only.

## New files
`state/history.ts`, `state/historyWatch.ts`, `state/cropmath.ts`, `state/cloudhint.ts`, `state/recedit.ts`, `state/selspan.ts`, `state/project.ts`, `state/arcui.ts`, `shell/ArcPop.tsx`, `shell/RecInfo.tsx`, `shell/Downsample.tsx`, `shell/ArcRec.tsx`, `shell/arcCommands.ts`, `styles/arc-rec.css`, `tests/arc.test.mjs`.

## Edits to shared files (small)
- `App.tsx`: 3 imports, `registerArcRec()`, `<ArcRec />`, `arcBlocking` in the hotkey block test.
- `TabMenu.tsx`: rows from `tabRows()`, Close rows moved to group 3 with Ctrl+W.
- `main.tsx`: imports `arc-rec.css`.
- `capture.ts`: `CapHeader` gets optional `parts`, `note`, `from`; `Capture.note`; `get uncorrected`; joined parts write `parts` into the header.
- `record.ts`: a one-file browser recording keeps its saved file as `cap.source` (so Crop, Downsample and Export work on it).

## Undo stack API (`state/history.ts`)
```ts
import { push, batch } from '@/state/history';
push({ label: 'Rename "a"', undo: () => ..., redo: () => ..., merge?: 'key' });  // after the change is made
batch('New project', () => { ... });   // every entry pushed inside becomes one
```
`merge: 'key'` folds a burst (a drag, within 1.5 s) into one entry. `undo`/`redo` must be safe to repeat. `isReplaying()` is true while they run. A failing undo leaves the position and shows a toast.
`historyWatch.ts` records, from the signals, with no call needed: recordings opened and closed, selections saved, renamed, moved and deleted, overlay set, moved and removed. A rename within 10 s of a save folds into "Save selection "Boot"". `labelNext('Crop x')` names the next recording that appears. Selection code (agent A) needs no change: save, rename and delete land in the history and undo correctly [V: `impl-49`, Ctrl+Z, Ctrl+Y, click to go back]. Delete shows the toast `Selection "x" deleted.` with an Undo link [V].

## 48 Crop and Downsample
- Tab menu: Rename F2, Recording info I, Crop to selection, Downsample..., Overlay on Live, Export... Ctrl+E, Close Ctrl+W (plus Close others, Close all) [V]. The same commands are in Analysis for the active tab.
- Crop takes the saved or dragged selection of the tab, else cursors A and B. With the raw file (`cap.source`) it cuts the PAS1 stream at a sample: codes and flags copied byte for byte, from a voltage sample to a current sample, losses inside the span kept. The new recording is read through the engine again. Test: the engine rows of the crop equal the source rows point for point (value, gap flag, range), for five spans, and a whole-record crop gives the same counters and size [V, node test]. Page run: a 30 to 58 % span of a 2.02 s recording gave 566 ms, 226,520 samples per channel, lost 0 [V].
- Without a raw file (trigger captures, downsamples) crop copies the span's rows; totals come from the pyramid's exact sums (sd is NaN, nothing shows it).
- Downsample rates 100 k, 10 k, 1 k, 100; mean, min and max per step. With the raw file the engine is run again at the new rate over every raw sample, so totals, counters and charge equal the source (627.6 uC both) [V]. Without it, rows are combined (min of mins, max of maxes, means weighted by valid samples, test vs a scan of the rows [V, node test]). Rates the rows cannot make are greyed with the reason. "New size" is rows x 82 B (the size in memory and in a project).
- Result is a new tab (`name-crop`, `name-10k`), undoable.

## 49 Undo, redo, history
Edit menu: `Undo <action>` Ctrl+Z, `Redo` Ctrl+Y (or Ctrl+Shift+Z), `History...` Ctrl+H [V]. History popover lists entries with time, the current one in the accent colour, undone ones dimmed, click goes there [V]. Ctrl+Z and Ctrl+Y inside a text field stay the field's own.
Rename of a recording (F2, tab menu, Info), Crop, Downsample, note and projects are pushed too.

## 50 Projects
File: New project Ctrl+N, Open project..., Open recent >, Save project Ctrl+S, Save project as... Ctrl+Shift+S [V].
`.paproj` = line `PAPROJ1`, one JSON line (manifest), data. Holds every open recording (raw recordings as their `.pacap` bytes, others as row arrays), selections (on recordings), names, notes, overlay, tab view and the active tab, and every localStorage key under `pa.` except the device list, palette history, notes and recents. The file is a Blob of the sources' own blobs: nothing big is copied. Saved with the save picker (stream), a folder handle, the desktop dialog or a download.
Open restores recordings through the engine, rows exactly, selections and overlay on the new tab ids, then settings: theme, readout, interface size, selection and monitor settings and recording mode apply at once; other keys are written and apply at next start (a toast says so). Round trip [V]: 2 recordings (raw and 1 k rows), 1 selection saved (5.07 MB), New project, open: both tabs, the selection back with the same numbers, Open recent lists it.
Save dialog: Name, Folder (Choose folder where the browser has a directory picker), Holds, Size, `.paproj`. Cloud warning text `Cloud-synced folder. Save to a local drive.` as the red box when the folder or file name hints at OneDrive, Dropbox, Google Drive, iCloud or a G: drive (test `cloudHint`), and as a short note under Folder while the path cannot be known [V, `impl-50-warn`].

## 51 Recording info
Popover from the tab menu or key I: Started, Length, Sample rate, Samples, Lost, Parts, Unit, Firmware, Calibration, Output, Range, Readings, editable Note, with Rename and Copy [V]. Note is saved with the recording: in the header of crops and downsamples, in projects, and in localStorage by start time so reopening the same file finds it [V reopen in the same page].
Header gaps (shown "-"): Firmware, Calibration, Range settings. Also missing from the header: CV or CC mode (Output shows set voltage and limit only), output relay state, auto-range limits. The firmware or the app must write these into `CapHeader` when recording starts.

## Decisions and deviations
- Keys: Crop is **Ctrl+Shift+K** (Ctrl+K is the command palette) and Open project is **Ctrl+Shift+O** (Ctrl+O is Output off). The menus show these.
- Ctrl+N is taken by Chrome in a normal browser window (new window); it works in the desktop app and an app-mode window.
- Downsample has no raw file format: it exists as a tab and inside projects, not as its own `.pacap`.
- Browser tabs cannot show a full path, so the cloud check reads names only.

## Gaps
- Crop and Downsample use the raw file only when the tab has it: recordings opened from a file, a one-file browser recording. Desktop-app recordings (Rust writes the file) and multi-part recordings made in the browser have no `source` yet: crop falls back to rows, downsample to rows. A Rust command to read a recording by path would close this.
- Notes are not written into the original `.pacap` (a browser cannot rewrite a file); Export writes the file unchanged.
- Projects with several GB of raw data on the desktop app go through `save_bytes` (base64 in memory); the browser path streams.
- Open recent keeps file handles in IndexedDB (Chromium); elsewhere it asks for the file.
- Not run in the Tauri window. Undo of a recording close keeps the recording in memory while it is in the 60-entry stack.
- A recording that changes run (firmware restart) is refused by crop ("several runs").
- Other agents' settings keys written by an open project apply at next start unless listed above.

STATUS: DONE
