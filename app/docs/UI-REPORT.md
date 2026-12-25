# UI report: BetterSPICE parity and the missing mockup screens

Run of 2026-12-21, UI agent. Code in `app/ui/src/` only. No commit.
Checks after each step: `node scripts/ui.mjs typecheck` and `build` (pass). At the end of each phase: `node scripts/ui.mjs device` (pass, app.js 217 kB, 70.6 kB gzip).
Regression scripts: plotshot, menus, rec, trig all pass, with no console or page errors. They are copied to `D:/pio-build/PowerAnalyzer-app/shots/ui/` and pointed at my own server on 5330.
New scripts in the same folder:
- `shell.mjs`: palette, themes, menus by keyboard, Connect, Calibrate, Hardware, plot hover, zoom box, plot menu, resizer, fault screen. 11 of 11 PASS at both sizes.
- `read.mjs`: readouts A/B/C, wheel step, left tabs, sequence.

Shots: `D:/pio-build/PowerAnalyzer-app/shots/ui/ui-wide-*.png` (2558x1270) and `ui-small-*.png` (1705x846 at DPR 1.5).
[V] means verified in a headless shot or a script. [I] means inferred from the code only.

Decisions I made while the owner was asleep are marked **Decision** below.

## Phase 1: shell parity (BS-PARITY section 19)

| Gap | What changed | Shot | Status |
|---|---|---|---|
| 3 Commands, Ctrl+K | `shell/commands.ts` (registry, hotkeys, fuzzy search) and `coreCommands.ts` (every menu item). `Palette.tsx` keeps recent commands. | ui-*-palette | [V] |
| 4 Modal | `Modal.tsx` traps focus, Enter runs the primary button, focus goes back on close. Every dialog uses it. | ui-*-connect, -calibrate | [V] |
| 2 Menus | `MenuBar.tsx` is built from the registry, with fly-outs. Keys: F10, the arrows, Esc. Disabled rows say why. "Check for updates" works and `<UpdatePanel />` is still mounted. | ui-*-menu-view-theme, -menu-instrument | [V] |
| 5 Toolbar fold | `ToolFold.tsx` hides groups by priority and puts them in a More menu. Titles come from the commands. | ui-small-after (3 groups folded with readouts A/B) | [V] |
| 10 Toasts | `state/ui.ts` showToast (at most 3, hover holds, action button) and `Toasts.tsx`. Activity log in the dock. | ui-small-fault | [V] |
| 1 Themes | Dark, Graphite, Slate, Gray and Light. Ctrl+Shift+L, View > Theme, saved. Canvases redraw. | ui-*-light | [V] |
| 11 Resizers | `Dock.tsx` Resizer on the left and right panes and the dock. Double-click resets, arrow keys move 16 px, sizes are saved. | shell.mjs: drag gave 380 px | [V] |
| 17 Status bar | Faults pill opens the Faults tab, F1 opens the keys, long items hide below 1180 px. | all shots | [V] |
| 18 Number entry | `Fld` takes wheel and Up/Down (Shift for ten steps) and shows an error toast for a bad entry. New `DigitFld` steps the digit under the pointer, Enter types a value. | read.mjs: 3.3000 to 3.4000 V | [V] |
| 14 Error boundaries | `PanelBoundary` on the panes, the plot and the dock body, with "Reload panel". | - | [I] |
| 20-23 Icons, splash, context menu | Splash wordmark with the orange rule and "SOURCE · MEASURE · STREAM". The browser menu is blocked in the capture phase (text fields keep it). Icons open, save and plus were added. | - | [V] splash in code, [I] look |
| 25 Interface size | View > Interface size, 80 to 150 %. | - | [I] see below |
| 9 Hover card | HTML `.wave-tip` card. Each row shows the column's min to max, never an average. Empty columns say "Gap" or "No data". The crosshair stays on the canvas. Live and review both use it. | ui-*-hover: "3.8641 µA to 4.5698 µA" | [V] |
| 6 Zoom, pan | Wheel zooms about the pointer (about now while following). Left drag draws a zoom box. Shift, Ctrl, middle or right drag pans. Double-click follows now again and turns Fit Y on. Right click opens the plot menu. | ui-*-plotmenu | [V] |
| 7 Export | Plot menu: Save plot as PNG (`save_bytes`), Save shown as CSV (one row per column with min, max, range and a gap flag, through `csv_begin/append/end`), Copy values here. Export dialog (10) for recordings. | - | [I] desktop save, no Tauri run here |
| 8 Plot speed | A polyline over empty columns was already there. | - | Left: cached static layer |

