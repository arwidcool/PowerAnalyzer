# ARC-DISP report (agent C)

Five features from mockups 46, 47, 52, 53, 54. UI code in `app/ui/src`. New logic is in new files. Shared files got small edits.

Checks, all green at the end: typecheck clean, `ui test` 42 of 42 pass, `ui device` build OK, headless screenshots at 2558x1270 with 0 page errors.
Screenshots: `D:/pio-build/PowerAnalyzer-app/shots/impl-46.png`, `impl-47`, `impl-52` (plus `impl-52-app`, `impl-52-light-yellow`), `impl-53` (plus `impl-53-scroll`), `impl-54`. Scripts: `shots/agentC/shoot.mjs`, `checks.mjs`.

## 46 Digital port
Built: left-panel section "Digital port" after Auto-range. Logic level (1.8/3.3/5 V), Threshold, D0-D7 rows with editable name and High/Low state. Names show on the Logic dock tracks (tag plus name in the lane). `state/pins.ts` exports `pinNames`, `pinLabel(i)` and `pinTag` for the Log tab.
Files: `state/pins.ts`, `shell/Port.tsx`, `styles/arc-disp.css`; edits in `shell/App.tsx`, `shell/plot.ts` (drawLogic names).
Checks: names persist (`pa.pins`) across reload (checks.mjs); screenshot impl-46.
Gaps: the firmware has no logic data in the stream and no level or threshold command. Level and threshold are greyed ("Not in the firmware yet."), states read "-". The Log tab should call `pinLabel(i)`.

## 47 Device limits
Built: "Device under test" section (Name, Max voltage, Max current, profile segment with +). Over-limit `VOLT` and `CURR:LIM` are refused in `state/unit.ts` `send()`, so every entry path is covered. Toast "5.000 V is above this device's 3.600 V limit." with a "Change limit" action. "Max 3.600 V" and "Max 200.0 mA" show in the Measured and Peak lines. Persisted in `pa.limits`.
Files: `state/limits.ts`, `shell/Limits.tsx`, `ui/tests/limits.test.mjs` (6 tests); edits in `state/unit.ts`, `shell/Readouts.tsx`, `shell/App.tsx`.
Checks: refusal toast seen in impl-47; profiles survive reload.
Gaps: a Delete button in the DUT header is an addition to the mockup.

## 52 Themes and display settings
Built: Settings page "Display": Accent (Orange, Blue, Green, Yellow; CSS variables only, also light ground), Trace colours (Standard or Colour-blind safe, Okabe-Ito), Units (C,J or Ah,Wh), Significant figures (2-6), Statistics without a selection (Whole or View), Left click clears selection. All persisted (`pa.look`, `pa.disp`). Totals and the Statistics panel use units and figures.
Units: `unitsAh` already lives in `state/sel.ts` (other agent, `pa.otii`), so Settings writes that. `state/units.ts` holds `chargeText`, `energyText`, `sigFigs`, `statScope`, `clickClears`. The Selections table and Monitor should use `chargeText`/`energyText` and `sigFigs` from there.
Files: `state/theme.ts`, `state/units.ts`, `state/unitconv.ts`, `ui/tests/units.test.mjs`; edits in `shell/Settings.tsx`, `shell/Readouts.tsx`, `shell/App.tsx`, `main.tsx`.
Checks: impl-52 (Blue, colour-blind, Ah/Wh), impl-52-app (accent applied, canvas redrawn), impl-52-light-yellow (reload keeps accent, traces, pins, limits).
Gaps: none known. The hint text on Trace colours was removed to match the mockup.

## 53 Track heights
Built: drag lines between tracks, Tracks popover (S/M/L, show toggle, Min height px, Reset), vertical scroll when tracks need more room, persistence (`pa.trackh`). Double-click a line resets. Hover tip follows the scrolled plot.
Files: `state/trackh.ts`, `shell/Tracks.tsx`; edits in `shell/App.tsx`, `shell/plot.ts` (`minPane`, `plotFixed`, `gapYs`).
Checks: drag changed weights (I 1.92, V 0.68, P 1); Min height 300 gave scrollHeight 1702 over 770 (impl-53-scroll); tip top follows scrollTop.
Gaps: the popover lists Current, Voltage and Power only, not Range or logic rows. Review plots do not use the heights yet. Scroll gesture is Alt+wheel (plain wheel still zooms time).

## 54 Notices
Built: Notices panel (Ctrl+I, menu-bar button with unread badge). Every toast and fault is stored (last 200) with time, colour by kind, Clear all. Faults arrive through `showToast`. Persisted in sessionStorage (`pa.notices`).
Files: `state/notices.ts`, `shell/Notices.tsx`; edits in `state/ui.ts`, `shell/MenuBar.tsx`, `shell/coreCommands.ts` (`view.notices`).
Checks: impl-54 shows 7 rows (ok, error, info) after Ctrl+I; badge counted 7 before opening.
Gaps: none known.

## Notes
- No git, no firmware, no board touched. Server on 5325 stopped.
- A first build crashed with "Cycle detected" (theme effect read and wrote `fontTick`); fixed with `peek()`.

STATUS: DONE
