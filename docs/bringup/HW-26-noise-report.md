# HW-26: low-range noise fix

Status 12-16. [V] measured on the bench, [M] simulated with BetterSPICE. Jobs 1 to 6 (this set) soldered by the owner 12-16, not powered since.
Work: `D:/BetterSPICE-temp/agents/hwquiet/`, final set `q32.py` (`G`), results `o/q32.txt`.

**Result: LOW noise at 400 kSPS 3.1 uA [V] to 0.35 uA [M], worst part tolerance 0.39.**
The current sensing stays as built (owner, 12-16). Firmware F20 holds the finest range instead of HW-1, HW-3 and HW-4.

## The set

| Net | Change | BOM |
|---|---|---|
| `VLDO` to `COS_ADJ`, across R58 | 100 R + 100 R + 470 nF in series | C2906860 x2, C5448876 |
| CV amp in- to its C39 leg, R55 | 10 k to 100 k | C55205171 |
| CV amp in- to node N2 (C39 pad 2) | 47 pF | C60137 |
| CV amp in- to `GND` | 3 k + 47 nF in series | C453635, C466239 |
| `CC_OUT` to `COS_ADJ` | BAT54 (anode at `CC_OUT`) + 100 R | C53207106, C2906860 |
| `CV_OUT` to `COS_ADJ` | 18 nF (was 100 nF, fitted 12-16, to be swapped) + BAV99 with pins 1 and 2 joined + 100 R | in hand, C7420336, C2906860 |
| `VPRE` tracking cap C43 | 47 pF stacked, 94 pF (HW-24) | C60137 |

Cause of the noise: the LDO reference, 1.24 V, gained by 17.4 on `VLDO`, drives current through 202 ohm into 47 uF on `OUT+`.
The RC across R58 cuts that gain. R55 and the two RC parts at in- give the CV loop the same gain back.

## Checks [M]

| Check | As built | With the set | |
|---|---|---|---|
| LOW noise 400k / 10k / 1k SPS | 2867 nA at 400k | 351 / 307 / 191 nA | PASS |
| LOW noise, 6 corners (5 % R, 20 % C) | | 326 to 392 nA | PASS |
| MID / HIGH noise 400 kSPS | 70 uA / 920 uA | 16 uA / 903 uA (INA240 itself 894) | |
| LOW loop, 0 / 100 / 1000 uF | 310 Hz 51 deg / 134 54 / 31 | 321 Hz 44 / 141 52 / 34 Hz 34 deg, corner worst 21 | PASS |
| MID loop | 8.8 kHz 99 deg | 5.8 kHz 82 deg | PASS |
| HIGH loop, 0 uF / 100 uF | 256 kHz 68 / 110 kHz 57 deg | 84 kHz 95 / 58 kHz 79 deg | PASS |
| Trip up, 1.4 / 3 / 5 / 10 / 15 V | 0.451 / 0.381 / 0.235 / 0.205 / 0.175 mA | The same | as built |
| Trip down, same | 0.378 / 0.330 / 0.161 / 0.131 / 0.101 mA | The same | as built |
| Ripple, 1 / 5 / 12 / 15 V, 0 / 10 / 100 / 1000 uF, 0 to 2.9 A | | 0.00 mV, all 112 points and all corners | PASS |
| Limit into a load: 20 mA 100 ohm, 0.1 A 10 ohm, 1 A 2 ohm, 3 A 2 ohm | 3 A: 106 mA ripple | Holds within 0.2 %, no ripple | PASS |
| 0.1 A into 10 ohm with 1000 uF | 102.6 mA, 3.2 mA ripple | 102.3 mA, 2.2 mA ripple at 60 ms | as built |
| Short, time over 1.2x the limit, 5 V 0.1 A / 15 V 3 A | 0.17 / 0.11 ms | 0.22 / 0.22 ms | PASS |
| Short with HW-22 and HW-23 added, 20 mA / 0.1 A / 3 A | | 19.0 / 98.7 / 1128 mA | PASS |
| Charge 1000 uF to 5 V at 1 A, to 12 V at 3 A | No overshoot | No overshoot; 4.4 mV ripple at the end at 12 V, 3 A (as built 0.8) | PASS |