**Decision:** Interface size calls webview `setZoom` on the desktop app. Capabilities hold only `core:default`, `core:event:default` and `core:window:default`, so the call will probably be refused. If it is, the toast says "Interface size failed: ... Update the app." The Rust agent must add `core:webview:allow-set-webview-zoom`. In the browser a toast points to Ctrl+plus and Ctrl+minus.

## Phase 2: mockup screens

| Screen | What | Shot | Status |
|---|---|---|---|
| 05 Connect | Saved units, this unit, Demo, Add address, VISA string with Copy, connect at start. **Decision:** "Scan again" is greyed "Not built yet." (no discovery command). "View only" is greyed "Not in the firmware yet." | ui-*-connect | [V] |
| 06 Fault | `?fault=ovp` in the demo. Red banner, Faults tab with a count pill, record and output refused with a toast, Clear fault does `SYST:FAUL:CLE` then reads back. **Decision:** "Show the moment" became "Show faults": the firmware gives no trip time. | ui-*-fault | [V] |
| 07 Calibrate | Step 1 (output off, no fault) is checked live. Steps 2 to 6 and Next point are greyed "Not in the firmware yet." because there is no CAL command. | ui-*-calibrate | [V] |
| 10 Export | pacap (opened files, whole range), CSV every sample (only when the rows are every sample), CSV per block (mean, min, max, gap flag). Report is greyed. Lost samples are shown. | - | [I] no shot, needs a recording tab |
| 04 Sequence | Capture > Sequence editor opens a "Sequence" tab. Steps can be edited, previewed, saved and imported as CSV. **Decision:** Run is greyed "Not in the firmware yet." Sine, Square and From capture are greyed "Not built yet." | ui-wide-sequence | [V] |
| 11 Agent access | Console tab side: SCPI host:5025 and the VISA string are live. The agent port is greyed "Not built yet." | - | [I] |
| 13 Light theme | Light theme across the whole shell. | ui-*-light | [V] |
| 14 Hardware | `SYST:HARD?` every 100 ms gives 20 bits plus input voltage and pump. `SYST:PAN?` gives the front panel and fan. Logic and trigger port are greyed. | ui-*-hardware | [V] |
| 22-24 Readouts | View > Readouts A, B or C, saved. **C is the default**: the tall instrument bar with the output button, CV/CC badge, digit fields for set voltage and current limit, big V/I/P with mean, min and max over every raw sample of the window, and range, zero, trigger, settings and record. A: the strip above the plot. B: the right pane becomes the instrument panel with presets, and protection moves to the left pane. | ui-*-readC, -readA, -readB | [V] |
| 25-27 Left tabs | Bottom of the left pane: Statistics (window duration, mean, min and max current, mean power, charge, energy, Copy), Trigger and logic (the live trigger settings and Arm; logic lines greyed), Events (range changes from the stream; click jumps the plot there). | ui-*-left-trigger, -left-events | [V] |

**Decision:** The CV/CC badge is worked out from the readings (CC when the current is at 98 % of the limit or more), because the firmware has no mode query. Its tooltip says "From the readings". [I]
**Decision:** Remote sense moved into Relays, as in the mockup's noSource layout, and it now sends `SYST:RSEN`. The Source section is gone because readouts A, B and C all hold the set fields. The Channels list was replaced by the tabs from mockups 25-27.

