# Final hardware changes for the main board

**Superseded 12-15 for the set to fit: [HW-26 report](HW-26-noise-report.md).** Low-range noise is solved there (0.39 uA). HW-2, 22 and 23 are optional. The rest below stays valid.

Status 12-15. Marks: [V] measured on the bench, [M] simulated with BetterSPICE, [I] inferred.
Nothing in the change list is fitted or bench-tested yet.
Run files: `D:/BetterSPICE-temp/agents/hwfinal/o/`. Model: `hwgen.py` in the folder above, sets in `sets.py`.

## The answer

**Fit: 6 changes with 9 common parts, and 1 heatsink.** All 9 parts are on the main board BOM. The heatsink is not.

1. Range change without chatter, at the same current at every output voltage: HW-1 (new value), HW-2, HW-3, HW-4.
2. A short holds the set limit up to 0.1 A and about 1.13 A at the 3 A limit, not 67 to 100 mA at every limit: HW-22 and HW-23.
3. Heatsink on the LDO: HW-12.

**First bench test: HW-24 (C43).** In the model 100 uF of low-ESR capacitor at the posts and 2.9 A makes `OUT+` ring with 70 to 90 mV pp, as built and with the final set. 100 pF on C43 cures it. Fit it only if the bench shows it.

**Second: HW-25 (C40).** Same rule.

**Owner's choice, not assumed here:** what protects the LDO between 0 V and 3 V out at 3 A. See Heat.

## ACCEPTANCE

| Item | Result | Proof |
|---|---|---|
| Review 1: quiet path only in forced LOW | Rejected. The low-range noise fix is dropped | Noise table, `PROGRESS.md` |
| Review 2: gate net and FET voltage of the quiet path | Rejected with the noise fix. Net `$3N13160`, 3.3 V logic, AO3400A rated 12 V | `PROGRESS.md` |
| Review 3: only fitted LDO and parts in hand | PASS. COS29752 stays | Final change list |
| Review 4: LDO inner loop margin of the quiet path | Rejected with the noise fix. Final set leaves every loop as built | `t67.txt` |
| Review 5: noise at 100 and 1000 uF | Rejected with the noise fix. Low range stays 3.06 to 3.16 uA at 400 kSPS [V] | Noise table |
| Review 6: setpoint moves with the quiet path | Rejected: 0-15 V settles slower than as built | `t23.txt`, `t38.txt`, `t41.txt` |
| Short case | PASS. Over 1.2x the limit for 0.10 ms, as built 0.10 ms | `t67.txt` |
| HW-11 filter cap | PASS. Keep 100 nF: 2 edges with 47 nF or 100 nF | `t25.txt` |
| Only R, C and BOM FETs | PASS. 8 R and C, 1 BOM diode (allowed 12-15), no IC | Pick list |
| HW-1 | PASS, new value: 5.1 k stacked. LOW ends at 0.27 mA | `t70.txt`, `t72.txt` |
| HW-2 | PASS, fit | `t25.txt`, `t67.txt`, `t72.txt` |
| HW-3 | PASS, fit | `t25.txt`, `t67.txt`, `t72.txt` |
| HW-4 | PASS, fit, value 4.07 R | `t25.txt`, `t67.txt`, `t72.txt` |
| HW-5 to HW-9 | Rejected, replaced by HW-22 and HW-23 | `t28.txt`, `t26.txt` |
| HW-10 | Rejected. Minimum output stays 70 mV [V] | `t54.txt`, `t57.txt` |
| HW-12 | PASS, fit | Heat |
| HW-13 | Decision: not in the set, owner's choice | Heat |
| HW-14 | Rejected (owner, 12-15) | |
| HW-15 to HW-21 | Rejected, as before | CHANGES.md |
| HW-22 fold diode | PASS, fit | `t59.txt`, `t67.txt`, `t72.txt` |
| HW-23 fold node values | PASS, fit | `t61.txt`, `t61fit.txt`, `t72.txt` |
| HW-24 C43, 100 uF low-ESR load at 2.9 A | Decision: rings in the model, as built too. First bench test. Fit 100 pF if it shows | `t75.txt`, `t77.txt`, `t42.txt` |
| HW-25 C40 10 nF | Decision: second bench test. Fit if it shows | `t44.txt`, `t47.txt`, `t73.txt` |
| Speed, fixed LOW, MID and HIGH | PASS. Loops and setpoint steps as built | `t72.txt`, `t49.txt` |
| Speed, AUTO load steps | Decision: 37 of 60 steps are as fast as built, 23 are slower. Worst 0.16 ms later to 10 mV. Review 12-15 accepted up to 0.14 ms from LOW at 15 V. The other slower rows were found after that, see the step table and Costs | `t76.txt`, `t70.txt` |
| Firmware ramp, fit set | PASS. 20 mA limit, short during a 1000 uF charge: 18.99 mA true, no trip needed | `t71.txt` |
| Firmware ramp, board as built | Decision (12-15): a 20 mA short during a 1000 uF charge does not trip, 72 mA, 0.36 W. Accepted as a known limit | `t68.txt` |
| LDO heat from 0 V to 3 V at 3 A | Decision: owner's choice. Same as built, not made worse | Heat |
| Hostile second pass on the whole set | PASS. It found the 100 uF ringing, see HW-24 | `t59.txt`, `t65.txt`, `t67.txt`, `t71.txt`, `t72.txt`, `t75.txt` |

## Final change list

Do them in this order. Output off and K1 open, power removed.

