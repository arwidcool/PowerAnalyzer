# Corrections on the unit

**State: the capacitor step is written and is close to the web app on 20 recordings. It is not in the image: it does not fit, neither in
time nor in memory. The switch `CFG_DEV_CORR` is 0, the unit does what it did in 0.1.66. The rest is not started.**

Branch `device-corrections`, start 0.1.66. Goal: the stream, SCPI, the display and the web app show the same current and voltage.

## What the web app does today, in its order

Time: 1 us a sample, a point is 2.5 us, a frame 2048 samples. "Unit" says what the firmware of 0.1.66 has.

| Step | Code | What it does | Needs | Back | Ahead | Unit |
|---|---|---|---|---|---|---|
| Convert | `convert.rs` | code to A and V: gains, offsets, HIGH's knee | header, all turns (17 frames) | 0 | 0 | yes, `Cal::currentUv`, other rounding |
| Points | `order.rs` | 2 to 3 current samples and the voltage between two readings make a point, 400 kSPS | flags | 1 point | 6 us | not needed, a view of the samples |
| Bend | `pair.rs` `bend` | the frame's mean correction (`corrNa`) laid through the frames without a step | `corrNa` of 3 frames | 1 frame | 1 frame | 1 ms steps, not in the stream |
| Capacitor | `slope.rs` | C dV/dt in moves of the output and in HIGH. Nothing in LOW and MID at a steady voltage | voltage samples, move marks, range changes | 5.1 ms | 1 frame and its move mark | MEAS and display only, 1 ms steps, other law |
| Start and fall curves | `slope.rs` `fall`, `climb` | OUT+ as a curve from the marked start on | start mark, voltage | 3 ms | 1.24 ms, 3 ms | no |
| Switch-off | `pair.rs` `held_to` | the first 300 us behind the mark | start mark | 3 ms | 0.3 ms | no |
| Into a coarser range | `edge.rs` | the charge behind a change into MID or HIGH with a load | voltage | 65 us | 0.4 ms | no |
| LOW to MID ahead of a move | `kick.rs` | fixed shape, 50 us | LOW current, voltage | 0.3 ms | 40 us | no |
| LOW to MID | `lowmid.rs` | tables, 50 to 150 us | LOW current, voltage | 0.3 ms | 1 ms | no |
| MID to LOW, wave ahead | `lift.rs` | table, 137 us ahead of the change | MID current, voltage | 0.43 ms | 0 | no |
| LOW and MID, steady voltage | `swap.rs` | tables, up to 0.7 ms | both currents, voltage | 1 ms | 0.7 ms | no |
| Relay open | `pair.rs` `hand_out` | 0 V and 0 A | relay word | 0 | 0 | yes, MEAS and display |
| Short pauses | `pair.rs` `Pause` | up to 100 us without a sample: a line between the neighbours | | 1 point | 100 us | no, MEAS leaves them out |
| Below the range | `join.rs` | a line over current LOW and MID cannot read | points | 13 ms | up to 300 ms | no, MEAS gives no value |
| Own charge at a start | `start.rs` | marks only, no value changes. Its points are left out of the totals | points | 4 s | 8 ms | block marks in the header |
| User's zero | header | in `corrNa` | | | | yes |

Behind the engine (`pa-wasm`, `app/ui/src`) nothing changes a value: averages, envelopes, statistics and what is drawn. `set_plain`
switches the steps off for "as measured".

## How the unit hands it over

The codes in the stream stay as measured. What is taken off goes beside them in the frame's header, behind byte 92, in a list
that also names the steps the unit has done. The app subtracts the list and leaves out those steps.

- As measured: do not subtract. Nothing has to be put back.
- Older recordings and firmware have no list: the app works as before.
- Older apps skip it: they go by `hdrBytes`, `codesOff`, `flagsOff`.
- USB sends the ring by DMA without a copy. That stays. Its header packet is 1024 bytes.
- Changing the codes would not fit: HIGH's step is 95 uA, LOW and MID end at code 107, and the ring is read by the range and guard code.

The unfinished commit c966829 changed the codes and sent notes to put them back. Its app part is taken out again.
Its firmware part held the peak tables of 0.1.68 and is taken out too. Both are in the history.

## Room, 0.1.66