## What is left

- Gap 8: cache the plot's static layer (grid and labels).
- Gap 21: fonts are Latin only. Latin-ext subsets are not added.
- The plot cursors on the live view (review has them).
- Histogram (dock tab and Analysis menu) is greyed "Not built yet."
- Export dialog shot with a recording tab open. The desktop PNG/CSV save has not been run in Tauri.
- Interface size needs the Tauri capability above.
- The sequence tab still shows the plot tool buttons in its tab row.
- Firmware commands that would turn greyed items live: CAL, zero, discharge now, output relay, auto discharge, auto-range mode and limits, OCP, trip delay, short guard, LDO power limit, sequence run, trigger port, logic lines, mode (CV/CC) query, fault time.

Server on 5330 (my own) was stopped by PID at the end.

## Wave 2

12-21 overnight, second UI agent. Shots in `D:/pio-build/PowerAnalyzer-app/shots/ui2/` (`w2-wide-*` at 2558x1270, `w2-small-*` at 1705x846 DPR 1.5, `nr-*` for the checks not run in wave 1). [V] = checked headless in the browser build with the Tauri mock, [I] = written, not run for real.

1. Desktop wiring.
   - Crash prompt at start after an unclean exit (`crash_state`): file, size and folder of the partial .pacap, Copy path, Open recording, Close. `Dialogs.tsx` `CrashPrompt`, `checkCrash()` from App mount. Shot `w2-wide-crash.png`. No mockup screen for it, compared with the About dialog style. [V] with mock, [I] in Tauri.
   - A partial .pacap (cut mid-frame at 55 %) opens and reads 16.5 of 30 s, no errors: `partial.mjs`, shot `nr-partial.png` [V].
   - About box from `app_info` plus engine version, format PACAP1, unit address and firmware. Shot `w2-wide-about.png` [V mock].
   - Report a problem (Help menu, gap 15): description plus a read-only report, Copy report and Open issue page. No Send: no endpoint yet. Footer "Nothing is sent from here." Shot `w2-wide-report.png` [V].
   - Plot export: PNG through `save_bytes` with a legend strip and no crosshair (`w2-wide-export.png`), CSV through `csv_begin/append/end` in the desktop build. The browser build keeps the download. [V mock, I in Tauri].
   - Close while recording: the desktop question is in Rust (other agent). The browser build asks through beforeunload. [I].
2. Interface size (gap 25): `core:webview:allow-set-webview-zoom` added to `src-tauri/capabilities/default.json` (the only src-tauri edit). View > Interface size calls `set_webview_zoom`. [V mock].
3. Plot.
   - Static layer cached per canvas, key built from view, tick, fit, log, cursors, fonts and theme. Pointer moves only paint the tip: 40 moves in 276 ms under hold. Live and review. [V].
   - Bars switch to a 1.5 px polyline with miter joins when a column holds under one sample: each column still drawn min to max, broken at gaps, lone samples dotted. Shot `w2-wide-polyline.png` [V].
   - Hover card shows the column's min to max. An empty column snaps to the nearest sample, never across a gap. Shot `w2-wide-hold-hover.png` [V].
   - Live cursors A/B: cursor tool, click A, Shift+click B. The first click holds the view so the cursors stay put. Legend reads span, I mean, P mean (exact engine sums) and Q. Shot `w2-wide-cursors.png` [V].
   - Histogram dock tab (mockup 02): raw 400 kSPS samples of the shown window, or A to B, log bins for current, bars shaded by range, zero or below counted apart in red. Live covers the last 30 s of raw stream (RAW_KEEP now 30 s). A tab that holds blocks only says to open its .pacap. Shots `w2-wide-histogram.png`, `w2-wide-histogram-ab.png`, compared with mockup 02 [V]. 30 s file: 12,008,996 raw samples [V].
