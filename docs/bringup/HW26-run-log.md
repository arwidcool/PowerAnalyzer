# HW-26 run log - noise fix on the bench

Board: main board V1.0 with HW-26 (18 nF in the `CV_OUT` branch) and HW-24 fitted 12-16, LDO heatsink on. 24 V from the KORAD (0.3 A limit, OVP and OCP not enabled).

| # | Test | Result | Verdict | When |
|---|---|---|---|---|
| 26.0 | flash a35d64b (F20, `CFG_HW_NOISE_FIX` 1, USB loader in front), nothing powered at the output; first try failed, WCH-Link not on USB yet | verified OK both cores; BOOT PASS 24 rungs, 0 WARN, 0 FAIL, faults none, 24 V in 23.586 V, output off; KORAD 32 mA; reset cause LOCK-UP as after earlier flashes (F27 27.8) | PASS [V]: first power-up of the changed board, output not on yet | 12-16 05:20 |
| 26.1 | first output try, Keithley alone on the posts, 100 mA limit (`HW26-data/volts.txt`) | `en cos 1` at VSET 0: OVP trip, `OUT+` 0.882 V, window 0.531 V. K1 never closed, all off | FAIL [V] | 12-16 |
| 26.2 | `en cos 1` four times, K1 open (`encos.txt`) | trips every time, 0.936-0.962 V; `OUT+` 0.069 V before and after | FAIL [V], repeatable | 12-16 |
| 26.3 | the same on the old firmware (known-good, built 12-15 01:27; `encos_oldfw.txt`), then the new build 97bc6c1 back, BOOT PASS 24 rungs | trips every time, 0.954-0.976 V. This firmware passed the same step on the original board (F28) | the board, not the firmware [V] | 12-16 |
| 26.4 | model (`D:/BetterSPICE-temp/agents/hwquiet/q47.py`, `q48.py`) | soldered right: no bump, as the original. `COS_ADJ` pulled low gives it: BAT54 of job 4 reversed, 1 k to GND, or the 470 nF of job 1 shorted | a solder fault, or a switch-on bump the model misses (its LDO enables ideally) [I]; cause open, next: read `COS_ADJ` with the output off (good 1.29 V [M]) | 12-16 |
| 26.5 | owner said "try now" (what was changed on the board: not stated); `en cos 1` twice, K1 open (`encos_fix1.txt`) | still trips, 0.827 and 0.843 V (was 0.936-0.962); `OUT+` 0.070 V before | FAIL [V], a little lower | 12-16 |
| 26.6 | `COS_ADJ` with the output off, Keithley (owner) | 1.28 V, good 1.29 V [M] | PASS [V]: BAT54 reversed, 470 nF shorted and a static pull to GND are out; the fault only shows while the LDO switches on. Next: scope on `COS_ADJ` and `VLDO` at `en cos 1` | 12-16 |
| 26.7 | scope CH1 x10 on `COS_ADJ`, single shot at `en cos 1` (`HW26-data/scope_encos.txt`) | falling-edge try not run (trace did not fit); rising edge 1.45 V never triggered; self-test PASS, LDO on, no trip. The fault counters had restarted: the board was power cycled since 26.5 | no capture; the trip is not there every time [V] | 12-16 |
| 26.8 | the same point, live view (`scope_live.txt`, `adj_off.png`, `adj_ldo.png`) | output off 1.009 V, buck on 1.013 V, LDO on 1.235 V; self-test PASS again, no fault; `OUT+` 0.18-0.19 V with the LDO on (floor was 0.07 V). Spikes about 0.3 V pp on the trace, maybe pickup on the long ground clip | FAIL [V]: at rest it is under the LDO reference (1.24 V), so the LDO pushes `OUT+` up at switch-on. 26.6 read 1.28 V: it moves between readings. 1.01 V works out to about 3.6 V at N2 (good 4.6 V) if R58, R59, R62 are right [I]. Next: N2, `CV_OUT`, CV amp in- with the output off | 12-16 |
| 26.9 | owner found the fault on the board (what it was: not stated yet); `en cos 1` twice, K1 open (`encos_fix2.txt`) | no trip; `OUT+` 0.076 V before, 0.038 V with the LDO on | PASS [V] | 12-16 |
| 26.10 | 1 to 15 V and back, K1 open, board reading (`volts_k1open.txt`) | `OUT+` +12 mV at 1 V to +31 mV at 15 V, no fault | PASS [V] | 12-16 |
| 26.11 | K1 closed at 1 V, then K1 clicked 5 times at 2 V (`k1click.txt`) | first try read only noise: the Keithley leads were off. Then 2.0123 V on all 5 closings, no fault | K1 works [V] | 12-16 |
| 26.12 | 1 to 15 V and back on the Keithley, K1 closed, no load, limit 100 mA (`volts.txt`; first try of 26.1 kept in `volts_26.1.txt`) | 1.0116, 2.0123, 3.3138, 5.0163, 8.0163, 10.0154, 12.0132, 15.0071; down 10.0146, 5.0164, 1.0118 V; spread 0.4 mV or less; no fault | PASS [V] | 12-16 |
| 26.13 | false 24 V supply trip on voltage steps (`auxcatch*.txt`) | before: SUPPLY DROP, arg 9822 mV, on the first try. Cause: the stream read the supply from a stale DMA position after a DAC write. After the fix: 24 of 24 steps, 23.91-23.94 V | firmware, fixed, PASS [V] | 12-16 |
| 26.14 | raw samples during DAC writes (`streamcheck.py`) | order strict, no zero codes, no outliers over 6 sigma, channels not correlated | the noise is not SPI data [V] | 12-16 |
| 26.15 | LOW noise at 5 V, K1 open, pump at 250 kHz, not synced (`noise_k1open*.txt`) | 0.98-1.01 uA rms at 400 kSPS; pump off 0.644; before the rework 3.16 | better than before, over the 0.45 limit [V] | 12-16 |
| 26.16 | pump 400 kHz, 16 %, synced to the ADC; phase sweep (`pumpsync.txt`) | 0.642-0.715 uA over the phases, best 600 ns; pump off 0.629 | pump noise gone from LOW [V] | 12-16 |
| 26.17 | pump check at boot and before the LDO, running watch (fault 54), `pump test 0/1` | BOOT PASS 25 rungs, 9.735 V in 10 ms (min 7.0); OUT+ + 9.33 V at 15 V, + 9.37 at 5 V; `pump 0` refused with the LDO on, works in test mode | PASS [V]. LDO refusal and trip on a low pump: not tested | 12-16 |
| 26.18 | forced ranges (`force.txt`) | `range low/mid/high`: pump voltage and IN0 do not change | FAIL [V]: forced ranges and F20 holds never reached the FETs. MID and HIGH in `noise_full.txt` and its LOW at 10 and 15 V are INVALID | 12-16 |
| 26.19 | register test of TIM1 CH4 (OpenOCD, output off) | the pin follows as GPIO; as timer output only while the counter is clocked | cause: F20 kept the counter stopped [V] | 12-16 |
| 26.20 | fix: TIM1 counts down from the limit, TIM3 reloads it every 40 ns; boot fails on a bad trip test (`noise_table.txt`) | BOOT PASS 25; IN0 0.380 V in LOW, 0.051 in MID, 0.050 in HIGH | PASS [V] | 12-16 |
| 26.21 | noise, K1 open, MID and HIGH, 1 s each (`noise_table.txt`) | table below. LOW in this file is INVALID: 0.15 s rest, OUT+ still charging through 202 R | [V] | 12-16 |
| 26.22 | LOW again, 2.5 s rest (`low_settle.txt`, `noise_low.txt`) | table below; 5 V 0.643 uA at 400 kSPS | FAIL against 0.45 uA [V]; rises with voltage, mostly under 1 kHz | 12-16 |
| 26.23 | LOW noise spectrum, settled, raw logs (`low_spec.txt`) | 15 V: wave of about 0.8-0.9 kHz, 818 nA rms in 0.7-1.5 kHz; the same band is 186 nA at 1 V, 235 at 5 V. Other bands grow far less | the part that grows with OUT+ is one slow wave, not broadband noise [V] | 12-16 |
| 26.24 | pump on / off / on at 15 V (`pump15.txt`) | 1716 / 1565 / 1457 nA at 400 kSPS: drifts down, does not follow the pump | not the pump [V] | 12-16 |
| 26.25 | suspects checked on paper | buck bursts: no, S2 2.3 shows forced PWM at no load. 47 uF losing value with voltage: unlikely, the part is a can electrolytic. The noise model has no `VPRE` noise and no source that grows with OUT+ | candidates [I]: slow `VPRE` ripple through the LDO (0.4 V headroom from 4.5 V up, S4 4.3k; 12.7 mV pp at 2 ms/div at 15 V, S4 4.7), or setpoint noise raised by the CV loop. Next: scope on `VPRE` at 1, 5, 15 V | 12-16 |
| 26.26 | `log 2048` sent 2.5-3 ms into a 0 to 14 V ramp, K1 open (`cout*.txt`, `upramp.txt`) | OVP trip every time (9 of 9), OUT+ 1.55-1.67 V, in HIGH and AUTO, limit 100 mA and 1 A, rested or not. The same ramp with no `log` passes | FAIL [V], firmware, open: cause not found. The OVP switched off as it should | 12-16 |
| 26.27 | old firmware, ramps in pieces (`ramptrace_before.txt`) | 0 to 14 V without `log`: 3 of 3 pass. With `log` at 2.5 or 5 ms: OVP trip, OUT+ 1.18 V at a 0.55 V envelope, 4.11 V at 2.32 V | OUT+ runs ahead of the setpoint when the main loop is busy. Cause [I]: the ramp took one step per loop pass, while the HW-26 shaping already had its boost on the DAC | 12-16 |
| 26.28 | ramp moved to the TIM2 interrupt, one step per 100 us, stopped once settled; `ovp` prints the least room to a trip. Flashed, BOOT PASS 25 rungs (`ramptrace_after.txt`, `rampcheck.txt`) | `log` at 2.5 to 25 ms: 9 of 9 no trip. 24 ramps with K1 open (20 / 100 / 1000 mA, 0 to 15 V) and 6 with K1 closed: no trip, least room 0.42 V. Keithley 1.0110 / 5.0135 / 10.0097 / 14.9988 V | PASS [V], 26.26 fixed | 12-16 |
| 26.29 | whole ramp over 1.2 s, old and new firmware the same (`rampslow_before.txt`, `rampslow_after.txt`) | OUT+ stops at 4.81 V (the `VPRE` floor) until 133-138 ms, then 28 V/s: 14 V after about 0.5 s. 0 to 5 V overshoots to 5.17 V | FAIL [V], open: the buck (`VPRE`) follows far too slowly, not the setpoint ramp | 12-16 |
| 26.30 | same ramps in BetterSPICE, fitted set (`D:/BetterSPICE-temp/agents/hwquiet/o/r1.txt`, `r2.txt`) | C43 94 pF as planned: 4.9 V at 11 ms, 13 V at 26 ms, 5 V peak 5.00 V. C43 82 nF: 134 ms, 420 ms, 5.15 V; bench 133, 434, 5.17 | the board acts like about 82 nF on C43, 1000 times too much [M]: cause confirmed by the owner 12-16: 100 nF fitted in job 6 instead of 47 pF. Swapped to 100 pF, see 26.31. Ramp time before the rework was never measured | 12-16 |
| 26.31 | C43 changed by the owner from 100 nF to 100 pF; ramps timed, K1 open (`ramp_c43.txt`, `ramp_c43_boot.txt`) | 0 to 5 V: 4.9 V at 18-19 ms, peak 5.01 V (was 5.17). 0 to 14 V: 13 V at 22-26 ms (was 434), no stop at 4.81 V | PASS [V], 26.29 fixed | 12-16 |
| 26.32 | 30 ramps again, 6 with K1 closed (`rampcheck_c43.txt`); LDO switch-on 10 times (`encheck.txt`) | no trip, least room 0.42 V; Keithley 1.0113 / 5.0158 / 10.0154 / 15.0084 V. Switch-on 10 of 10. Just after the board powered up, 3 switch-ons were refused: PG_LMR low. Not seen again, cause not looked into | PASS [V] | 12-16 |
| 26.33 | LOW noise after the swap, K1 open, 3 runs at 400 kSPS (`noise_low_c43*.txt`), spectrum (`low_spec_c43.txt`) | 1 V 0.47-0.49, 5 V 0.67-0.69, 10 V 1.14-1.26, 15 V 1.81-2.18 uA. Before, one run: 0.50, 0.64, 1.03, 1.66. Still the slow wave, most of it below 1.5 kHz | not better [V]: the 100 nF was not the cause. LOW noise stays open | 12-16 |