| # | Item | Net and pads | Now | New | How | Without it | Proof |
|---|---|---|---|---|---|---|---|
| 1 | HW-2 | Across R127, `$3N19780` to `HIGH_CMP` | 845 k alone | 20 k + 470 nF in series, across it | Stacked | 16 edges at 1.4 V with 1000 uF, 50 as built, 2 with it | `t72.txt`, `t25.txt` |
| 2 | HW-1 | R128, `$3N19780` to GND | 649 R | 5.1 k stacked on it, 576 R | Stacked | Trip at 0.45 mA: small steps in AUTO at 5 V settle 0.4 to 0.5 ms slower than as built | `t69.txt`, `t70.txt` |
| 3 | HW-3 | U30 pin 1, now on `OUT+` | `OUT+` | `OUT+_BUF` at R42 pad 1 | Pin lifted, 1 wire, about 25 mm | Trip moves with voltage: 0.261 / 0.192 / 0.172 mA at 1.4 / 5 / 15 V | `t67.txt`, `t72.txt` |
| 4 | HW-4 | U29 pin 8, on `20mR_OUT` | Direct | 4.07 R between pin and pad: 10 R, 10 R and 22 R in parallel | Pin lifted, parts bridge the gap | Trip 0.258 / 0.114 mA at 1.4 / 5 V, none at 15 V | `t25.txt`, `t72.txt` |
| 5 | HW-22 | Q13 pin 3, on `CC_REF` | Direct | BAV99 in series. Pin 1 to the `CC_REF` pad, pin 3 to the lifted Q13 pin 3, pin 2 open | Pin lifted, 1 part | A short holds 66 to 93 mA at any limit. 0.3 V at 1 A collapses to 11 mV | `t46.txt`, `t67.txt`, `t73.txt` |
| 6 | HW-23 | R71, `+5V` to `$5N24142` | 100 k | 470 k | Value | With the diode alone a 10 mA limit holds 5.0 mA | `t61.txt` |
| 7 | HW-23 | C45, `$5N24142` to GND | 470 nF | 100 nF | Value | Keeps the fold delay as built with R71 at 470 k | `t72.txt` |
| 8 | HW-12 | Under the board at U13 | Bench heatsink | Fixed heatsink | Added | 96 C in 40 s at 3 V and 3 A [V] | S9 log |

Keep as it is: C101 100 nF (HW-11), C43 47 pF, C40 4.7 nF, R72, R37.
Three pins lifted: U30.1, U29.8, Q13.3. One wire.

## Pick list

BOM of 11-26. Price and stock were not looked up.

| Value | Package | Quantity | LCSC | For | On the BOM |
|---|---|---|---|---|---|
| 20 k | 0402 | 1 | C705630 | HW-2 | Yes |
| 470 nF | 0402 | 1 | C5448876 | HW-2. The part taken off C45 can be used | Yes |
| 5.1 k | 0402 | 1 | C54920691 | HW-1 | Yes |
| 10 R | 0603 | 2 | C22859 | HW-4 | Yes |
| 22 R | 0402 | 1 | C2929994 | HW-4 | Yes |
| BAV99 | SOT-23 | 1 | C7420336 | HW-22 | Yes |
| 470 k | 0402 | 1 | C2906944 | HW-23 | Yes |
| 100 nF | 0402 | 1 | C960916 | HW-23 | Yes |
| Heatsink | | 1 | Not on the BOM | HW-12 | **No** |
| 100 pF | 0402 | 1 | C48891836 | HW-24, only if needed | Yes |
| 10 nF | 0402 | 1 | C696856 | HW-25, only if needed | Yes |
| 100 uF polymer, 25 V, 20 mohm or less | any | 1 | Not on the BOM | HW-24 test only, not fitted | **No** |

## All items

| Item | Decision | Why |
|---|---|---|
| HW-1 | Change: 5.1 k on R128, not 634 R | 634 R gives 0.41 to 0.46 mA. 576 R gives 0.264 to 0.267 mA at every voltage and keeps the speed |
| HW-2 | Fit | Cures the chatter |
| HW-3 | Fit | Trip flat over voltage, low-range zero flat |
| HW-4 | Fit, 4.07 R from BOM parts | Trip flat over voltage, mid-range zero flat |
| HW-5 to HW-9 | Drop | 1 A into 0.3 ohm gives 22 mA, as built 76 mA |
| HW-10 | Drop | The fold node stays clamped at 0.7 V, so its FET never turns on. With a base resistor it does, but a 2.9 A step at 0.7 to 0.8 V into 1000 uF then collapses |
| HW-11 | Keep 100 nF | 2 edges with HW-2, the same as 47 nF |
| HW-12 | Fit | 83 C at 5.3 W [V] |
| HW-13 | Owner's choice | Saves 0.84 W at 3 A. Not assumed |
| HW-14 | Rejected (owner, 12-15) | |
| HW-15, 16, 17 | Rejected | LOW settles slower or HIGH loop slows down |
| HW-18 | Rejected | VSET shaping in firmware instead |
| HW-19 | Not fitted | Flat at 1 to 15 V as built [V] |
| HW-20 | Rejected | HW-2 does it |
| HW-21 | Rejected | Only moves the step to about 4.8 V |
| HW-22 | New, fit | Fold stops near 1.1 A |
| HW-23 | New, fit | Low limits hold in a short |
| HW-24 | New, only if the bench shows the fault | VPRE loop margin |
| HW-25 | New, only if the bench shows the fault | CC loop margin |

## Model against the bench

| Quantity | Model [M] | Bench [V] | File |
|---|---|---|---|
| Low-range noise, 400 kSPS | 2.87 uA | 3.06 to 3.16 uA | `t30.txt` |
| LOW to MID trip, 1.4 V | 0.446 mA | 0.460 mA | `t25.txt` |
| LOW to MID trip, 8 V | 0.212 mA | 0.208 mA | `PROGRESS.md` |
| MID to LOW trip, 1.4 V | 0.383 mA | 0.424 mA | `t25.txt` |
| Setpoint step, 63 % | 2.93 ms LOW, 3.01 ms HIGH | 2.5 to 3 ms | `t49.txt` |
| Minimum output | 71.6 mV | 70.09 mV | `t26.txt` |
| Short, 0.5 ohm, 5 V, 0.1 A limit | 67.6 mA | 66.85 to 67.80 mA | `t40.txt` |
| Fold delay, short at 3 A | 6.2 ms | About 4 ms | `t72.txt`, S10 10.3 |
| Ramp into 1000 uF, 0.1 A limit, about 1 ms over the limit | 0.3 to 0.48 A | 0.371 A | `t32.txt`, `PROGRESS.md` |

The two oscillations under HW-24 and HW-25 have no bench reading behind them.

## Before and after

![Before and after](HW-FINAL-figures/before-after.png)

Final set is HW-1, 2, 3, 4, 22, 23 with C101 at 100 nF. All [M]. The top two plots show HW-24, which is not part of the final set.