Load steps in AUTO, 1 us edge. Dip, then time to 10 mV:

| Step | As built | With the set |
|---|---|---|
| 1.8 V, 0 to 10 mA | 82 mV, 2.9 ms | 33 mV, 6.7 ms |
| 3.3 V, 0 to 10 mA | 64 mV, 1.5 ms | 30 mV, 5.7 ms |
| 3.3 V, 0 to 0.3 A | 116 mV, 0.13 ms | 68 mV, 3.0 ms |
| 5 V, 0 to 2.9 A | 764 mV, 0.38 ms | 767 mV, 1.5 ms |
| 5 V, 0 to 2.9 A, 100 uF | 408 mV, 0.99 ms | 432 mV, 0.9 ms |
| 15 V, 0 to 2.9 A | 764 mV, 0.20 ms | 767 mV, 2.0 ms |

## Costs

- Range-crossing load steps settle slower to the last 10 mV, up to 7 ms. 100 k x 47 nF sets it.
- 22 nF instead of 47 nF: 7.3 ms instead of 9.3 to 1 mV, but about 90 nA more noise. Not taken.
- HIGH noise stays: it is the INA240.
- `VSET` gets a second slow pole. Firmware needs two-stage shaping, below.

## Firmware

`CFG_HW_NOISE_FIX` in `include/board_config.h` is 1 since 12-16. **Flash it before the output is used.**
With the old single stage a step overshoots by 84 % [M]. `VsetShape` then runs two stages (3.3 ms and 5.2 ms, r = 3) in every range.

| Step | Parts, no shaping | Parts, two stages |
|---|---|---|
| 5 to 5.1 V, LOW: 63 % / 1 % | 8.3 / 27 ms | 2.2 / 6.6 ms, 0.8 mV over |
| 5 to 5.1 V, HIGH | 8.3 / 28 ms | 2.2 / 8.2 ms, 0.1 mV over |
| 0.5 to 15 V, HIGH | | 25 ms to 1 %, 0.5 mV over |
| 1 to 5 V, LOW | 10.4 / 29 ms | 4.4 / 10.3 ms, 11 mV over |

As built, unshaped: 2.9 to 3.0 ms to 63 %, 14 to 15 ms to 1 %. Host tests PASS for both settings, both settings build.

## Tried and dropped

| Variant | Why |
|---|---|
| 47 pF to 68 pF at in-, C43 as built | 300 mV ringing at 2.9 A, 100 uF |
| 2.2 k instead of 3 k | 4.5 mV ripple at light load in one tolerance corner; 165 mV ringing at 2.9 A, 100 uF |
| No BAT54 | A short stays over the limit 3.2 to 4.6 ms |
| No BAV99 branch | 0 to 0.3 A at 3.3 V dips 249 mV, as built 116 |
| Two BAT54 in place of the BAV99 | 61 mV instead of 69, one part more |
| HW-1, HW-3, HW-4 | Rewire the current sensing. Owner, 12-16: no |

STATUS: noise solved in simulation. OPEN 12-16: overshoot when a load switches on is larger than as built (3.3 V, 0.1 to 100 mA: 292 against 165 mV [M], `o/q38.txt`). Fitted 12-16. Change: 18 nF instead of 100 nF in job 5. Overshoot then 174 mV to 100 mA, 288 to 300 mA (as built 180), 223 to 1 A (180); 15 V to 1 A dips 567 mV (401). Noise, loops, ringing, shorts, current limit, charging and corners PASS [M], full check at 22 nF with +-20 % (`o/q44.txt`, `q45.txt`, `q46.txt`). Bench check after fitting: rework guide, checks A and B.
