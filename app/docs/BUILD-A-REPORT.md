# Package A: voltage control, battery, safe output, sequence

Demo unit only. No flash, no git, no board. Nothing here is verified on real firmware.
Final run: typecheck pass, 63 of 63 tests pass, device build pass.
Screenshots: `D:/pio-build/PowerAnalyzer-app/agent-volt/shots/`.

## Built and checked

| Item | Built | Checked (numbers seen) | Shots |
|---|---|---|---|
| 62 bar | Voltage and Current blocks, 0 to 15 V scale, log 1 uA to 3 A, peak mark, drag handle, device limit on the scale | Handle drag gave "6.0000 V Set Cancel", nothing sent before Set, Esc cancels. Layouts A, B, C at 1366x768 and 1920x1080 | 01, 04, 25, 26, 27, 33 |
| 63 set window | Fixed, Battery, Sequence. Step, slider, saved values (add, rename, remove), Now and new, Cancel, Set | Typed 5.5 and Set. Stepped 5.5 to 4.7. Slider 60 % proposed 9.0000, unit unchanged until Set. Preset 1.800 plus Enter. Esc closes. Limit window set 250 mA | 02, 03 |
| 64 plot drag | Drag the voltage line, 0 to 15 V track, Set or Cancel | Drag past the top clamped to 15.0000 V, Enter sends | 05, 06 |
| 65 battery | Nine types, cells, capacity, charge, resistance per cell, cut-off, speed, when empty, CSV import, save | 4 NMC cells refused: "Pack is over 15 V." Bad CSV refused. Good CSV loaded at 4.000 V. Saved "Bench cell" | 11, 12, 28 |
| 66 running | Bar and Readings panel from `SOUR:BATT?` | Below | 13 to 16, 29 |
| 57 safe output | Output on blocked above limits, Use safe values | 12 V set, 3.6 V / 200 mA device: card, safe values 3.3000 V / 200 mA | 07, 08 |
| Fault 1 | One limit check on every link | 17 spellings refused from the console, unit stayed 3.3000 V / 500 mA. `VOLT 3.3` and `VOLT?` pass. Typed 5 V refused with a 1.5 V limit | 09, 10 |
| Fault 2 | Card at once on picking a smaller device | Output on: Output off and Use safe values both work. Output off: stays off. 1.5 V / 100 mA device gave 1.5000 V / 100 mA | 07, 08 |
| 04 sequence | Run, Sine, Square, From capture | Ran to the end, output off after it. Starts from output off (waiting, then running). 10 s recording gave 5 steps | 17 to 22, 34 |
| Settings | Every row with a command, IP and mask, clock "Set from PC" | All pages read values. Trip 800 mA and panel Graph/Out written and read back | 30, 36 |
| Left panel, Instrument menu | Relays, auto discharge, discharge now, auto-range | Discharge now closes, opens after 2 s | 31 |
| Calibrate (07) | `CAL:STAT?` states, items, meter value, Save, Stop | Voltage set 2 of 2, Save closed the dialog | 32, 35 |
| Demo | Every command below, battery model, sequence, calibration | `?fw=old` acts like old firmware | |
| Old firmware | Controls greyed, "Update the firmware." | Set voltage works (4 V). Battery, sequence, relays, discharge greyed | 23, 24 |

### Battery check by hand (NMC, 1 mAh, 200 mOhm, cut 3.0, 100x)

| Time | Seen | Model |
|---|---|---|
| Start | no-load 4.134 V, set 4.1230 V, Runs for 1.9 min | |
| 10 s | 0.913 mAh, 4.024 V | curve at 91.3 % = 4.024 V |
| Then | 3.932 (82.6 %), 3.854, 3.688 (47.7 %), 3.570 (21.6 %), 3.394 (4.2 %) | |
| About 120 s | empty at 3.097 V, output off | |

- Charge used: 87 uAh per 10 s = demo mean 0.313 mA x 100.
- Drop at peak: 23.6 mV = 118 mA x 0.2 Ohm.
- 2 cells at 59.16 %: no-load 7.5019 V = 2 x 3.751 V. Sent resistance 2 x 0.5, cut-off 2 x 3.6.
- Set charge 25 %: 7.172 V, under the 7.2 V cut, Empty with Hold, output stays on.
- Pause froze 57.448 %. Stop restored 3.3000 V, output off.
- Set voltage trails no-load by about 10 mV at 100x (the two reads are about 1 s apart).

## Unit commands

- Sequence: the app sends `OUTP ON` after `SOUR:SEQ:STAT ON`. Package C's firmware waits for the output (`SOUR:SEQ?` state 2).
- Answer formats were matched to package C's work copy (`D:/pio-build/agent-fwcmd`), still RUNNING when read.
- Package C leaves `CARD` out of `SYST:CAP?`, so card rows stay greyed on real firmware. The demo has them.
- Package C refuses Start screen Graph ("no graph screen yet") and `DIG:LEV?` ("not measured on this board"). The app shows both.

## Differences from the mockups

- Curve values differ, so the ranges differ (NMC 3.1 to 4.1 V, mockup 3.0 to 4.2 V). The window says "Typical curve". Names differ a little.
- Layouts A and B: the set button is a caret only, beside the existing digit field.
- Cut-off is per cell in the window. The unit gets the pack value.

## Curve sources (also in `ui/src/state/battmath.ts`)

| Type | Source |
|---|---|
| NMC | Zhang et al., Energies 2016, 9, 900 (model, clamped at 0 %) |
| NCA | Panasonic NCR18650B |
| LiPo | Birkl 2015 (an NMC pouch cell) |
| LFP | Chalmers MSc thesis, Andersson and Collin |
| LTO | AIMS Energy 8(5) 721, LTO/NMC at C/40 |
| NiMH | Panasonic BK-3MCC |
| Alkaline | Energizer EN91 |
| CR2032 | Panasonic |
| Lead-acid | Battery University BU-903 |

- Graph points were read by eye, about 0.02 V.
- NiMH, Alkaline and CR2032 are light-load discharge curves, not true no-load curves.

## Gaps

- Still greyed, no command: auto-zero at start, Input, Restart, Factory reset, front panel mirror, logic threshold, readout averaging and live rate, logic and external trigger source.
- UI ends at 15 V / 3 A. The firmware allows 15.2 V / 3.3 A.
- With a device limit, `APPL`, `*RCL` and `CAL:POIN` without a meter value are refused: the app cannot see what they set. Calibrate then needs the limit off.
- "Drop at peak" is the largest `SOUR:BATT?` answer seen recently.
- Sine and Square swing between the previous voltage and the step voltage. Ramp is the period, hold the duration.
- Desktop app: not built or tested.
- `MEAS:VOLT?` is not in the demo.

STATUS: DONE
