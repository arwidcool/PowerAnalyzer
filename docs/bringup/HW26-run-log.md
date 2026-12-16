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

Switch-on trip solved (26.9), 1-15 V PASS (26.12). Open: LOW noise (pass 0.45 uA or less at 400 kSPS, 5 V, 100 k pot); voltage step; ringing with 100 uF; load steps; shorts; range hold after S14 calibration.