| Check | As built | Final set | File |
|---|---|---|---|
| Loop LOW / MID / HIGH, no capacitor | 310 Hz 51 deg / 8.83 kHz 99 / 256 kHz 68 | Same | `t30.txt`, `t72.txt` |
| Loop at 1000 uF | 31 / 54 / 105 deg | Same | `t30.txt`, `t72.txt` |
| Low-range noise, 400 kSPS | 2.87 uA | 2.88 uA | `t72.txt` |
| 0.1 V step, VSET shaping on, MID and HIGH | 63 % in 0.11 ms, 4.0 % over | Same | `t53.txt`, `t72.txt` |
| LOW to MID trip, 1.4 / 5 / 14 V | 0.446 / 0.230 / no return | 0.264 / 0.267 / 0.267 mA, the last at 15 V | `t25.txt`, `t72.txt` |
| Edges, 1.4 V, 1000 uF | 50 | 2 | `t25.txt`, `t72.txt` |
| Step 0-1 mA, 5 V | 26 mV, 1.40 ms | 24 mV, 1.34 ms | `t69.txt`, `t70.txt` |
| Step 0-3 mA, 5 V | 40 mV, 1.42 ms | 37 mV, 1.35 ms | `t72.txt` |
| Step 0-30 mA, 5 V | 80 mV, 1.06 ms | 74 mV, 1.00 ms | `t72.txt` |
| Step 0-0.3 A, 5 V | 160 mV, 0.53 ms | 159 mV, 0.53 ms | `t72.txt` |
| Step 0-2.9 A, 1 V | 313 mV, 0.08 ms | 314 mV, 0.02 ms | `t30.txt`, `t72.txt` |
| Step 0-2.9 A, 5 V | 764 mV, 0.38 ms | 705 mV, 0.37 ms | `t30.txt`, `t72.txt` |
| Step 0-2.9 A, 12 V | 755 mV, 0.34 ms | 726 mV, 0.35 ms | `t30.txt`, `t72.txt` |
| Step 0-2.9 A, 15.2 V | 761 mV, 1.22 ms | 733 mV, 1.38 ms | `t30.txt`, `t72.txt` |
| Step 0-2.9 A, 15.2 V, 1000 uF | 191 mV, 3.68 ms | 191 mV, 3.63 ms | `t30.txt`, `t72.txt` |
| Output at 2.9 A, 1 / 5 / 15 V | 1.0000 / 5.0000 / 15.0000 V | Same | `t67.txt`, `t72.txt` |
| 0.1 V at 0.1 A | Falls to 47 mV | Holds | `t67.txt`, `t72.txt` |
| 0.3 V at 1 A | Falls to 11 mV | Holds | `t67.txt`, `t72.txt` |
| 0.5 V at 2.9 A | Falls to 0 V | Holds | `t67.txt`, `t72.txt` |
| 0.8 V, 1000 uF, 2.9 A step from a hard start | Holds, 308 mV dip | Holds, 301 mV dip | `t65.txt` |
| CC 1 A into 0.3 ohm | 0.076 A | 0.812 A | `t67.txt`, `t72.txt` |
| CC 0.1 A into 1 ohm | 0.067 A | 0.099 A | `t67.txt`, `t72.txt` |
| 5 ohm load after a 40 ms short, 5 V | Stuck at 0.46 V | Back in 15.1 ms | `t67.txt`, `t72.txt` |
| No load after a 40 ms short, 5 V / 15 V | Back in 15.4 / 15.6 ms | Back in 15.1 / 15.2 ms | `t67.txt`, `t72.txt` |
| Start into 4700 uF, 1 A limit, 5 V | 48 ms | 29 ms | `t67.txt`, `t72.txt` |
| Start into 1000 uF, 0.1 A limit, 5 V | 48 ms | 48 ms | `t67.txt`, `t72.txt` |
| Start into a short, 3 A limit, first 100 ms | 0.12 J | 0.57 J | `t67.txt`, `t72.txt` |
| Minimum output | 71.6 mV | 71.6 mV | `t67.txt`, `t72.txt` |

### What a short really holds

5 V, 0.1 ohm. Real current at the posts, not the board's own reading.

| Limit | As built | BAV99 alone | Final set | Final set, 85 C worst diode |
|---|---|---|---|---|
| 1 mA | 66.0 mA | 1.2 mA | 1.2 mA | |
| 5 mA | 66.0 mA | 1.2 mA | 4.0 mA | |
| 10 mA | 66.1 mA | 5.0 mA | 9.0 mA | 3.5 mA |
| 20 mA | 66.2 mA | 15.0 mA | 19.0 mA | 13.1 mA |
| 100 mA | 67.0 mA | 94.8 mA | 98.8 mA | 87.7 mA |

File `t61.txt`. Corrected: the earlier line "10, 100 and 500 mA limits hold exactly" was the board's own reading, which is 5.1 mA high in a short.
A 47 k base resistor instead gives 6.7 mA at 10 mA. Rejected.

| Limit, by the board's reading | Final set 25 C | 85 C worst | File |
|---|---|---|---|
| 500 mA | 487 mA | 377 mA | `t59.txt` |
| 1 A | 813 mA, 3.8 W | 544 mA | `t59.txt` |
| 3 A | 1.13 A, 5.2 W | 0.77 A, 3.6 W | `t59.txt` |
| 3 A, worst diode | 1.22 A, 5.7 W | | `t59.txt` |
| 3 A, worst diode, 40 C | 1.16 A, 5.4 W | | `t59.txt` |
| 3 A, worst diode, 0 C | 1.33 A, 6.1 W | | `t59.txt` |

The change can only lower a limit, never raise one.

### The INA zero in normal CV

The fold transistor's base current lifts `INA_REF` whenever `VLDO` is under about 0.6 V. This is there as built.

| Zero error, no load | As built | Final set |
|---|---|---|
| 0.3 V, HIGH | 5.6 mA | 1.1 mA |
| 0.3 V, MID | 58 uA | 12 uA |
| 0.3 V, LOW | 1.5 uA | 0.4 uA |
| 0.5 V, HIGH | 4.9 mA | 0.4 mA |
| 0.8 V and up, HIGH | 9 uA | 7 uA |

File `t61.txt`.

### Fold delay

5 V, short at 50 ms. File `t72.txt`.

Time until the current is under 1.5x its end value, the end value, and the LDO energy in the first 21 ms. 0 ms: the current never goes over.

