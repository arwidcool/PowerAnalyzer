# Corrections: on the unit or in the web app

**State: one correction is on the unit, the known recharge in the range decision. It is built on main 0.1.68, not installed. All others stay in the
web app, which is main's 0.1.72, unchanged. The stream is as before: no step is done on the unit, so its header needs no list.**

Owner's rule, 12-29: a correction that comes out worse on the unit than in the web app, or takes too much processing, stays in the web app.

| Correction | Where | Why |
|---|---|---|
| Recharge after LOW to MID, for the range decision | **Unit** | No load later in 213,562 tries, needless ways to HIGH 55,612 to 3,693. 0.4 KB flash |
| Capacitor in moves and in HIGH (`slope`) | App | Three tries. The best one takes 14 to 52 % of a frame in a move and has more single points over 1 mA in MID, 498 to 461 |
| Bend of the zero through a frame (`bend`) | App | Would be level, but every frame would leave 2 ms later. Nothing is gained |
| LOW and MID at a steady voltage (`swap`) | App | Tables 5,950 B and about 10.8 KB of code, 4.2 KB of flash are free |
| LOW to MID, wave ahead of LOW (`lowmid`, `kick`, `lift`) | App | Not tried alone: about 1,300 numbers more, no room, and they stand in for the capacitor step at their points |
| Into a coarser range with a load (`edge`) | App | Not tried alone: it stands in for the capacitor step too |
| Current below the range (`join`) | App | The line needs up to 300 ms ahead, the unit holds 16 ms |
| Relay open: 0 V and 0 A | Both | As before |
| User's zero, offsets, gains | Unit | As before |

## What MEAS, SCPI and the display show differently from the web app

The unit's own reading is the mean of its samples less its capacitor by OUT+ at both ends. It keeps what flows in a range change. Worked out from
recordings the way the unit does it, not read from the unit. Largest differences, with the time in the recording:

| When | Display, 0.1 s | MEAS and SCPI, 10 ms |
|---|---|---|
| LOW, MID, no range change, steady load | 1.9 uA over, lm13, 83.504 s | 20 uA under, lm13, 82.044 s |
| Range changes in the reading | **137 uA over**, app 382 uA, 13 changes, lm24, 65.704 s | **313 uA over**, app 96 uA, 3 changes, lm4, 120.344 s |
| The reading ends beside a change | small | 92 uA over, app 361 uA, lm24, 70.284 s |
| Load in pulses, about 10 mA | 351 uA over, app 9,620 uA, lm26, 15.104 s | 514 uA over, app 9,616 uA, lm26, 15.104 s |
| Nothing connected, no move | 0.4 uA over, lm2-free, 78.604 s | 54 uA over, rpage-20, 30.714 s |
| The output moves | steps that move are left out, too few left: no reading | the same. The app shows every sample |
| Current below LOW or MID | no reading beside a move | the same. The app draws a line |

- Seen: a change from LOW to MID adds about 10 uA to a 0.1 s reading, and ten times that to one of 10 ms.
- It never shows less by more than 2.6 uA in 0.1 s. In 10 ms by up to 104 uA (lm24, 29.214 s).
- Possible later, not built: take the known charge of each change off MEAS and the display as one number. It would be closer to the app, not level.

## The range decision (556aeef)

Right after LOW up to 42 mA flow through MID into the capacitor on OUT+. HIGH is taken only when both hold: the rule of before, and the reading less
the known recharge is over MID's limit too. `board/Recharge.h`, table by `tools/recharge_table.py` from the web app's `swap.rs`.

It errs to one side only, so a load is never held back:
- The table lies under every measured recharge, by 1.5 mA at most.
- LOW's level is the lower one of its last two pairs. The time runs early by 3 us.
- LOW not known, over 0.54 mA, or OUT+ under 3 V: the rule of before alone.
- A capacitor in the device takes more charge and for longer. That counts as load, as before. lm24 and lm27 have the Field Unit, about 30 uF.

| Replay, limit 20 mA | Changes | HIGH as recorded, before / now | Loads over the limit put on top | Later | Loads that fit MID put on top, to HIGH for nothing, before / now |
|---|---|---|---|---|---|
| lm24, Field Unit | 1,612 | 0 / 0 | 97,575 | 0 | 28,276 / 1,523 of 77,376 |
| lm26 | 592 | 0 / 0 | 35,795 | 0 | 10,338 / 569 of 28,416 |
| lm27, Field Unit | 946 | 0 / 0 | 58,276 | 0 | 16,998 / 1,601 of 45,408 |

With a limit of 40 mA: 31,916 loads, none later. The commit message says 229,000 loads: 213,562 is right.

Tests against main 0.1.68: `fastgate_test` the same 2 failures and the same output, one way to LOW 2 us sooner. `softrange_test` the same 17.
`overrange_test`, `letdown_test`, `logictap_test`, `recharge_test` pass. There is no `fastrange_test` in the tree, `fastgate_test` was taken for it.

**Room.** The packed logic lines, 4 KB, moved from ITCM to shared RAM: written 64 words each 512 us, read once a frame. The display core's code RAM is
57 KB in place of 62, 3.8 KB free up to its limit.

| | Used | Limit |
|---|---|---|
| ITCM | 94.1 % | 97 % |
| DTCM | 576 B free | |
| V5F flash | 95.9 % | 97 % |
| Display core, code RAM | 90.4 % | 97 % |

About 12 instructions more in the interrupt of each pair of samples, every 4 us: under 1 % of the core [counted, not measured].

**To look at on the unit:** changes from LOW to MID that go on to HIGH, with the Field Unit and with a load step of 10 to 15 mA out of LOW. A step over the
limit out of LOW. The logic lines in the plot while a bus runs, since their memory moved.

## The capacitor step: what was tried

A frame lasts 819,000 cycles. Counted on real frames, first figure one instruction a cycle, second one with every wait. Not measured on the unit.

| Try | At rest | In a move | Against the web app |
|---|---|---|---|
| The web app's law, whole numbers (3f9a062 and before) | 9 to 39 % | 40 to 191 % | the same but for single points |
| Four or five windows, half the reach | not counted | not counted | LOW 61 to 12 uA at 0.055823 s, 12 to 11.8 V: worse |
| Lean law, 40 us bins (08df475) | 4 to 6 % | 14 to 52 % | fewer points over 0.1, 0.15 and 0.25 mA in MID, more over 1 mA; lowest in MID -1,917 to -1,827 uA at 38.903580 s, 4 to 4.2 V -639 to -536 uA at 0.053748 s |

In a rise the main loop is late already (`CFG_ETH_BEHIND_FRAMES`: 6.6 ms a pass for 4.1 ms of samples), so even the lean law makes it longer.

Found on the way, for the web app: its curve for a rise changed no point in 11 recordings, and without the curve for a fall 10 of 11 were level or better, a
switch-off from 8 V was worse (169 to 148 uA at 0.801688 s). Not changed.

**Open, not explained:** LOW of lm21 (81 uA at 40.762168 s) and lm4-load (32 uA at 130.178165 s), HIGH of rpage-20 (588 uA, 6 codes, at 6.855583 s). They are
differences between the first try and the web app. They touch nothing that is in use.

## Checks

- Firmware: builds, all size gates pass, `fw_rules` clean. Nothing the owner can see or use was taken out.
- `devmeas` (pa-dsp example) gives the table of MEAS against the app. `recharge_test raw.bin 20` gives the replay.
- Not run: the other firmware host tests, the network and USB tests, anything on the unit.
- `platformio.ini` has this branch's own build folder. Not committed.