| Memory | Used | Free up to its limit |
|---|---|---|
| ITCM | 127,084 of 131,072 B | 56 B |
| DTCM | 260,700 of 261,376 B | 676 B |
| V5F flash | 352,824 of 368,640 B | 4,756 B |
| V3F code RAM | 52,784 of 63,488 B | 8,799 B |
| V3F data RAM | 416,008 of 416,768 B | 760 B |
| Update file | 56 of 56 sectors | 7,424 B in the V5F image, 5,120 B in the V3F image |

A frame lasts 2.05 ms = 819,000 cycles of the V5F.

## Step 1: bend, capacitor, start and fall curves, switch-off

Built: `board/CapCurrent.h` (the law, portable), `board/CapList.h` (the list in the header), `board/CapTake` (on the unit),
the streams in `net/Services.cpp` and `board/Usb.cpp`, `pa-proto/src/taken.rs` and `pair.rs` in the app.

- With the list in a frame the app subtracts it and leaves its own step out. Its range-change steps still run.
- "As measured" from a stream with the list: the same bits as from the raw recording, all 20.
- State, voltage and time of every point: the same, all 20.
- Relay open: 0 V and 0 A as before (lm23).
- Packed LAN and page streams and USB carry the list. The plain stream of port 5026 does not: its old readers count on 88 bytes.
- A frame leaves 5.1 ms after its first sample, about 2 ms later than now: the next frame and its move mark must be in.

### Largest single difference to the web app

Unit code on the PC against the web app's own steps. "Far": no change of range 5.2 ms before or 2.8 ms after, so no line of the
capacitor step reaches one. uA, and the time in the recording.

| Recording | LOW far | MID far | HIGH far | All points, LOW / MID / HIGH |
|---|---|---|---|---|
| rpage-20, 100 starts | 5.2 at 41.209725 s | 80 at 5.818138 s | 588 at 6.855583 s | 160 / 3333 / 588 |
| rpage-19 | 8.2 at 50.541503 s | 77 at 1.534460 s | 173 at 59.605318 s | 212 / 411 / 177 |
| rpage-12, lost frames | 6.8 at 80.000890 s | 59 at 133.790018 s | 18 at 74.826698 s | 145 / 874 / 1486 |
| lm21 | **81 at 40.762168 s** | 31 at 19.562790 s | 12 at 40.629180 s | 800 / 503 / 12 |
| lm4-load | **32 at 130.178165 s** | 58 at 23.858640 s | 7 at 28.931778 s | 6427 / 159 / 91 |
| lm2-free | 0.25 at 75.795390 s | 67 at 70.642858 s | 17 at 80.791278 s | 93 / 160 / 17 |
| lm2-load | 0.08 at 63.131285 s | 28 at 52.578298 s | 0.06 at 63.100260 s | 0.9 / 28 / 0.2 |
| lm22 | 4.3 at 7.219328 s | 81 at 7.260355 s | none | 24 / 81 / 0 |
| lm23 | 0.0005 at 15.979515 s | 86 at 0.129018 s | none | 0.0005 / 86 / 0 |
| id1-lowstep | 4.1 at 10.189018 s | none | none | 4.1 / 0.005 / 0 |
| 10 single steps of 12-27, raw-RC | 4.4 at 0.351438 s, start 8 V | 15 at 0.166358 s, 4 to 15 V | none | 4.7 / 15 / 0 |

One code is 0.0095 uA in LOW, 0.95 in MID, 95 in HIGH.

- These figures are from before the last speed-up. After it 13 recordings were run again. The largest value changed in three single steps, in
  MID: 10.9 to 11.3, 14.9 to 15.0, 0.4 to 10.3 uA.
- MID far: 2.7 to 18.6 mA are measured there, so it is up to 1.5 % of it. Looked at in lm22: one bin of 20 us took another window.
- **Not explained: LOW of lm21 and lm4-load, HIGH at 6.855583 s in rpage-20. Open.**
- Near a range change the web app also cuts its lines at the peaks of `swap.rs`. The unit cannot before the last step. Seen in single
  cases, not proven for all that is left there, the 3333 and 6427 uA among it.

### What it takes

| | Needs | Free up to the limit, this branch | Missing |
|---|---|---|---|
| ITCM | 9,672 B (linked) | 123 B | 9.5 KB |
| DTCM | 5.7 KB: state 5,232 B, one list 384 B | 676 B | 5 KB |
| V5F flash | about 11.8 KB: 11,084 B the law, the rest the streams | 4,776 B | 7 KB |
| Time, V5F | see below | not known | |