| Limit and short | As built | Final set | Final set, hot | Final set, cold |
|---|---|---|---|---|
| 3 A, 0.1 ohm | 6.18 ms, then 93 mA, 0.0852 J | 5.95 ms, then 1128 mA, 0.1566 J | 6.05 ms, then 771 mA, 0.1324 J | 5.87 ms, then 1328 mA, 0.1699 J |
| 3 A, 0.02 ohm | 6.14 ms, then 93 mA, 0.0897 J | 5.84 ms, then 1128 mA, 0.1623 J | 5.94 ms, then 771 mA, 0.1372 J | 5.76 ms, then 1328 mA, 0.1764 J |
| 1 A, 0.1 ohm | 5.95 ms, then 76 mA, 0.0327 J | 0.00 ms, then 812 mA, 0.0854 J | 5.34 ms, then 542 mA, 0.0661 J | 0.00 ms, then 921 mA, 0.0932 J |
| 0.02 A, 0.1 ohm | 4.99 ms, then 66 mA, 0.0072 J | 1.10 ms, then 19 mA, 0.0037 J | 1.10 ms, then 13 mA, 0.0032 J | 1.10 ms, then 19 mA, 0.0037 J |
| 0.02 A, 0.05 ohm | pulses, then 74 mA, 0.0076 J | 1.85 ms, then 19 mA, 0.0040 J | 1.91 ms, then 13 mA, 0.0035 J | 1.91 ms, then 19 mA, 0.0040 J |

The fold is not slower than as built at any limit. A 3 A short puts more energy in the LDO because it holds 1.13 A, not 93 mA.

### Every load step in AUTO

0 to the given current. Time to get back within 10 mV, then within 1 mV. Capacitor ESR 30 mohm. File `t76.txt`.
This is the board as it will be fitted, with C43 at 47 pF. "Never" is the HW-24 fault.
"Slower" marks every row where the final set is over 0.02 ms slower to 10 mV, or over 5 % slower to 1 mV.

