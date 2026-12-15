# S11 run log - output discharge

Bench: 1000 uF across the posts, SENSE+ / SENSE- on the cap, Keithley 2000 DCV on the posts, scope CH1 x1 spring tip on the posts, KP184 plugged in with its input off. Limit 100 mA. Steps in `firmware/main-h417/reports/S11-discharge-report.md`. Data in `S11-data/`.

| # | Test | Result | Verdict | When |
|---|---|---|---|---|
| 11.0 | setup check at 0.3 V (`check0-6.txt`) | first fit: posts clamped at 27-45 mV, ~0.4 Ohm across the cap (board fine with K1 open); owner found and fixed the short. Then 0.310 V, low range, SENSE+ 0.313 V, SENSE- 1 mV, no fault | setup OK after the fix | 12-15 |
| 11.1 | charge to 15 V (`s11_1.txt`, `s11_1b.txt`) | `vout 15` with the short guard on: FOLD TRIP 371 mA over the 100 mA limit (1000 uF x 1 V/ms ramp, CC needs over 1 ms to take over). With `fold 0` while charging: 15.003 V, SENSE+ 14.979 V; then `fold 1`. K1 open: the cap holds, falls ~0.3 V/s (~0.3 mA, ~47 kOhm across it) [I] | PASS for the hold. FINDING: the short guard trips on any big DUT capacitor (VSET ramp counts only the board's own output caps) | 12-15 |
| 11.1b | `dis 1` with the LDO on | `refused: LDO on: 'en cos 0' first` | PASS [V] | 12-15 |
| 11.1c | `vout 0` before `en cos 0` with the cap at 15 V | OVP TRIP "OUT+ over setpoint window" 14.695 V: the source cannot pull the cap down, so the window trips | FINDING: lowering the setpoint into a charged capacitive load trips OVP. Order `en cos 0` then `vout 0` gives no trip | 12-15 |
| 11.2 | `dis 1` from 15 V, scope single 20 ms/div (`s11_2c.png`, `s11_2c_wave.csv`) | exponential fall, tau 87-92 ms (10.16 -> 5.20 V in 60 ms, 5.20 -> 2.17 V in 80 ms); 100 ms/div runs in roll mode and never triggers (`s11_2.png`, `s11_2b.png`; `:TIM:ROLL OFF` did not change it) | PASS [V]: plan 94 ms +-20 % | 12-15 |
| 11.3 | stop | "discharge off: below 0.5 V, 1000 ms", SENSE+ 0.13-0.35 V after (cap recovers a little), no fault, both pins low | PASS [V] | 12-15 |
| 11.5 | `dis 1`, `en cos 1`, `dis 0` at once (`s11_5.txt`); `dis 0` mid-fall | `en cos 1` refused: discharge on; "stopped, 192 ms, SENSE+ 2.008 V", cap holds 2.3-2.4 V; also `k1 1`, `vout 5` refused while on, "stopped, 899 ms" | PASS [V] | 12-15 |
| 11.5a | `en cos 1` with the cap still at 1.7-2.3 V | self-test FAIL: SENSE+ 1.740 V vs OUT+ 1.698 V, diff 42 mV over 20 mV: LDO stays off | FINDING: the output cannot be turned on while the DUT side holds charge | 12-15 |
| 11.5b | `dis auto 1`, `en cos 0` at 15 V (`s11_5b.txt`) | "auto discharge on", 15 V -> 0.14 V in 1.5 s, no fault | PASS [V] | 12-15 |
| 11.5c | `dis auto 1`, OVP trip (`ovp 6` at 15 V) | OVP trip fault kept in the log, "auto discharge on", cap 0.17 V after 1.8 s. The second trip (OUT+ 15.02 V over the 6 V limit) also turns the buck off: `en lmr 1` needed after | PASS [V] | 12-15 |
| 11.5d | `dis auto 0`, `en cos 0` (`s11_5c.txt`) | cap holds 14.68 V; manual `dis 1` -> 0.15 V | PASS [V] | 12-15 |
| 11.6 | interlocks while discharging | `en cos 1`, `k1 1`, `vout 5` refused | PASS [V] | 12-15 |
| 11.7 | `boot` (`s11_7.txt`) | `relay` rung OK, path off, both pins low | PASS [V] (rung retained from the last boot) | 12-15 |
| 11.4 | guard time-out: cap off, Riden RD6030 5 V on the posts (`s11_4.py`, `s11_4.txt`) | Keithley 5.0000 V, SENSE+ 4.994 V; `dis 1`: path on, SENSE+ 4.970 V, no early stop; "time-out, 10000 ms", fault `discharge_timeout` arg 4970 mV, both pins low. Riden read 0.02 A during (its resolution; ~53 mA expected from tau 90 ms) | PASS [V]. Riden setpoints not changed (the server asks for a confirm per value): ran at its stored 5.0 V, 0.5 A limit, OVP 15.5 V, OCP 0.5 A; output off after | 12-15 |
| 11.8 | firmware fixes for 11.1, 11.1c, 11.5a (`S10-S11-firmware-fixes-report.md`) | soft start and current-limited ramp; OVP window follows a held OUT+ down; self-test allows the cal switch drop with K1 open and refuses posts over 2.5 V. Both cores build, host tests PASS, 120 of 120 capacitor cases pass in the model [M] | code done, not flashed (unit disconnected, owner). Bench check open | 12-15 |

status-ok Open: RLY1 bounce and operate time not seen (fall starts cleanly on the scope, no step) [I]; findings 11.1 (guard vs DUT capacitance), 11.1c (OVP on setpoint down into a charged load), 11.5a (self-test refuses a charged output) need a bench check: the fixes are written and built, not flashed (11.8).