Time by count of instructions on real frames, not measured on the unit. A frame lasts 819,000 cycles. The first figure is one
instruction a cycle, the second one waits for every load, multiply and jump.

| Frame | Least | Most | Share of the core |
|---|---|---|---|
| Nothing taken off: LOW and MID at a steady voltage | 74,000 to 95,000 | 168,000 to 316,000 | 9 to 39 % |
| With values: a move, or HIGH | 326,000 to 579,000 | 1,007,000 to 1,562,000 | 40 to 191 % |

**Time is the hard limit.** In a rise the main loop is late already: the note at `CFG_ETH_BEHIND_FRAMES` has 6.6 ms a pass for 4.1 ms of samples.

It uses the V5F's FPU, which the startup switches on and nothing has used yet. No divide and no root instruction, no interrupt runs in
it. Not tried on the unit. A version in whole numbers only gave close results too and takes 12.7 KB.

### What could make room. Not decided, not done

- Time: a cheaper law for the slope. Its values then differ from the web app of today, and the measure is what is left with nothing connected.
  Or the display core, which is for the display only by the owner's rule.
- Shared RAM: the clip ring of the display with 7 pieces in place of 8 gives 30 KB.
- ITCM: `s_lines` (4 KB, logic lines) can lie in shared RAM.
- Flash: the console's bench commands take about 24 KB of the V5F image.
- The range-change steps need about 10 KB of flash more for tables and code [estimate].

## The known recharge for the range decision

Owner, 12-29: the range is to be decided on the corrected current. That happens 11 to 14 us after LOW to MID, so the value has to be there in
the interrupt. Step 1 cannot give it: it is ready 5 ms later. Range code is not touched here.

It needs no state and no wait: the recharge follows from LOW's current before the change and the time since. From the tables of 0.1.70
(`UPS_FEW`, `UPS`), LOW from 0 to 520 uA, a straight line for each microsecond:

| us after the change | Recharge, uA, LOW in uA | Off from the tables at most |
|---|---|---|
| 8 | 2199 + 62.9 x LOW | 0.56 mA |
| 11 | 1751 + 59.3 x LOW | 0.53 mA |
| 14 | 1308 + 55.8 x LOW | 0.51 mA |
| 20 | 545 + 49.5 x LOW | 0.44 mA |
| 40 | -1424 + 33.3 x LOW | 0.30 mA |

- Where: two 16-bit numbers for each microsecond in DTCM (`.dconst`), read in the interrupt that has the two samples.
- DTCM: 132 B for 8 to 40 us, 256 B for 0 to 63 us. It fits in the 676 B.
- ITCM: about 70 B, about 25 cycles: one read, one multiply, one subtract [estimate]. 123 B are free.
- It needs LOW's level before the change (the last 6 points less the very last) and the time of the change, in samples.
- The tables are for our own capacitor. A device with a capacitor of its own shares the charge: not covered, not tested.
- LOW under 0 has its own table (`UPS_UNDER`), not in the lines above.

## Order from here

1. Decide on time and room for step 1.
2. The same figures for MEAS and the display. Not started: MEAS still has its own way with 1 ms steps.
3. Below the range. Not started. The line needs to know up to 300 ms ahead, the ring holds 16: the unit can only send start, end and both
   levels once the stretch is over, and MEAS has to wait for it.
4. Range changes: `edge`, `kick`, `lowmid`, `lift`, `swap` as in web app 0.1.70 (merged here). Not started. 0.1.71 will have `SHARE_UP` 0.2.

Marks of the unit's own charge (`start.rs`) change no value and stay in the app.

## Checks

- Firmware with the switch off: builds, all size gates pass, `fw_rules` clean. ITCM and flash no larger than before.
- With the switch on: compiles, does not link (figures above).
- `capcurrent_test`, in `host_tests.bat`, and `streamcorr_test`: pass. `pa-dsp` and `pa-proto`: all tests pass.
- Not run: the other firmware host tests, the network and USB tests with the list, anything on the unit.
- Compare again: `capcurrent_test.exe raw.bin out.bin`, then `devcap raw.bin out.bin 8`.
- `platformio.ini` has this branch's own build folder. Not committed.
