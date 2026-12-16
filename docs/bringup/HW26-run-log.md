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

Open: the switch-on trip (26.1 to 26.4) first, then voltage 1-15 V on the Keithley; LOW noise (pass 0.45 uA or less at 400 kSPS, 5 V, 100 k pot); voltage step; ringing with 100 uF; load steps; shorts; range hold after S14 calibration.