4. Fonts (gap 21): latin-ext Barlow and JetBrains Mono with unicode-range. fonts.css is linked in index.html with preloads, so the first frame has Barlow. The device build maps them to 8.3 names. [V].
5. Checks not run in wave 1.
   - 3840x2160 at DPR 1 and 1.5: plot sharp, no page scroll. `nr-4k-1.png`, `nr-4k-1.5.png` [V].
   - Five themes with no unit: no errors. `nr-theme-*.png` [V]. Fixed here: the no-link toast said "No link to the unit" twice, and "Readings Uncorrected" showed with no unit. Both fixed.
   - 30 s recording, saved (72.8 MB), reopened in 4.0 s, length 30 s, histogram from the file [V].
   - Fixed here: a reopened recording's A to B charge was about 20 % high. The engine takes a whole number of samples per block (400000 / rate, rounded down), and the UI used 1 / rate as block length. `capture.ts` `blockFor()` now gives the real block rate, and the review charge and energy use the engine's exact sums. Check: pane charge 9.404 mC equals the engine total 9.404 mC [V].

Checks: typecheck, build, test (2 pass), device (19 files), sd-launch ALL PASS (it uses port 5322, which was free; nothing else touched there), runall (plotshot, menus, rec, trig, read, probe2, shell wide and small), wave2 wide and small, notrun all, partial: all pass, no console errors.

Decisions:
- Crash prompt opens the file picker: there is no command to read a file by path.
- Report has no Send until the owner names an endpoint. The issue page is the PowerAnalyzer GitHub repo.
- A cursor click holds the live view.
- Live histogram is limited to the last 30 s of raw stream. Longer windows say so.

## What is left after wave 2

- Nothing here was run in the real Tauri window: crash prompt, About, save_bytes, CSV, zoom and the close question are mock-tested only.
- Report Send waits for an endpoint.
- Histogram for a recording tab whose .pacap is no longer reachable: note only.
- Live histogram on a 30 s window counts 12 M samples per pass. Recount time not measured: it waits 5 times the last count, at least 1 s.
- Wave 1 leftovers still open: sequence tab tool buttons, firmware commands for greyed items.

Server on 5350 (my own) stopped by PID at the end.

STATUS: DONE

## Parity sweep

12-21 overnight, last agent. Each of the 26 gaps of BS-PARITY section 19 checked in the code, not in the reports. Paths are under `app/ui/src/` unless they start with `src-tauri/`. Line numbers are from before this sweep's edits where the file was not changed. Shots in `D:/pio-build/PowerAnalyzer-app/shots/par/`. [V] = checked headless, [I] = code only.