Noise, uA rms, K1 open, pump synced, 12-16 (26.21, 26.22) [V]:

| Range | OUT+ | 400 kSPS | 200 kSPS | 50 kSPS | 10 kSPS | 1 kSPS | 100 SPS |
|---|---|---|---|---|---|---|---|
| LOW | 0 V | 0.172 | 0.123 | 0.06 | 0.029 | 0.009 | 0.003 |
| LOW | 1 V | 0.496 | 0.477 | 0.448 | 0.406 | 0.296 | 0.123 |
| LOW | 5 V | 0.643 | 0.612 | 0.579 | 0.545 | 0.401 | 0.169 |
| LOW | 10 V | 1.03 | 0.996 | 0.963 | 0.938 | 0.706 | 0.343 |
| LOW | 15 V | 1.66 | 1.62 | 1.59 | 1.57 | 1.24 | 0.736 |
| MID | 0 V | 16.3 | 11.8 | 5.79 | 2.78 | 0.873 | 0.285 |
| MID | 1 V | 27.4 | 24.3 | 18.3 | 7.56 | 1.08 | 0.279 |
| MID | 5 V | 30.8 | 26.2 | 18.6 | 7.38 | 1.2 | 0.414 |
| MID | 10 V | 37 | 30.5 | 20.3 | 7.62 | 1.4 | 0.577 |
| MID | 15 V | 44.8 | 36.3 | 22.8 | 7.66 | 1.74 | 0.768 |
| HIGH | 0 V | 1422 | 1001 | 492 | 223 | 71.7 | 22.4 |
| HIGH | 1 V | 1408 | 997 | 485 | 220 | 68.6 | 22.7 |
| HIGH | 5 V | 1885 | 1358 | 572 | 246 | 75.8 | 22.1 |
| HIGH | 10 V | 2689 | 1972 | 717 | 281 | 86 | 27.5 |
| HIGH | 15 V | 3492 | 2566 | 869 | 318 | 96.6 | 27.5 |

Switch-on trip solved (26.9), 1-15 V PASS (26.12). Open: LOW noise 0.64 uA at 5 V against 0.45 (26.22), source search 26.23-26.25, next the scope on `VPRE`; LOW noise unchanged after the C43 fix (26.33); voltage step; ringing with 100 uF; load steps; shorts; range hold after S14 calibration.
