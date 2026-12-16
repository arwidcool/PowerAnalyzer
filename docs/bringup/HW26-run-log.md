# HW-26 run log - noise fix on the bench

Board: main board V1.0 with HW-26 (18 nF in the `CV_OUT` branch) and HW-24 fitted 12-16, LDO heatsink on. 24 V from the KORAD (0.3 A limit, OVP and OCP not enabled).

| # | Test | Result | Verdict | When |
|---|---|---|---|---|
| 26.0 | flash a35d64b (F20, `CFG_HW_NOISE_FIX` 1, USB loader in front), nothing powered at the output; first try failed, WCH-Link not on USB yet | verified OK both cores; BOOT PASS 24 rungs, 0 WARN, 0 FAIL, faults none, 24 V in 23.586 V, output off; KORAD 32 mA; reset cause LOCK-UP as after earlier flashes (F27 27.8) | PASS [V]: first power-up of the changed board, output not on yet | 12-16 05:20 |

Open: voltage 1-15 V on the Keithley; LOW noise (pass 0.45 uA or less at 400 kSPS, 5 V, 100 k pot); voltage step; ringing with 100 uF; load steps; shorts; range hold after S14 calibration.
