# Results rebuild report, 2026-12-14

What was rebuilt, from where, and what could not be pinned down.

## Sources

- Run logs S1-S4 and S8, `S5-firmware-notes.md`, `S7-firmware-notes.md`, the S4 fix report, the old RESULTS.md.
- The main session transcript from 2026-12-12 (owner readings, bench script console output, scope readings).
- Session scratchpad captures and scripts, copied into `S<n>-data/` (copy only).
- Bench script console output, cut from the transcript into `S<n>-data/console-*.log`.

## Written

| File | What |
|---|---|
| RESULTS.md | rewritten master: S0-S19 status, per-stage results with LATEST / superseded, cross-stage tables, S14 calibration list, open items |
| CHANGES.md | 7 board changes, 25 firmware changes, 8 tool changes; build on the board and known-good |
| FIGURES.md | 122 bench captures, 16 model figures, 54 data and log files |
| S5-run-log.md, S6-run-log.md, S7-run-log.md | new |
| S1, S2, S4 run logs | added sections at the end; old text kept |
| S0-data, S2-data … S7-data | new folders; S8-data got 24 more files |

## Could not be pinned down

1. **The "1 resistor change".** The owner said he did "the 1 resitor change, the cap on top of the resistor and the mlcc + electrolytic". The cap on the resistor is the 3.3 nF on R45 and the caps are the `VPRE` stack. Which resistor changed, and to what, is not in the evidence. Ask the owner.
2. **Exact times** for most firmware flashes: taken from the transcript, marked `~`. The `range mid` interim build: built, flash not recorded.
3. **4.3 low range at 5 V before the fix:** two records disagree, 3.96-5.95 V (scope, later) and 3.97-5.1 V at 130 Hz (S4 log). Both kept; both superseded.
4. **7.2 vs 7.4 vs 7.3b pump voltage at 5 V:** 14.35 V (scope), ~14 V and 14.43 V (Keithley, low range), 15.475 V (board, high range, ISET 200 mA). Different ranges and loads; all kept with conditions.
5. **6.2-6.5 and 7.4-7.8 minute times:** the stage window is known, the minute is not for every row (`23:4x`, `00:3x`).
6. **Inductor squeal** after fix-c: not reported again, so "gone" is inferred.
7. **`CHR_PMP_VCC`** before and after the pump FET swap: never measured.
8. **Q19 function** confirmed from the netlist text in the transcript (`CHRG_PWM` through R111 to the pump FET), not from a fresh EasyEDA export (not allowed in this task).
9. **Scope ripple** at 15 V reads ~140 mV pp on the 1 V/div DC scale: scope floor, not the board. The 15 V AC 1x figure (11-27 mV pp) stands.

## Not done (by the brief)

- No firmware, board, instrument, serial, EasyEDA or git action. No commits.
- Old run-log text kept as written, including its designators; new text names nets first.

STATUS: DONE
