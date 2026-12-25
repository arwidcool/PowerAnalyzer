# Otii ideas report

Six features built one for one with mockups 40 to 45. Screenshots (2558x1270, headless Chrome on the demo unit): `D:/pio-build/PowerAnalyzer-app/shots/impl-40.png` to `impl-45.png`, next to the mockup shots `40-otii-sel.png` to `45-otii-log.png`.

Checks: typecheck 0 errors, device build rc 0, ui tests 22 of 23 pass. The one failing file is `tests/arc.test.mjs`, which imports another agent's `state/cropmath.ts` (constructor parameter properties, not allowed in node strip-only mode). It is not part of this work. All 13 new tests in `ui/tests/sel.test.mjs` pass.

New files: `state/selmath.ts` (pure maths), `state/sel.ts` (signals), `shell/Selections.tsx`, `shell/Monitor.tsx`, `shell/Mini.tsx`, `shell/LogPanel.tsx`, `tests/sel.test.mjs`.
Edited: `state/stream.ts`, `state/trigger.ts`, `state/ui.ts`, `state/view.ts`, `shell/plot.ts`, `shell/Readouts.tsx`, `shell/Dock.tsx`, `shell/coreCommands.ts`, `shell/App.tsx`, `shell/Review.tsx`, `styles/app.css`.

## 1. Selections (screen 40)
- Built: drag on the plot makes the main selection, "+ Save selection" saves it, rename by double click, x clears. Saved ones are bands with a tag on every track plus a top strip. Readings pane has the Selections panel: rows Whole, View, then each selection. Columns Mean I, Max I, Charge, Energy. The Columns button adds Min I, Mean V, Mean P, Duration. Copy uses `copyText`.
- Values come from the engine stats over every raw sample. Charge = mean I x duration, energy = mean P x duration. Tests cover this.
- Checked: `impl-40.png` with Boot, Radio TX, Sleep. Matches the mockup.
- Gaps: selections are session only. Bands are a DOM overlay, so not in PNG export.

## 2. Recordings (screen 41)
- Built: Recordings mode lists Live and each capture, stats for the active selection mapped to each recording's own start. Change % is on Charge (red worse, green better). Overlay draws another recording's current dashed blue with legend "Overlay: name offset". Align by drag moves the offset. Align on trigger uses the trigger mark of a capture.
- Fix found while checking: Live span origin is now the left edge of the live view, so the offset legend reads 0 s instead of garbage.
- Checked: `impl-41.png` with two captures.
- Gaps: Align on trigger is disabled with a reason when a recording has no trigger mark (Live has none).

## 3. Battery life (screen 42)
- Built: panel with Capacity, Self discharge, Margin, Active and Sleep groups with "From selection", days figure, share bar, Mean, Per day. Fixed 220 mAh removed. Fields persist. "-" when inputs are missing. Maths in `batteryLife()` (tests: mean, plain days, margin, self discharge loop, cap, null).
- Checked: `impl-42.png` (Active 0.43 mA for 1.4 s, Sleep 320.9 uA for 6.8 s gives 24 days). Totals shows the same days.
- Gaps: panel sits after Totals, which stays for the unit switch.

## 4. Mini rail (screen 43)
- Built: the left panel folds to a 52 px rail (output on/off, mode, set V and limit vertical, I V P D toggles, R and S counts). The » opens it again. State is remembered. Uses `runCommand` for output and tracks.
- Checked: `impl-43.png`, V toggle hides a pane, reopen works.
- Gaps: D toggles the bottom dock on the Logic tab (no separate logic track exists).

## 5. Monitor (screen 44)
- Built: Ctrl+M and View menu entry. Draggable card, Edit checklist (Current, Voltage, Power, Mean, Max, Charge, Energy, Range, Output, Faults), Units C,J | Ah,Wh (also drives Selections table and Totals), Pin.
- Checked: `impl-44.png`, drag, units switch and pin tested by script. Start position moved below the toolbar to match the mockup.

## 6. Log tab (screen 45)
- Built: dock tab Log after Hardware. Time-stamped range changes, output on/off, trigger and fault events, filter box, chips, monospace rows. Click a line: the plot moves to that time and shows a dashed orange marker with the text.
- Checked: `impl-45.png` (click on a range line gives marker "0.525 s MID to LOW").
- Gaps: no logic edge data in the app, so the Logic chip says "Not in the firmware yet". Fault times come from the wall-clock fault log (approximate). Output events exist only from the moment the app sees the change. The list is wider than the mockup's (side filter pane is on the right).

## Behaviour changes
- Plot drag is now a selection. Alt+drag zooms to a box. Shift, Ctrl, middle or right drag pans. A click clears the main selection.
- Default charge and energy units are now C and J (Totals showed Ah and Wh before).

## Other agents
`state/units.ts` and `state/history.ts` exist now. Units already flow through `unitsAh` in `state/sel.ts`. I did not add `history.push` calls: its header says `historyWatch.ts` pushes selection actions from the signals.

STATUS: DONE