| Output | Capacitor | Step | As built: dip, 10 mV, 1 mV | Final set: dip, 10 mV, 1 mV | |
|---|---|---|---|---|---|
| 1.4 V | none | 0-1 mA | 36 mV, 2.01, 6.74 ms | 24 mV, 1.41, 3.06 ms |  |
| 1.4 V | none | 0-3 mA | 56 mV, 2.22, 9.75 ms | 37 mV, 1.43, 5.90 ms |  |
| 1.4 V | none | 0-30 mA | 90 mV, 1.21, 7.42 ms | 74 mV, 1.01, 5.81 ms |  |
| 1.4 V | none | 0-300 mA | 122 mV, 0.21, 0.56 ms | 111 mV, 0.21, 0.56 ms |  |
| 1.4 V | none | 0-2.9 A | 314 mV, 0.07, 3.42 ms | 314 mV, 0.02, 3.35 ms |  |
| 1.4 V | 100 uF | 0-1 mA | 9 mV, 1.71, 2.30 ms | 5 mV, 1.25, 1.73 ms |  |
| 1.4 V | 100 uF | 0-3 mA | 13 mV, 1.64, 1.91 ms | 10 mV, 0.89, 1.41 ms |  |
| 1.4 V | 100 uF | 0-30 mA | 46 mV, 0.71, 1.01 ms | 39 mV, 0.40, 0.46 ms |  |
| 1.4 V | 100 uF | 0-300 mA | 95 mV, 0.15, 0.44 ms | 88 mV, 0.14, 0.43 ms |  |
| 1.4 V | 100 uF | 0-2.9 A | 208 mV, 0.02, 3.26 ms | 187 mV, 0.02, 3.31 ms |  |
| 1.4 V | 1000 uF | 0-1 mA | 3 mV, 0.00, 4.68 ms | 2 mV, 0.00, 3.34 ms |  |
| 1.4 V | 1000 uF | 0-3 mA | 5 mV, 0.00, 2.71 ms | 4 mV, 0.00, 2.09 ms |  |
| 1.4 V | 1000 uF | 0-30 mA | 17 mV, 0.86, 1.26 ms | 13 mV, 0.63, 0.92 ms |  |
| 1.4 V | 1000 uF | 0-300 mA | 54 mV, 0.38, 0.70 ms | 45 mV, 0.32, 0.62 ms |  |
| 1.4 V | 1000 uF | 0-2.9 A | 113 mV, 0.03, 3.19 ms | 103 mV, 0.03, 3.23 ms |  |
| 5 V | none | 0-1 mA | 26 mV, 1.40, 2.44 ms | 24 mV, 1.34, 2.36 ms |  |
| 5 V | none | 0-3 mA | 40 mV, 1.42, 5.74 ms | 37 mV, 1.35, 5.38 ms |  |
| 5 V | none | 0-30 mA | 80 mV, 1.06, 6.07 ms | 74 mV, 1.00, 5.67 ms |  |
| 5 V | none | 0-300 mA | 160 mV, 0.53, 0.55 ms | 159 mV, 0.53, 0.54 ms |  |
| 5 V | none | 0-2.9 A | 764 mV, 0.38, 0.60 ms | 705 mV, 0.37, 1.49 ms | Slower |
| 5 V | 100 uF | 0-1 mA | 5 mV, 1.13, 1.54 ms | 5 mV, 1.11, 1.53 ms |  |
| 5 V | 100 uF | 0-3 mA | 10 mV, 0.82, 1.27 ms | 10 mV, 0.79, 1.24 ms |  |
| 5 V | 100 uF | 0-30 mA | 37 mV, 0.39, 0.66 ms | 36 mV, 0.36, 0.68 ms |  |
| 5 V | 100 uF | 0-300 mA | 89 mV, 0.41, 0.52 ms | 88 mV, 0.41, 0.46 ms |  |
| 5 V | 100 uF | 0-2.9 A | 408 mV, 0.99, 1.13 ms | 391 mV, 1.03, 1.14 ms | Slower |
| 5 V | 1000 uF | 0-1 mA | 2 mV, 0.00, 3.26 ms | 2 mV, 0.00, 3.36 ms |  |
| 5 V | 1000 uF | 0-3 mA | 4 mV, 0.00, 2.12 ms | 4 mV, 0.00, 2.10 ms |  |
| 5 V | 1000 uF | 0-30 mA | 13 mV, 0.63, 0.99 ms | 13 mV, 0.63, 0.93 ms |  |
| 5 V | 1000 uF | 0-300 mA | 46 mV, 0.34, 0.73 ms | 45 mV, 0.33, 0.63 ms |  |
| 5 V | 1000 uF | 0-2.9 A | 144 mV, 0.17, 2.23 ms | 142 mV, 0.17, 3.03 ms | Slower |
| 12 V | none | 0-1 mA | 22 mV, 1.17, 1.51 ms | 23 mV, 1.25, 1.73 ms | Slower |
| 12 V | none | 0-3 mA | 34 mV, 1.18, 3.62 ms | 36 mV, 1.25, 4.60 ms | Slower |
| 12 V | none | 0-30 mA | 75 mV, 0.98, 5.18 ms | 74 mV, 0.97, 5.44 ms |  |
| 12 V | none | 0-300 mA | 320 mV, 1.06, 3.83 ms | 320 mV, 1.02, 3.16 ms |  |
| 12 V | none | 0-2.9 A | 755 mV, 0.34, 0.56 ms | 726 mV, 0.35, 1.60 ms | Slower |
| 12 V | 100 uF | 0-1 mA | 4 mV, 0.96, 1.25 ms | 5 mV, 1.07, 1.42 ms | Slower |
| 12 V | 100 uF | 0-3 mA | 9 mV, 0.70, 1.05 ms | 10 mV, 0.76, 1.16 ms | Slower |
| 12 V | 100 uF | 0-30 mA | 34 mV, 0.35, 0.87 ms | 36 mV, 0.36, 0.70 ms |  |
| 12 V | 100 uF | 0-300 mA | 95 mV, 0.70, 1.05 ms | 94 mV, 0.71, 0.91 ms |  |
| 12 V | 100 uF | 0-2.9 A | 396 mV, never | 387 mV, never |  |
| 12 V | 1000 uF | 0-1 mA | 2 mV, 0.00, 2.90 ms | 2 mV, 0.00, 3.34 ms | Slower |
| 12 V | 1000 uF | 0-3 mA | 3 mV, 0.00, 1.95 ms | 4 mV, 0.00, 2.10 ms | Slower |
| 12 V | 1000 uF | 0-30 mA | 11 mV, 0.59, 1.11 ms | 13 mV, 0.63, 0.95 ms | Slower |
| 12 V | 1000 uF | 0-300 mA | 42 mV, 0.32, 0.75 ms | 45 mV, 0.32, 0.64 ms |  |
| 12 V | 1000 uF | 0-2.9 A | 139 mV, 0.15, 1.90 ms | 138 mV, 0.16, 2.95 ms | Slower |
| 15.2 V | none | 0-1 mA | 20 mV, 1.07, 1.36 ms | 22 mV, 1.22, 1.63 ms | Slower |
| 15.2 V | none | 0-3 mA | 32 mV, 1.08, 2.43 ms | 36 mV, 1.21, 4.25 ms | Slower |
| 15.2 V | none | 0-30 mA | 59 mV, 0.74, 1.46 ms | 64 mV, 0.78, 3.06 ms | Slower |
| 15.2 V | none | 0-300 mA | 164 mV, 0.47, 7.61 ms | 162 mV, 0.47, 7.83 ms |  |
| 15.2 V | none | 0-2.9 A | 762 mV, 1.22, 9.08 ms | 733 mV, 1.38, 9.24 ms | Slower |
| 15.2 V | 100 uF | 0-1 mA | 4 mV, 0.00, 1.05 ms | 5 mV, 0.00, 1.36 ms | Slower |
| 15.2 V | 100 uF | 0-3 mA | 8 mV, 0.64, 0.92 ms | 10 mV, 0.75, 1.13 ms | Slower |
| 15.2 V | 100 uF | 0-30 mA | 32 mV, 0.36, 0.90 ms | 36 mV, 0.36, 0.70 ms |  |
| 15.2 V | 100 uF | 0-300 mA | 126 mV, 0.16, 5.76 ms | 130 mV, 0.15, 6.26 ms | Slower |
| 15.2 V | 100 uF | 0-2.9 A | 404 mV, 0.36, 8.35 ms | 399 mV, 0.40, 8.28 ms | Slower |
| 15.2 V | 1000 uF | 0-1 mA | 2 mV, 0.00, 2.71 ms | 2 mV, 0.00, 3.33 ms | Slower |
| 15.2 V | 1000 uF | 0-3 mA | 3 mV, 0.00, 1.86 ms | 4 mV, 0.00, 2.10 ms | Slower |
| 15.2 V | 1000 uF | 0-30 mA | 10 mV, 0.56, 1.13 ms | 13 mV, 0.63, 0.95 ms | Slower |
| 15.2 V | 1000 uF | 0-300 mA | 40 mV, 0.31, 0.73 ms | 45 mV, 0.32, 0.60 ms |  |
| 15.2 V | 1000 uF | 0-2.9 A | 216 mV, 1.57, 9.43 ms | 215 mV, 1.54, 9.39 ms |  |

As built never returns to LOW above 14 V, so there its speed comes with that fault.

## Costs

- The LOW range now ends at 0.27 mA. As built it ended at 0.45 mA at 1.4 V, 0.23 mA at 5 V and 0.17 mA at 14 V.
- Steps that start in LOW at 12 V and up settle to 10 mV up to 0.15 ms later than as built, and to 1 mV up to 1.8 ms later.
- The last millivolt after a 2.9 A step at 5 or 12 V takes about 1 ms longer. HW-3 causes it: without HW-3 it takes 0.55 ms at 5 V, with it 1.49 ms, as built 0.60 ms. Back within 10 mV is as fast as built. `t77.txt`.
- A 3 A short heats the LDO with 5.2 W, not 0.5 W. With the HW-12 heatsink the junction stays under 110 C at 40 C room.

## Fit only if the bench shows the fault

### HW-24: C43 47 pF to 100 pF. Test this first

Fault: with a low-ESR capacitor of about 100 uF at the posts and 2.5 A or more, the VPRE tracking loop rings. Model only, never seen on the bench. No bench run so far had that load.
It is why the 100 uF steps never settle and 1000 uF at 12 V takes 21 ms. The board as built has the same fault. With 100 pF every case is quiet.
One case differs: 5 V, 100 uF, 10 mohm rings with the final set and stops after 5 ms as built. At 5 V, 20 mohm and 3 A it is the other way round, 93 mV as built and quiet with the final set, `t74.txt`. Both sit on the same 9 degree margin.

