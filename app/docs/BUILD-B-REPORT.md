# Package B (screens 55, 56, 58 to 61, faults 3 and 4)

Demo unit only. No board, no serial port, no git. Build folder `D:/pio-build/PowerAnalyzer-app/agent-rev`, served on port 5332.
Screenshots are in `D:/pio-build/PowerAnalyzer-app/agent-rev/shots`, test scripts beside them.

Checks run: `ui.mjs test` 63 of 63, `ui.mjs typecheck` clean, `ui.mjs device` built.

## Items

| Item | Built | Checked, with the numbers seen | Screenshot |
|---|---|---|---|
| 55 and fault 4 | Small first start (under 1500 wide or 850 high): left pane on its rail, dock on its strip | 1366x768: rail 52 px, dock strip 30 px, plot 974x454, no scroll. 1920x1080 and 2558x1270: full panes. Same on second start. Left pane opened by the user stays open after restart. A saved view from 1920 is not changed at 1366 | `layout-first-1366.png` (matches screen 55) |
| 56 | Device, Relays, Auto-range, Logic pins fold to one line with a summary, state kept | Lines read "No limits", "Output closed", "LOW 400 uA, MID 40 mA", "No data yet". Logic pins folded while there is no data | `live-pulses.png` |
| 58 | Selection toolbar: length, mean, peak, charge, Save, Zoom, Use as Active, Use as Sleep, Find similar, lost count. Edge handles, also on saved selections | Recording: drag 150 ms, edge dragged to 1.14 s before Save, saved edge dragged to 1.89 s, Ctrl+Z gave 1.14 s back. Find similar picked Radio. Card sits beside the selection, else above the plot | `rec-sel-saved.png`, `live-next.png` |
| 59 | Pulses tab, grouping, marks, Previous, Next, Overlay, Copy, names by double click | See the numbers below | `live-pulses.png`, `live-overlay.png`, `rec-pulses.png` |
| 60 | Where the charge goes, What if | Live: 26 days at 313.4 uA measured. Radio every 2 s: 45 days, 178.8 uA (by hand 178.9) | `live-budget.png` |
| 61 | Checks tab: add, change, remove, six kinds, limit lines, Go to fail, HTML report, saved in the project | Live: 1 of 4 failed (peak 118.0 mA over 110), mean 313.4 uA, sleep 4.200 uA, radio pulse 269.6 uC. Project saved, checks removed, project opened: checks back | `live-checks.png`, `review-gofail.png`, `check-report.html` |
| Fault 3 | Trigger captures of Normal and Auto never enter the undo list | Normal for 10 s: undo top stayed "Save selection" at 5 s and 10 s, one trigger tab | `trig.png` |
| Memory | Undo entries keep at most 512 MB of closed recordings, oldest dropped | Unit tests (`tests/history.test.mjs`). Not measured in the running app | |
| Lost samples | Count in the selections table, the toolbar, the pulse table. Checks give Unknown | 2 frames cut from a 10 s file: "2000 lost" on Whole and View, mean, sleep, total charge, lowest voltage Unknown, peak still Fail | `lost-checks.png` |
| Notes | Kept by what made the recording, not by its name | Note, rename, restart, reopen: note back | `recinfo.png` |
| One hour file | 8.7 GB, pulses and a check on it | Open 67 s. Pulses table 12 ms: 3600 radio every 1.000 s, 14400 sensor every 250.0 ms. Zoom frames 6 to 12 ms with Pulses open, longest idle frame 11 ms | `big-pulses.png`, `big-whole.png` |
| 53 | Track heights in review too, Range row in Tracks | Current L and Range L in a recording | `review-tracks-L.png` |
| 45 | Selections of recordings kept between starts | Saved, restart, reopen: back with the same numbers | |
| 40 | Selection bands and names in the PNG | Saved PNG holds both bands and the tag | `export.png` |

## Pulse numbers against the demo model

| | By hand | Live hold, 20 s | Recording, 10 s |
|---|---|---|---|
| Radio count, every | 20, 1 s | 20, 1.000 s | 10, 1.000 s |
| Radio length, peak | 10 ms, to 118 mA | 10.06 ms, 118.0 mA | 10.00 ms, 118.0 mA |
| Radio charge each, share | 269.3 uC, 86 % | 269.2 uC, 86 % | 269.3 uC, 86 % |
| Sensor count, every | 80, 250 ms | 80, 250.0 ms | 40, 250.0 ms |
| Sensor length, charge | 6.2 ms, 10.05 uC | 6.281 ms, 10.04 uC | 6.202 ms, 10.04 uC |
| Sleep between | 4.2 uA | 81.05 uC in 19.30 s | 40.54 uC in 9.652 s |

With the lost file: 9 whole radio pulses, one cut radio pulse listed as its own type (7.505 ms), "2000 samples lost in view".

## Found and fixed on the way

- Recording notes were never saved (the field changed the recording before the save compared it). Fixed in `shell/RecInfo.tsx`.
- A held live view lost its pulses once the live buffer moved past it. The rows read are now kept.
- One lost millisecond split a pulse in two. Lost samples no longer end a pulse (up to 10 ms), and a pulse next to them carries the count.

## Gaps and differences from the screens

- Pulses on a live view work while the window is in the 26 s live buffer. Longer windows say "Shorten the window."
- A held view first opened on Pulses after the buffer moved past it says "Too old for pulses."
- Pulse timing is as fine as the rows: 0.1 ms live at 10 kSPS, about 2 ms in the one hour file. There radio reads 11.79 ms (10 ms) and sensor 7.995 ms (6.2 ms). Charge stays right: 269.4 and 10.05 uC.
- The lowest voltage limit line widens the voltage track to reach the limit, so a low limit flattens the trace.
- Checks judge the whole recording, and the shown window on the live view (the screen does not say which).
- Charge per pulse check judges the largest pulse of the type (269.6 uC), the table shows the mean (269.3 uC).
- Any lost sample in the span makes a charge per pulse check Unknown, unless it already fails.
- Default pulse names are "Pulse 1", "Pulse 2", not "Radio", "Sensor".
- Pulses cut by the edge of the view have their own row, only when there are any.
- Live selections are not kept between starts (live time starts again).
- The Relays section keeps its greyed "Discharge now" button, screen 56 has none.
- Screen 53 also lists logic lines in Tracks. Not built, there is no logic data.
- The Checks header shows the device name or project name, empty when neither is set.
- The instrument bar was not compared (package A).

## Not verified

- A real unit, real recordings, the desktop app build.
- Copy to the clipboard (Pulses table).
- The 512 MB undo limit in the running app.

## New files (in `ui/src`)

`state/pulses.ts`, `state/budget.ts`, `state/checkmath.ts`, `state/analysis.ts`, `state/selstore.ts`, `state/reckey.ts`, `state/firstStart.ts`,
`shell/SelTool.tsx`, `shell/Pulses.tsx`, `shell/Budget.tsx`, `shell/Checks.tsx`, `shell/PlotMarks.tsx`, `shell/Fold.tsx`, `styles/rev.css`.
Tests: `ui/tests/pulses.test.mjs`, `checkmath.test.mjs`, `history.test.mjs`.

`D:/pio-build/PowerAnalyzer-app/par2/bench.mjs` is out of date: its pan step drags the plot, which now selects, so it stalls.

STATUS: DONE
