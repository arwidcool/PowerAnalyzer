# PC app UI audit

Scope: `app/ui/src/**` (not `update/**`). Headless runs on the demo link, built dist served on port 5340.
Proof scripts: `D:/pio-build/PowerAnalyzer-app/shots/audit/` (`probe1.mjs`, `probe2.mjs`, `cmp.mjs`).

## Numbers checked and correct (no change)

Demo mean current is about 313.6 uA by calculation.
- Window mean 313.6 uA; window charge 174.2 nAh = 313.6 uA x 2 s / 3600.
- Totals at 16 s: 1.393 uAh = 313.2 uA x 16 s / 3600; energy 4.596 uWh = 1.033 mW x 16 s / 3600.
- Battery 220 mAh / 0.313 mA = 29.2 days. Buffer fill 61 % = 16 / 26.2 s. Stream 2.43 MB/s matches the constant.
- Review A-B charge 313.2 uC = 372.3 uA x 0.8412 s. Trigger capture 269.5 uC = 6.738 mA x 40 ms = 74.87 nAh.
- Record 807,000 samples for 2.02 s at 400 kSPS. Whole record 627.6 uC / 2.02 s = 310.7 uA.

## SCPI check

Every string the UI sends exists in `Scpi.cpp` with the same syntax and units: `*IDN?`, `SYST:FAUL?`, `SYST:FAUL:CLE`,
`SYST:VERS?`, `SYST:COMM:LAN:ADDR?`, `VOLT`, `CURR:LIM`, `VOLT:PROT`, `OUTP`, `OUTP:DISC`, `SYST:RSEN`,
`CURR:RANG:AUTO`, `CURR:RANG` (LOW/MID/HIGH map correct), `SYST:HARD?`, `SYST:PAN?`, `*TST?`. No mismatch.

## Findings

| # | Finding | Proof | Status |
|---|---|---|---|
| 1 | Statistics charge and energy used the window setting, not the time the rows cover | 10 min window at 4 s of data showed 52.67 uAh; Totals said 348.6 nAh. After: 348.5 nAh, Duration 3.99 s | Fixed (`stats.dur` in `state/stream.ts`, `Readouts.tsx`) |
| 2 | Export dialog "Lost samples" summed counters idle+good+bad | Code: indices 1,2,3 instead of 4,8,9 as in status bar and Review | Fixed (`Dialogs.tsx`) |
| 3 | Export CSV row count `n` incremented per block, not per row written, in one branch | Code read | Fixed |
| 4 | Set voltage and limit capped at 15 V and 3 A, firmware accepts 15.2 V and 3.3 A (`CFG_VOUT_MAX_MV`, `CFG_ISET_MAX_MA`); typed over-range values were clamped silently | Firmware constants | Fixed: `V_MAX`, `I_MAX` in `state/unit.ts`, toast "Out of range" instead of clamp |
| 5 | Settings number field rewrote its text while typing | Probe: text became garbled | Fixed: sync only when not focused, strict number parse |
| 6 | Settings: no Modal (no focus, no Enter), Save closed on a failed send, "Auto" discharge button did nothing, self-test result dropped, hard-coded rate and averaging | Probe: focus on BODY, Enter did not save | Fixed: uses `Modal`, failed changes stay as drafts, Auto greyed with reason, self-test via `unit.selfTest`, live rate and averaging shown. Probe after: focus in field, Enter saves, Esc closes, Cancel keeps value |
| 7 | Hotkey on a disabled command gave no feedback (Ctrl+W, Ctrl+O) | Probe: "(nothing)" | Fixed: toast "No recording open." and "Output is off." |
| 8 | Fake "On" state on Auto discharge and Short guard toggles | Code: `class="tog on"` fixed | Fixed: neutral, greyed with reason |
| 9 | Log current pane: fixed 1 uA floor and 3 A top hid values under 1 uA and above 3 A, zero and negative gave no notice | Code; spec resolution 100 nA, unit reaches 3.3 A | Fixed: `logRange` decades from the data, 10 A top above 3 A, "Zero or below not shown" note, Live and Review |
| 10 | Review legend stats stale when zoomed or panned | Memo deps missed v0, v1 | Fixed |
| 11 | Sequence: number fields kept unapplied text on blur; stop-if-current field missing though in model and mockup 04; preview current limit had no axis; CSV lost the stop value; limits text 15/3 | Mockup 04 compare | Fixed: reset on blur, Stop if current over field, own V and A axes, CSV column, limits from `V_MAX` and `I_MAX` |
| 12 | Console mode button greyed without a reason | Code | Fixed: title "Not built yet." |
| 13 | Number parsing with `parseFloat` accepted "3abc" as 3 | Code | Fixed: strict `num()` in `format.ts` for fields, export block length validated |
| 14 | Web link (`link/device.ts`) never saw firmware refusals on set commands | Code | Fixed by inference only: `SYST:ERR?` sent right after each set. Not tested against a unit [I] |
| 15 | Window mean power is mean of row means, not raw V x I; error about 1e-5 relative | Calculation | Left: needs an engine change in `crates` (not in scope). Not hidden, only negligible |
| 16 | Trigger level field shows fixed digits, so a 5 uA level reads 0.01 mA | Code | Left: design decision of the builder, needs a mockup change |
| 17 | Sequence mockup extras: Check button, step-time rows, console sequence log, "Then" | Mockup 04 compare | Left: new features, not mistakes |
| 18 | Mockup 05/06/07 differences (scan again greyed, no-firmware steps greyed) | Compare | Left: builder reasons recorded in UI-REPORT |

Text rules: searched all UI strings for "e.g.", "for example", "please", "successfully", emojis, semicolons in titles.
No offenders. One checkmark glyph in `MenuBar.tsx` is a symbol, not an emoji.

Not run in this audit: full robustness matrix at 3840x2160 and all five themes with link none, and a 30 s recording
reopened. The existing scripts cover 1024x700-class small and wide shell, recording and trigger flows.
Open for the owner: run those once on a real window.

## Test results

- `typecheck`: pass. `build`: pass. `device` build: pass.
- plotshot, menus, rec, trig, read, shell wide, shell small: all exit 0, "no errors", no console errors.
- probe2 (dialogs, settings, hotkeys): no console errors.

STATUS: DONE
