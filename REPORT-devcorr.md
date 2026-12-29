# Corrections on the unit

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
`SwapLogic.h`, `SwapTables.h`, `swap_test.cpp` and `swap_tables.py` stay as material for the range changes, in no build.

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

## Order

1. The list in the header, bend, capacitor with the curves and the switch-off. App reads it.
2. The same figures for MEAS and the display.
3. Below the range.
4. Range changes: `edge`, `kick`, `lowmid`, `lift`, `swap`. After the main session's message.