0-2.9 A in AUTO. ESR is the capacitor plus its leads. Quiet rows give the time back within 10 mV.

| Case | As built | Final set | Final set, C43 100 pF |
|---|---|---|---|
| 5 V, 100 uF, 5 mohm | quiet, 1.21 ms | quiet, 7.89 ms | quiet, 0.24 ms |
| 5 V, 100 uF, 10 mohm | quiet, 5.21 ms | rings, 78.9 mV pp, 19.4 kHz, `VPRE` 0.69 V pp | quiet, 0.24 ms |
| 5 V, 100 uF, 20 mohm | quiet, 0.93 ms | quiet, 1.22 ms | quiet, 0.24 ms |
| 5 V, 100 uF, 30 mohm | quiet, 0.99 ms | quiet, 1.03 ms | quiet, 0.24 ms |
| 5 V, 100 uF, 50 mohm | quiet, 0.54 ms | quiet, 0.54 ms | quiet, 0.23 ms |
| 12 V, 100 uF, 5 mohm | rings, 80.7 mV pp, 44.4 kHz, `VPRE` 0.87 V pp | rings, 80.4 mV pp, 44.3 kHz, `VPRE` 0.86 V pp | quiet, 0.23 ms |
| 12 V, 100 uF, 10 mohm | rings, 76.1 mV pp, 41.2 kHz, `VPRE` 0.79 V pp | rings, 77.0 mV pp, 37.4 kHz, `VPRE` 0.79 V pp | quiet, 0.23 ms |
| 12 V, 100 uF, 20 mohm | rings, 87.1 mV pp, 21.5 kHz, `VPRE` 0.78 V pp | rings, 89.8 mV pp, 21.5 kHz, `VPRE` 0.79 V pp | quiet, 0.23 ms |
| 12 V, 100 uF, 30 mohm | rings, 85.3 mV pp, 22.9 kHz, `VPRE` 0.75 V pp | rings, 84.2 mV pp, 25.9 kHz, `VPRE` 0.75 V pp | quiet, 0.23 ms |
| 12 V, 100 uF, 50 mohm | quiet, 0.56 ms | quiet, 0.69 ms | quiet, 0.22 ms |
| 15.2 V, 100 uF, 10 mohm | rings, 72.5 mV pp, 49.9 kHz, `VPRE` 0.82 V pp | rings, 72.2 mV pp, 49.9 kHz, `VPRE` 0.83 V pp | quiet, 0.87 ms |
| 15.2 V, 100 uF, 20 mohm | quiet, 0.83 ms | quiet, 0.41 ms | quiet, 0.85 ms |
| 15.2 V, 100 uF, 30 mohm | quiet, 0.36 ms | quiet, 0.40 ms | quiet, 0.83 ms |
| 5 V, 1000 uF, 10 mohm | quiet, 0.28 ms | quiet, 0.23 ms | quiet, 0.05 ms |
| 12 V, 1000 uF, 10 mohm | quiet, 21.77 ms | quiet, 21.40 ms | quiet, 0.05 ms |
| 12 V, 1000 uF, 30 mohm | quiet, 0.15 ms | quiet, 0.16 ms | quiet, 0.04 ms |
| 15.2 V, 1000 uF, 10 mohm | quiet, 3.68 ms | quiet, 3.63 ms | quiet, 0.86 ms |
| 15.2 V, 1000 uF, 30 mohm | quiet, 1.57 ms | quiet, 1.53 ms | quiet, 0.10 ms |

Files `t75.txt`, `t77.txt`. The "never" rows in `t72.txt` ran at 10 mohm. Near the edge of the fault, at 5 V, 15.2 V or 30 mohm, small details of the start decide whether it rings. At 12 V and 30 mohm or less it rings in every run.

Test:
- Capacitor: 100 uF, 25 V or more, aluminium polymer, ESR 20 mohm or less. Not a normal electrolytic, its ESR hides the fault. Not on the BOM, test part only.
- Solder or clamp it right at the output posts, leads under 2 cm. Every 10 mohm of lead counts as ESR.
- 12 V, AUTO, limit 3.1 A. Load 2.9 A from the electronic load, on for 10 s.
- Scope on `OUT+` at the posts, AC coupled, 20 mV/div, 20 us/div, 20 MHz limit, long ground clip. Then the same on `VPRE`, 200 mV/div.
- Repeat the load step 5 times.
- Pass: `OUT+` under 10 mV pp every time. Leave C43 alone.
- Fail: `OUT+` 70 to 90 mV pp at 20 to 50 kHz, `VPRE` 0.7 to 0.9 V pp. Fit 100 pF. Anything from 10 to 70 mV pp at those frequencies is a fail too.
- Control: without the capacitor `OUT+` is quiet.

Fit: swap C43, net `$5N13755` (U16 pin 2) to `$5N3822` (R68 pin 2), for 100 pF C48891836. Or stack 47 pF on it.

| | 47 pF | 100 pF | File |
|---|---|---|---|
| VPRE loop margin, 5 / 12 / 15.2 V | 9 / 12 / 15 deg | 28 / 32 / 35 deg | `t42.txt` |
| Same, electrolytic -40 % at 0 C, 12 V | -2 deg, rings 426 mV | 17 deg, clean | `t42.txt` |
| Same, electrolytic -40 % at 85 C, 12 V | 5 deg, rings 226 mV | 18 deg, clean | `t42.txt` |
| Least headroom VPRE to VLDO, 0-2.9 A | 0.119 to 0.121 V | 0.117 to 0.119 V | `t42.txt` |
| Cost: 0-0.3 A step at 5 V | 160 mV, 0.53 ms | 192 mV, 0.79 ms | `t54.txt` |
| 0-0.3 A step at 15 V | 443 mV, 6.27 ms | 325 mV, 3.72 ms | `t59.txt`, `t58b.txt` |

67 pF still rings with a cold electrolytic. R54 or R68 at 10 k too. Rejected, `t55.txt`.

### HW-25: C40 4.7 nF to 10 nF

`$5N24160` to GND. Swap to 10 nF, C696856.
Fault: the CC loop pulses. Model only. The bench reads 66.85 to 67.80 mA in a short, but that is a mean.

