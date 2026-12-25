# References, Y scale, offset axis labels (screens 67, 71, 72)

## What works

**References**
- Up to 5 recordings, dashed, each in its own colour, over Live and over a recording tab, in current, voltage and power.
- References block on top of the Readings pane: colour, name, mean current, change, Hide or Show, a small x, count, Add recording from open tabs or a file, Align at trigger. No references, no block.
- Right-click on a row or a legend chip: Hide, Align by drag, Align at trigger, Align at start, Remove. A chip click hides or shows.
- One code path: the old overlay is now a list of one in `state/refs.ts`. The Overlay, Align by drag and Align on trigger buttons of the Recordings table use the same list.
- A tab's right-click menu has "Use as reference" and "Remove reference". This replaces "Overlay on Live".
- Undo and redo for add, remove, move and align. Saved in the project. Projects with the old single overlay still open.
- The mean of a reference is taken over the part under the shown view. If it covers less than 98 % of the view, the row says "part". Lost samples show as "N lost".
- While Live follows, a reference starts at the left edge. Paused, it stays on the data through zoom and pan.

**Y scale**
- Fit, Fixed or Max hold per track, Fit all, Clear hold. Applies to Live and to recordings.
- Limits take units. A bare number keeps the prefix the field had. Refused values stay in the field with the reason and are not used.
- A log current track refuses limits at or below 0. If a stored low is 0 when Log I goes on, Fit is used and the panel says so.
- A trace outside fixed limits gets an arrow and a bar at the edge in its own colour, references too.
- Saved in the browser with the layout, and in the project's settings.

**Offset axis labels**
- Used when a label that reads to a tenth of the step needs five digits or more. 3.3 V in 1 mV steps gives "3.3000 V +" with "0", "-1.0 mV", "-2.0 mV".
- Hover and cursor values stay absolute.
- Log axes with fewer than two decades now get 2 and 5 ticks, or even steps. Fixed limits made this case reachable.

## Tested

Demo data only. The instrument was not contacted.

- Typecheck clean. 81 of 81 unit tests pass, 14 of them new (`ui/tests/refs-yscale.test.mjs`): axis labels, label spacing at every track height from 28 to 400 px, limits, max hold, edge marks, change figure.
- Change figure in the browser for five references, against a separate sum over the rows: -8.2, -19.2, -30.7, +24.9, -50.0 %, the same as shown.
- Browser, scripted: tab menu, chips, row and chip menus, drag (a tenth of 2 s moved it 0.2000 s), undo, x, Add recording from a tab and from a file, a sixth reference not added, align at trigger on a recording and on paused Live, project save and open, an old project, Fixed, refused values, Max hold, Clear hold, Fit all, the Y key, right-click Fit Y, reload.
- Selection, hover, wheel zoom and a jump with references, fixed voltage and max hold on. After the jump of 1 s the references had moved exactly 1 s with the view.
- Cursors A and B placed 0.5 of a 2 s view apart, with a reference, a fixed voltage and max hold on: 1 s, 313.4 uA, 313.4 uC.
- Redo of a drag, and Align at start.
- Detached graph window: panel, typed limit, Esc, chip and chip menu.
- Screenshots looked at: 1920, 1366 and 1024 wide, all five themes, and the colour-safe trace set on graphite.

**Speed, release build, 1920 x 1080, 2 s window, frames over 30 s, two runs each**

| | Frames | 99 % under | Longest | Over 25 ms | Reference repaints |
|---|---|---|---|---|---|
| Untouched base | 3600, 3600 | 8.5, 8.5 ms | 8.7, 8.7 ms | 0, 0 | - |
| This version, no reference | 3594, 3599 | 8.6, 8.6 ms | 17.0, 16.6 ms | 0, 0 | 0, 0 |
| This version, 5 references | 3598, 3599 | 8.6, 8.5 ms | 16.4, 16.7 ms | 0, 0 | 0, 0 |

An earlier build of this version, before the last small edits, had longest frames of 8.7 to 10.3 ms in the same test.

**The dev server does not meet the 25 ms limit.** It had 2 or 3 frames of 100 to 200 ms in every 30 s, with and without references. A trace of three such stalls showed garbage collection on the main thread. The base was not timed on the dev server, so this is not proven to be older than this work. Chrome's long task list stayed empty through these stalls, so an empty list proves little. Long tasks were not measured on the release build.

## Not tested

- The desktop app and the real instrument.
- References with lost samples in the browser. The demo loses none.
- Windows narrower than 1200 px for the detached graph.

## Differences from the mockups

- The 0 label of the offset axis is left out when it would have to move more than 7 px to clear the base. The base label then stands beside that line.
- Reference rows show the x on hover and the words "part" or "lost". The mockup has neither.
- When the recording on screen is itself a reference, its row says "Shown" and has no change figure.
- The Y scale button is orange when every track fits or the panel is open. With limits or a hold set and the panel closed it is plain.
- Dashes of each reference start at a different place, so traces on top of each other stay visible.

## Behaviour to know

- There was no keyboard command for Fit Y. There is one now: View, Fit Y, key Y. When every track fits, it shows the full range, 0 to 3 A, 16 V and 45 W, as switching Fit Y off did. That replaces typed limits.
- Double-click and the follow button no longer reset the Y scale, so fixed limits stay.
- Check lines no longer widen a track with fixed limits.
- At 1024 x 768 with both side panels and the bottom panel open there is almost no room for the plot. Reference chips can add a legend row there.
- For the browser tests the rows of some recordings were scaled in memory so the levels differ. Nothing of that is in the app.

## Files

New: `ui/src/state/refs.ts`, `ui/src/state/yscale.ts`, `ui/src/state/ymath.ts`, `ui/src/shell/Refs.tsx`, `ui/src/shell/YScale.tsx`, `ui/src/shell/axisLabels.ts`, `ui/src/styles/refs.css`, `ui/tests/refs-yscale.test.mjs`.

Changed: `ui/src/main.tsx`, `ui/src/shell/` App.tsx, Review.tsx, Selections.tsx, PlotMenu.tsx, plot.ts, coreCommands.ts, arcCommands.ts, `ui/src/state/` sel.ts, historyWatch.ts, project.ts, recedit.ts.

For the merge: `overlay`, `overlayCols`, `OV_COLOR`, `alignDrag`, `fmtOff`, `markOf` and `triggerOffset` left `sel.ts`. The last four are in `refs.ts`. `overlayOnLive` left `recedit.ts`. `openPicked` is split, with the new `openFiles` beside it.

STATUS: DONE