| # | Item | Before | Now | Proof |
|---|---|---|---|---|
| 1 | Themes | Done | Done | `state/ui.ts` 22-59 (ids, data-ground, data-theme, saved), `shell/coreCommands.ts` 99-100 (View > Theme, Ctrl+Shift+L) [V] |
| 2 | Menus by keyboard, fly-outs | Done | Done | `shell/MenuBar.tsx` 2, 35-37, 120-135 (F10, arrows, `role=menu`, `.msub`) [V shell.mjs] |
| 3 | Command registry, Ctrl+K | Done | Done | `shell/commands.ts` 101-112, `shell/coreCommands.ts` 103, `shell/Palette.tsx` [V] |
| 4 | Modal | Done | Done | `shell/Modal.tsx` 2-34 (focus trap, Enter, focus back, `role=dialog`) [V] |
| 5 | Toolbar fold | Done | Done | `shell/ToolFold.tsx` 33 (ResizeObserver), 43 (More menu) [V wave 1] |
| 6 | Plot zoom, pan, menu | Done | Done | `shell/App.tsx` onWheel 442, zoom box, `shell/PlotMenu.tsx` [V shell.mjs] |
| 7 | Plot export | Done | Done | `shell/PlotMenu.tsx` png/csv, `src-tauri/src/lib.rs` 188-189 (`save_bytes`, `csv_begin`) [V mock, I in Tauri] |
| 8 | Plot fidelity | Partial | Partial | Done: cached static layer `shell/plot.ts` 146, polyline, DPR `plot.ts` 28, 80. Level pyramid done 12-21 (see "Plot pyramid"). Open: WebGL path |
| 9 | Hover card | Done | Done | `styles/app.css` 406-409 `.wave-tip` [V] |
| 10 | Toasts, busy note, banners | Partial | Done | Toasts `state/ui.ts` showToast; busy note was CSS only (`styles/shell.css` 365), now shown while a recording opens: `busyNote` in `state/ui.ts`, `shell/coreCommands.ts` openPicked, `shell/App.tsx`. Banners: FaultBanner, TrigBanner [V toasts, I busy note] |
| 11 | Resizers, pane keys | Partial | Done | `shell/Dock.tsx` 222 Resizer, Ctrl+B / Ctrl+Shift+B / Ctrl+J, Reset pane sizes; Ctrl+F6 was missing, now `view.nextPane` in `shell/coreCommands.ts` [I] |
| 12 | Window state | Done | Done | `src-tauri/src/desktop.rs` 151-174 (`on_screen`, hidden build, `restore_window`), `tauri.conf.json` create false, visible false; close question `src-tauri/src/lib.rs` 61 [I, not run in Tauri] |
| 13 | Log, panic hook, crash prompt | Done | Done | `src-tauri/src/desktop.rs` 32 `log_line`, 47 `log_panics`, 73 `note_start_in`; CrashPrompt in `shell/Dialogs.tsx` [V mock] |
| 14 | Error boundaries | Partial | Done | `shell/ErrorBoundary.tsx` 15 PanelBoundary with Reload panel; the sink was missing, now each panel error goes to the Activity tab (and so into Report a problem) [I] |
| 15 | Report a problem | Partial | Partial | `shell/Dialogs.tsx` 108-142: Copy report, Open issue page. Send waits for the owner's endpoint |
| 16 | Update UI | Partial | Partial | `update/UpdatePanel.tsx`: checks, progress, Restart. The pill sat fixed over the bottom right of the Readings pane; it is now on the menu bar as in BetterSPICE (`UpdatePill`, `shell/MenuBar.tsx`). Open: "Check automatically" checkbox and What's new (update agent's part; mockup 09 has neither, so not invented here) |
| 17 | Status bar | Done | Done | `shell/App.tsx` 313-334: titles, Faults pill, F1, `.opt` hidden below 1180 px (`styles/app.css` 404) [V] |
| 18 | Number entry | Partial | Done | Wheel and arrows were there (`shell/App.tsx` 104-107). SI entry was missing: new `numIn` in `shell/format.ts` ("500u", "0.5 A", "4k7", "40mA" into the field's unit), used by Fld, DigitFld (`shell/Readouts.tsx`) and the trigger field. Tests `ui/tests/format.test.mjs` 3 of 3 [V] |
| 19 | Bundle, installer | Partial | Partial | `src-tauri/tauri.conf.json` 41-75: nsis, .pacap association, publisher, WebView2 bootstrapper. Open: icon sizes, installer header and sidebar art, hooks, signing (owner: icon art, code signing) |
| 20 | Icons | Done | Done | `shell/icons.tsx` (open, save, plus added in wave 1) |
| 21 | Fonts | Done | Done | `assets/fonts/fonts.css` 2-8 latin-ext with unicode-range, `ui/index.html` 8 link and preload [V] |
| 22 | Splash, favicon | Partial | Partial | Splash and two frames: `ui/index.html` 16-17, `main.tsx` 18. Favicon is `data:,` (`ui/index.html` 7) in the desktop build: waits for the owner's icon art |
| 23 | Context menus | Partial | Done | Guard `main.tsx` 11, plot menu `shell/PlotMenu.tsx`; the tab menu was missing, now `shell/TabMenu.tsx` (Close, Close others, Close all) on recording tabs [I, no recording tab in the shot run] |
| 24 | About box | Done | Done | `shell/Dialogs.tsx` 34-67 (`app_info`, WebView2, Tauri, system, folders) [V mock] |
| 25 | Interface size, narrow window | Done | Done | `shell/uiSize.ts`, `src-tauri/capabilities/default.json` 6 (`allow-set-webview-zoom`), `styles/shell.css` 11-13 [V mock] |
| 26 | Text rules, no BetterSPICE name | Done | Done | Built bundles hold no "BetterSPICE": 0 hits in `ui-par/dist/assets/index-*.js` and `dist-sd/APP.JS` (comments only in source). New text is short and plain |

Count now: 21 Done, 5 Partial (8, 15, 16, 19, 22). 0 Missing.

### What I changed

- **Toasts never cover a panel's content.** The "No link to the unit" toast sat fixed bottom left over the left pane's foot and the dock (shot `ui2/nr-theme-light.png`). `shell/Toasts.tsx` now puts the stack at the foot of the Instrument pane, or the Readings pane when the Instrument pane is on its rail or floating, or the foot of the plot when both are away. That pane's body gives up the room (`.has-toasts` and `--toast-h` in `styles/app.css`), so its content scrolls above the toast instead of under it. Width follows the pane. **Decision:** in the flow of the pane, not over it: BetterSPICE overlays its library foot, which is empty there, while PA's left pane foot holds content (Statistics) and its dock runs to the window edge. Shots `toast-light.png`, `toast-dark.png`, `toast-rail.png`, `toast-rails.png`, `toast-small.png` [V]. A script checks that no visible element of any pane is under the toast in all five cases.
- **Sequence tab tools** (wave 1 leftover): the plot tools (zoom, cursor, Fit Y, fit, pop out) left the tab row while the Sequence tab is open; Import CSV and Save moved from the preview legend to the tab row, as in mockup 04. `shell/Sequence.tsx` `SeqTools`, `shell/App.tsx`. Shot `sequence.png`, compared with board screen 04 [V].
- **Update pill** on the menu bar instead of fixed over the bottom right (gap 16).
- **Busy note** while a recording opens (gap 10). **Ctrl+F6** moves focus to the next pane (gap 11). **Panel errors** go to Activity (gap 14). **SI number entry** with tests (gap 18). **Tab menu** (gap 23).

### Checks

All with `PA_UI_BUILD=D:/pio-build/PowerAnalyzer-app/ui-par`. Note: my first typecheck and test ran before I set it, so they mirrored into the shared `ui` folder once (no build there).
- `node scripts/ui.mjs typecheck`: pass. `test`: 5 of 5 pass (2 engine, 3 new number entry). `build` and `device`: pass, card image 19 files, 568 kB.
- `cargo test --workspace`: all pass (64 tests, 0 failed), log `shots/par/cargo-test.log`. No Rust was changed.
- sd-launch on `dist-sd`: ALL PASS. Run from a copy on port 5361 with its own card folder (`shots/par/sd-launch-5361.mjs`), because the original uses 5322, which I must not touch.
- `shots/par/par.mjs` (toasts in five layouts, sequence tab row): ALL PASS, no console or page errors. Wave scripts shell, menus and read pointed at my server: all pass, no errors.
- My server on 5360 was stopped by PID; 5360 and 5361 are free.

### Still open

- Gap 8: level pyramid for long .pacap files and the WebGL path. A 30 s file reopens in 4 s (wave 2); longer files not measured. (12-21: pyramid done, see "Plot pyramid".)
- Gap 15: Send, waits for the owner to name the report endpoint.
- Gap 16: "Check automatically" checkbox and What's new. Not in mockup 09, so not added without the owner.
- Gap 19 and 22: icon sizes, installer art, favicon, code signing: owner decisions.
- Not run in the real Tauri window (rule: no app windows): window restore, close question, save_bytes, CSV, zoom, About, crash prompt. Busy note, Ctrl+F6 and the tab menu are code only.

STATUS: DONE

## Plot pyramid

Gap 8, the part left open by the parity sweep: long recordings draw fast at every zoom. 2026-12-21.

### What changed

- **Min/max level pyramid over the capture rows** (`ui/src/state/pyramid.ts`, new). Level 1 holds one block per 8 rows, each level above one per 8 blocks; only whole blocks, the tail is read from the rows. A block keeps min and max of current, voltage and power over its valid rows with no gap (the plot band), the highest range, gap flag and gap samples, and the valid-count weighted sums and valid count (ENGINE-REPORT rule). A column reads the uneven rows at its two ends and the largest whole blocks between: at most 14 reads per level, so a view costs about one block per column, never the whole record. Min and max are copies of row values, so the plot is the same number a scan of every row gives. Stats min/max also count rows holding a gap and valid samples (listed apart, as before). Built lazily on the first draw and kept up to date as rows arrive (live recordings too).
- `Capture.cols` reads through the pyramid (`ui/src/state/capture.ts`). Every caller gets it: main plot, overview strip, legend, Log I check, A-B stats. The plot paint is unchanged: min to max per column, gaps visible, a 1.5 px line when zoomed in. No WebGL.
- **Opening a file no longer holds the page.** File chunks came back without a task in between, so a 1 h open was one 85 s freeze. The read loop now hands the thread back every 30 ms (`openFile`). Found because the freeze broke the live engine: after a 10 min or 1 h open the demo stream's frames landed all at once and the live Processor panicked with `capacity overflow` (before: both runs; after: 0 errors in all runs).
- `KSum` moved into `pyramid.ts` (re-exported by `stream.ts`) so the node tests can load it.
- `Review.tsx`: `plotTimes` (draw count, last draw ms, memory, `verify`) on `globalThis.__paPlot` for the timing checks.

### Timings, before and after

Headless Chrome 1920x1080, `?demo&e2e`, synthetic files from the demo signal with dropped frames as gaps (`D:/pio-build/PowerAnalyzer-app/par2/mkcap.mjs`, 37 gaps in 1 h). Frame = wall time from the wheel or pointer event to the plot drawn again (`par2/bench.mjs`, logs `par2/before.log`, `par2/after.log`). Median / max in ms.

| Record (file) | Build | Open | Full view frame | Zoom in (53 steps) | Pan deepest | Pan ~1 s | Pan 1/10 record | Zoom out |
|---|---|---|---|---|---|---|---|---|
| 30 s (73 MB) | before | 1.8 s | 238 / 268 | 73 / 224 | 68 / 96 | 81 / 102 | 85 / 122 | 67 / 212 |
| 30 s | after | 1.1 s | 6.8 / 10.6 | 5.8 / 70 | 6.6 / 10 | 7.7 / 10 | 5.7 / 10 | 5.9 / 12 |
| 10 min (1.46 GB) | before | 41.6 s, then live engine panic | 270 / 275 | 66 / 217 | 71 / 78 | 75 / 86 | 74 / 103 | 77 / 253 |
| 10 min | after | 13.8 s | 7.5 / 12.3 | 5.7 / 69 | 6.6 / 10 | 6.8 / 10 | 7.5 / 13 | 6.0 / 11 |
| 1 h (8.73 GB) | before | 84.3 s frozen, then live engine panic | 196 / 199 | 55 / 165 | 50 / 52 | 51 / 59 | 67 / 77 | 55 / 189 |
| 1 h | after | 83.6 s, page live throughout | 10.2 / 12.9 | 5.7 / 69 | 6.4 / 11 | 7.6 / 10 | 7.3 / 10 | 6.0 / 11 |

Before, even a deep zoom cost 50-80 ms: the overview strip re-binned every row on each view change. The one 69 ms frame per run is the same zoom step in all three after runs, right after the exactness check: not chased.

### Memory

1 h record: rows 172.0 MB (2 097 152 row slots x 82 B, 720 raw samples per row), pyramid 22.2 MB (as allocated). JS heap 5-6 MB. No raw samples are kept in the page: the 1 h raw record is 1.44 billion sample pairs, 8.7 GB on disk. The rows cap at 2 M for any length, so 30 s and 10 min take the same.

### Exactness

- `ui/tests/pyramid.test.mjs` (in `node scripts/ui.mjs test`): column min/max equals the raw sample min/max for 300 random views (raw samples made into rows like the engine, gaps and empty rows included, compared with `Object.is`); pyramid against a scan of every row for 500 random views (columns, gaps and range exact, stats min/max exact, means to 1e-12); rows added in bursts (live recording); memory under a fifth of the rows and faster than a scan. A planted off-by-one in the block walk fails 3 of 4.
- On the real files in the page (`__paPlot.verify(200)`): 200 random views each on 30 s, 10 min and 1 h, 0 differ from reading every row.

### Checks

All with `PA_UI_BUILD=D:/pio-build/PowerAnalyzer-app/ui-par2`.
- `node scripts/ui.mjs typecheck`: pass. `test`: 9 of 9 pass (4 new). `device`: pass, 19 files, 574 kB.
- `cargo test --workspace`: 64 pass, 0 failed (`par2/cargo-test.log`). No Rust changed.
- sd-launch on `dist-sd`: ALL PASS, from a copy on port 5372 with its own card folder (`par2/sd-launch-5372.mjs`), since the original uses 5322.
- Servers on 5370 and 5371 stopped by PID; 5370-5379 free.

### Files changed

`ui/src/state/pyramid.ts` (new), `ui/src/state/capture.ts`, `ui/src/state/stream.ts`, `ui/src/shell/Review.tsx`, `ui/tests/pyramid.test.mjs` (new). Tools and logs in `D:/pio-build/PowerAnalyzer-app/par2/`.

### Still open

- Zoom depth of a long record stops at 20 rows: 36 ms in a 1 h file, each row 720 raw samples. Showing single raw samples there needs that span read again from the file through the engine.
- The live engine's record queue (400 kSPS rows, discarded in `stream.ts draw()`) still grows without limit while `draw()` does not run. The open freeze that set it off is gone; any other long stall could still overflow it. The cause is open, not hidden.
- Range changes between A and B still scan the rows (once per cursor change, not per frame).
- Seen, not checked: CSV export in `Dialogs.tsx` 373 sums `a * v` per row for power, the product of means rather than the row's own mean power.
- WebGL path: not built (not needed at these sizes).

STATUS: DONE


## Plain HTTP and Zero current (12-21 15:40)

- The unit serves the web app over plain HTTP, which is not a secure context: no `navigator.clipboard`, no save dialog.
- Copy: every copy goes through `state/clip.ts`. Clipboard API in a secure context, else a hidden text area and
  `execCommand('copy')` inside the click. A failed copy shows an error toast.
- Recording with no save dialog: saved as downloads in parts of 128 MiB (`PART_BYTES`, about 55 s) as each fills.
  Each part has the header and `part: n`. File > Open with several parts selected joins them into one tab; a
  missing part or a part from another recording is refused. Export writes the joined raw file.
- Zero current: SCPI `SENS:CURR:ZERO`. Output off: the firmware auto-zero of all ranges (relay open), polled by
  `SENS:CURR:ZERO?` (1 runs, 0 done, 2,"why" stopped); output on: the shown current becomes 0, not saved.
  Big button in the instrument bar (own column) and the toolbar, key Z, Settings > Zero now.
- Checked: card build in headless Chrome at `http://pa-test.invalid:5321` (not secure): copy toast, zero toast, 70 s
  recording in two parts (134,220,725 B and 35,571,573 B), opened together: 28,000,000 samples per channel, lost 0.
  Bar checked at 1280, 1705 and 2558 px wide. Typecheck 0, tests 9 of 9. Not checked on the unit [HW].

STATUS: DONE