Test:
- Short the posts with 0.05 ohm or less. 5 V, limit 20 mA as built, 100 mA with the final set.
- Scope across the short or a 0.05 ohm shunt, 5 mV/div, 20 us/div. Leads as short as possible.
- Pass: flat, under 1 mV pp. Leave C40 alone.
- Fail: pulses every 20 to 26 us, 7 mV pp or more. Fit 10 nF.

| | 4.7 nF | 10 nF | File |
|---|---|---|---|
| As built, 20 mA limit, 0.05 ohm | 13 to 177 mA, mean 66 | 66 mA flat | `t73.txt` |
| Final set, 20 mA limit | 19 mA flat | 19 mA flat | `t73.txt` |
| Final set, 100 mA limit | 26 to 229 mA, mean 99 | 98.75 mA flat | `t73.txt` |
| 1 A into 1000 uF | 0.2 to 2.07 A | 1.00 A flat | `t39.txt`, `t44.txt` |
| CC loop margin, 3 A into 0.1 ohm | 33 deg | 76 deg | `t47.txt` |
| CC loop margin, 1 A into 1 ohm, 1000 uF | 17 deg | 43 deg | `t47.txt` |
| Short: LDO peak current | 9.5 A | 9.5 A | `t39.txt`, `t48.txt` |
| Cost: time over 1.2x the limit | 0.10 ms | 0.16 ms | `t43.txt` |
| Cost: CC take-over at 1 A, earlier set without the fold | 1.32 ms | 1.39 ms | `t43.txt` |

22 nF is rejected: 0.26 ms over the limit, 1.52 ms take-over. `t43.txt`.

## Bench test per change

Measure before the change too. DC on the Keithley. Where to solder: Final change list.

| Item | Setup | Before | Pass after |
|---|---|---|---|
| 1. HW-24, before any rework | 12 V, 100 uF polymer at the posts, 0-2.9 A, scope on `OUT+`. Full steps under HW-24 | 70 to 90 mV pp if the fault is real | Under 10 mV pp |
| 2. HW-25, before and after HW-22 | Short of 0.05 ohm, scope. Full steps under HW-25 | 7 mV pp or more if the fault is real | Under 1 mV pp |
| HW-2, 1, 3, 4 | 1.4 V, 1000 uF, 100 k pot, current 0.1 to 0.5 mA and back, AUTO | Tens of edges | 2 edges |
| HW-1, 3, 4 | Same sweep at 1.4, 5 and 15 V | 0.46 / 0.23 / no return | 0.21 to 0.32 mA up, 0.15 to 0.26 mA down, at every voltage |
| HW-3, 4 | No load, 1 to 15 V, `adc` zero of LOW and MID | About 290 mV step on LOW near 3.3 V | No step |
| HW-22, 23 | 5 V, short through the Keithley. Limits 10, 20, 100 mA | 66 to 67 mA | 8 to 10, 18 to 20, 97 to 100 mA |
| HW-22 | 5 V, 3 A limit, guard off, short for under 2 s | About 93 mA | 0.95 to 1.25 A |
| HW-22 | 0.3 V set, 1 A load | Collapses | 0.300 V |
| HW-22 | 5 V, 5 ohm load, 40 ms short, release | Stuck near 0.46 V | Back to 5 V |
| HW-12 | 3 V, 3 A, 10 min | 83 C [V] | 85 C or less at 25 C room |

## Heat

![Limits by heat](HW-FINAL-figures/heat-limit.png)

Heatsink as tested: 10.9 C/W from case to room, from 83 C at 5.3 W [V]. Junction adds 2 C/W [I].

**A 3 A short: covered.** The fold holds 1.13 A and 5.2 W. Worst at 40 C room 5.4 W, junction about 110 C.

**3 A between 0.6 V and 3 V out: not covered, as built or after these changes.** The fold lets go above about 0.6 V at `VLDO`.

| Output at 3 A | LDO power | Time to 125 C with the heatsink [I] |
|---|---|---|
| 0.5 to 0.8 V | 11.8 to 12.6 W | 35 to 100 s |
| 1.5 V | 9.6 W | 1 to 2 min |
| 2 V | 8.1 W | Minutes |
| 3 V | 5.1 W | Never at 25 C room |

Only U13's own thermal shutdown at 125 C protects it there.

Current that keeps the junction at 110 C or less:

| Room | 0 V | 0.5 V | 1 V | 1.5 V | 2 V | 2.5 V | 3 V and up |
|---|---|---|---|---|---|---|---|
| 25 C | 1.38 A | 1.54 A | 1.76 A | 2.03 A | 2.41 A | 2.98 A | 3 A |
| 40 C | 1.14 A | 1.27 A | 1.44 A | 1.67 A | 1.98 A | 2.44 A | 3 A |

File `calc2.txt`.

Owner's choice:
- HW-13: R60 to 21.5 k puts the VPRE floor at 4.52 V and saves 0.84 W at 3 A. It helps, it does not cover 3 A at 1 V. The LDO needs 4.5 V in, so almost no margin is left.
- F22: a power limit in firmware covers all of it. Dropped by the owner 12-14.
- Neither: keep to the current table above.

## Firmware numbers

- VSET shaping in MID and HIGH: r 6.26, tp 0.527 ms, 100 us ticks. Same result as built and with the final set. No change needed.
- The LOW to MID trip moves to 0.267 mA up and 0.215 mA down. Check any constant that assumes 0.45 mA.
- The zero step near 3.3 V goes away with HW-3 and HW-4. Calibrate after the rework, not before.
- Below 0.6 V out the HIGH zero is 1.1 mA off with the final set, 5.6 mA as built.

### Ramp replay

The new `RampRate`, `ChargeWatch`, `VsetShape` and `FoldTrip` against the full board model, readings every 250 us.
The replay runs forward in steps of about 2 ms. Currents that pulse faster than that are right on average, not pulse by pulse.
The watch in these runs waits 20 ms. The firmware now waits 40 ms, which only delays a trip.

| Case | As built | Final set | File |
|---|---|---|---|
| 1000 uF, 20 mA limit, no short | 1.51 V at 150 ms, no trip | 1.38 V at 120 ms, no trip | `t64_oldwatch.txt`, `t71.txt` |
| 4700 uF, 100 mA limit | 2.92 V at 150 ms, no trip, longest gap 1.75 ms | | `t71.txt` |
| 4700 uF, 20 mA limit | 1.08 V at 150 ms, no trip, longest gap 2.50 ms | | `t71.txt` |
| 1000 uF, 20 mA limit, 0.05 ohm short at 40 ms | 72 mA true, 0.36 W, no trip | 18.99 mA true, no trip | `t68.txt`, `t71.txt` |
| 20 mA limit, short from the start | Trips at 25.75 ms | 19 mA, no trip | `t68.txt`, `t71.txt` |
| 1000 uF, 3 A limit, short at 10 ms, first 21 ms | 0.087 J, mean 4.15 W, peak 21.7 W | 0.159 J, mean 7.58 W, peak 21.7 W | `t68.txt`, `t71.txt` |
| 3 A limit, short from the start, first 21 ms | 102 mA, 0.010 J | 1.13 A, 0.111 J | `t68.txt`, `t71.txt` |

Gap: longest time between new highest readings of `OUT+`. The runs stop at 150 ms, before 15 V.

Known limit as built: a 0.05 ohm short at a 20 mA limit during a 1000 uF charge holds 72 mA, 0.36 W, and does not trip. The 25 us pulses line up with the 250 us readings. With the final set the same case holds 18.99 mA and needs no trip.

## Rejected: low-range noise fix

These variants stay rejected. The one that works is HW-26.

Low range stays 3.06 to 3.16 uA rms at 400 kSPS [V]. Averaging gives 2.7 uA at 10 kSPS, 0.83 uA at 390 SPS and 48 nA at 18 SPS [V].

| Variant | Noise [M] | What killed it | Source |
|---|---|---|---|
| 100 pF from `INA_200R_OUT` to VSENSE | 509 nA | LOW settles to 1 % in 51 ms, as built 14 ms | `PROGRESS.md`, `t23.txt` |
| 470 nF + 470 R across R58 with boost | 442 nA | `VLDO` slews 0.5 V/ms in a short | `PROGRESS.md` |
| Op-amp canceller on `COS_ADJ` | 330 to 420 nA | New IC | `PROGRESS.md` |
| LT1764AEQ | 0.78 uA [I] | Rejected by the owner | HW-14 |
| Quiet path active in AUTO | | 1 mA step dips 67 mV against 24. 264 edges at 100 uF | `t14.txt` |
| Quiet path in forced LOW | 316 nA | 0-15 V within 15 mV in 86 ms, as built 33 ms. Engages with 34 to 119 mV | `t23.txt` |
| Same with bleeds, 100 k to 1 M | | 0-15 V in AUTO in 91 to 254 ms, as built 25 ms | `PROGRESS.md` |
| Same with precharge, AO3400A | 352 nA | Engages with 270 to 650 mV | `t34.txt`, `PROGRESS.md` |
| Same with 2N7002K and slow gate | 321 to 329 nA | 50 ms wait before every move, 13 to 22 deg at 1000 uF, 14 parts | `t38.txt`, `t41.txt` |

## Rejected: other

| What | Number that killed it | File |
|---|---|---|
| HW-5 to HW-9, gated fold | 1 A into 0.3 ohm gives 22 mA | `t28.txt` |
| Q13 off | 3 A short stays at 3 A, 13 to 14 W | `t26.txt`, `t43.txt` |
| BAS416 as fold diode | 1.65 A, 7.5 W | `t46.txt` |
| Two BAT54 as fold diode | 1 A limit holds 0.49 A | `t46.txt` |
| HW-10 with a 470 k base resistor | 22 mV minimum output, but 0.8 V with 1000 uF collapses at a 2.9 A step | `t52.txt`, `t56.txt`, `t57.txt` |
| R37 larger | 26 to 39 mV minimum output, less minimum load, slower fall | `PROGRESS.md` |

## Limits that remain

- Minimum output 70 mV [V].
- 3 A below 3 V out is limited by heat, see Heat.
- A 1 A limit holds 0.81 A in a hard short, 3 A holds 1.13 A. Limits up to 0.1 A hold within 1.3 mA at 25 C. Hot they fold lower.
- Low-range noise 3.06 to 3.16 uA at 400 kSPS [V].
- LOW to MID trip spread over parts: 0.21 to 0.31 mA up, 0.16 to 0.26 mA down, 3 sigma. `calc2.txt`.
- A range change from LOW dumps the LDO capacitors into a large DUT capacitor: 2.6 to 8 A for under 50 us, as built too. `t32.txt`, `t71.txt`.
- HW-24 and HW-25 oscillations are unproven either way until the two scope tests.
- The model uses a nominal COS29752. LDO part spread was not varied.

## Hostile second pass

The exact final set, looking for a way to break it.

| Attack | Result | File |
|---|---|---|
| 0.65, 0.7, 0.8 V, 470 to 2200 uF, 2.9 A step from a hard start | Holds, dips equal to as built or smaller | `t65.txt` |
| Same at 0.8 V with the fold diode hot and cold | Holds | `t65.txt` |
| Range sweep 1.4 to 15.2 V, 0 to 1000 uF | 2 edges each | `t70.txt`, `t72.txt` |
| C101 +10, -10 and +20 %, kick cap the other way | 2 edges each | `t72.txt` |
| Slow current sweep through the fold threshold | 2 edges, no hunting | `t59.txt` |
| Short at 0.02, 0.1, 0.25 and 0.5 ohm | 1.13 / 1.13 / 3.00 / 3.00 A | `t67.txt` |
| Start into a short and into 4700 uF | Starts, or holds 1.13 A | `t67.txt`, `t72.txt` |
| Solver check: 1 us step, 10x tighter tolerance | 1.128 A both ways | `t59.txt` |
| Every item left out in turn | Each one is needed | `t25.txt`, `t67.txt`, `t72.txt` |
| 100 uF and 1000 uF at 5 to 50 mohm, 0-2.9 A | Rings at 30 mohm and less, most of all at 12 V. Cured by HW-24 | `t75.txt`, `t77.txt` |
| Nets and pads against the netlist of 12-15 | Match | `SMU/netlists/live/Netlist_MainBoard_V1.0_2026-12-15.tel` |

The whole battery in `t72.txt` is the exact final set. `t59.txt`, `t61.txt` and `t65.txt` ran with R128 at 649 R, which only sets the LOW to MID trip.

Found and fixed on the way: the base resistor collapse (HW-10 dropped), the 2 mV lift of `INA_REF` (HW-23), the slower AUTO steps (HW-1 value).

STATUS: SOLVED
