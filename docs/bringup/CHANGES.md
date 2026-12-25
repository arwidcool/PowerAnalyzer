# PowerAnalyzer bring-up: board and firmware changes

Every change made during bring-up, oldest first. Rebuilt 2026-12-14 from the run logs and the session transcript.
Times local (UTC+2); `~` = time taken from the transcript, within a few minutes. `[V]` measured, `[I]` inferred, `[M]` model.
Results: [RESULTS.md](RESULTS.md). Proposed board changes: [the table below](#hardware-suggestions-every-one-and-its-state).

## Firmware on the board

| | Build | What |
|---|---|---|
| **On the board** | 2026-12-15 | S11-S18 firmware, 400/200 MHz, max setpoint 15.2 V, OVP trip print. BOOT PASS 23 rungs [V] (S10 10.6d). `board_config.h` and `Ovp.cpp` not committed |
| Known-good (`flash_run.sh known-good`) | `9d3259f` | BOOT PASS 17 rungs [V] (F28 28.3) |

Flash only with `bash tools/flash_run.sh build|debug|build100|prev|known-good`; images in `D:/pio-build` (flash_guard hook).

## Board changes

| Date | Change (net, value, function) | Why | Found by | Result after |
|---|---|---|---|---|
| 12-13 ~05:54 | 91 µF electrolytic tried on `VPRE` | VPRE sawtooth (4.3) | S4.3 | no fix, still 132 Hz 4.75-6.3 V; removed ~06:04 [V] |
| 12-13 ~17:12 | Charge-pump FET on `CHRG_PWM` (Q19): 2N7002 → AO3400A | model: 2N7002 threshold up to 2.5 V gives a weak pump | S4 model | high range 45 → 20 mV pp; auto and low still oscillate [V]. `CHR_PMP_VCC` not measured before or after |
| 12-13 ~17:23 | CV integrator cap (C39) 100 pF → 1 nF; 3.3 nF C0G stacked on the VSENSE-to-`OUT+_BUF` resistor (R45) | CV loop limit cycle with the range shunts in the loop | S4.3 root cause, model fix | flat at 1 V and 5 V all ranges; still 0.4-0.74 V pp at 10-15 V in low/auto [V] |
| 12-13 ~21:38 | 91 µF 0.35 Ω electrolytic + 2 × 22 µF ceramic stacked on the `VPRE` caps (C36/C37, 10 µF 25 V 1206) | leftover oscillation at 10-15 V | S4 fix-b | 12-27 mV pp all ranges 1-15 V, no cycle [V] |
| 12-13 ? | "1 resistor change" (owner's words) | | | NOT IDENTIFIED: the evidence does not say which resistor |
| 12-13 ~22:25 | MCU replaced (killed by accident), latest build reflashed | | | ripple and DC re-measured, same as before [V] |
| 12-14 ~02:09 | HIGH_CMP filter cap (C101) 47 → 100 nF | low/mid chatter; model predicted 94 nF cures it | S8.1 | edges 3012 → 846, cycle 9-12 ms; not cured [V]. **Still fitted: see HW-11** |
| 12-14 | Heatsink under the board at the LDO (U13) | 96 °C in 40 s at 3 V / 3 A | S9 9.6 | 83 °C after 5 min at 5.3 W [V] |

## Hardware suggestions: every one, and its state

The one list of proposed board changes (updated 2026-12-16). Add or change a row the same turn; the Stop hook checks it.
**Set (12-16): fit HW-26, HW-24 and the heatsink HW-12.** HW-1, 3 and 4 are out (owner, 12-16: no rewiring of the current sensing); firmware F20 holds the finest range that fits instead ([F20 report](../../firmware/main-h417/reports/F20-low-hold-report.md)). [Report](HW-26-noise-report.md). Optional: HW-22 + 23 (current in a dead short, owner decides), HW-2 (the firmware hold already cures the chatter). HW-26, HW-24 (12-16) and the bench heatsink are fitted. All reversible, ordinary values.
Steps and pictures: [rework-guide/rework-guide.html](rework-guide/rework-guide.html).

| # | Change (net, function, part) | Fixes | Type | State | Source |
|---|---|---|---|---|---|
| HW-1 | `HIGH_CMP` threshold node to GND (R128): 5.1 k stacked on 649 R = 576 R, C54920691 | low/mid trip moves with OUT+ | stacked | Rejected 12-16 (owner): no rewiring of the current sensing. Firmware F20 replaces it. Only works together with HW-3 and HW-4 | [final report](HW-FINAL-report.md) |
| HW-2 | 20 k + 470 nF in series across the `HIGH_CMP` hysteresis resistor (R127), C705630 + C5448876 | range chatter | stacked | Optional, PASS [M]: 50 range changes to 2 at 1.4 V, 1000 uF | [final report](HW-FINAL-report.md) |
| HW-3 | 200 R amp IN- (U30 pin 1) lifted from `OUT+`, wired to `OUT+_BUF` (R42 pad 1) | low-range zero offset | lifted pin | Rejected 12-16 (owner): no rewiring of the current sensing. Firmware F20 replaces it | [final report](HW-FINAL-report.md) |
| HW-4 | 2 R amp IN+ (U29 pin 8) lifted, one 3.9 R from the pin to its pad (owner has it, 12-15; about 6 uA lower trip above 3 V than 4.07 R [I]). Also fits: 10 R + 10 R + 22 R in parallel (4.07 R), C22859 x2 + C2929994 | trip and mid-range zero step | lifted pin | Rejected 12-16 (owner): no rewiring of the current sensing. Firmware F20 replaces it | [final report](HW-FINAL-report.md) |
| HW-5 | Fold transistor on `CC_REF` (Q13) MMBT3904 -> 2N7002K, gate leg lifted, C3008053 | short holds ~67 mA at any limit | swap | Rejected 12-15: 1 A into 0.3 ohm gives 22 mA (as built 76 mA). Replaced by HW-22 and HW-23 | [final report](HW-FINAL-report.md) |
| HW-6 | 1 M from the Q13 gate leg to the fold node, C138033 | same | stacked | Rejected 12-15: 1 A into 0.3 ohm gives 22 mA (as built 76 mA). Replaced by HW-22 and HW-23 | [final report](HW-FINAL-report.md) |
| HW-7 | Second 2N7002K: drain on the Q13 gate leg, source GND, gate wired to `CV_OUT` (~15 mm) | same, and CV sag at 0.1-0.5 V | stacked + wire | Rejected 12-15: 1 A into 0.3 ohm gives 22 mA (as built 76 mA). Replaced by HW-22 and HW-23 | [final report](HW-FINAL-report.md) |
| HW-8 | Fold resistor to `INA_REF` (R72) 100 R -> 1.00 k, C106235 | same | value | Rejected 12-15: 1 A into 0.3 ohm gives 22 mA (as built 76 mA). Replaced by HW-22 and HW-23 | [final report](HW-FINAL-report.md) |
| HW-9 | Fold blanking cap, fold node to GND (C45) 470 -> 220 nF, C50767368 | same | value | Rejected 12-15: 1 A into 0.3 ohm gives 22 mA (as built 76 mA). Replaced by HW-22 and HW-23 | [final report](HW-FINAL-report.md) |
| HW-10 | 2N7002K + 22 R from `VLDO` to GND, gate on the fold node, C3008053 + C2929994 | minimum output 70 mV -> 22-25 mV | stacked | Rejected 12-15: its gate stays at 0.7 V with the final set, and the version that turns on collapses at a 2.9 A step. Minimum output stays 70 mV [V] | [final report](HW-FINAL-report.md) |
| HW-11 | `HIGH_CMP` filter cap (C101): 100 nF is fitted, HW-1 to HW-4 were proven with 47 nF |  | value | Closed 12-15: keep 100 nF. 2 range changes with 47 or 100 nF [M] | [final report](HW-FINAL-report.md) |
| HW-12 | Heatsink under the board at the LDO (U13) | 96 C in 40 s bare at 3 V / 3 A | added | **Fit** a fixed one. Bench: 83 C at 5.3 W [V]. 3 A below 3 V out is still not covered, see HW-13 | [final report](HW-FINAL-report.md) |
| HW-13 | Lower buck floor on `VPRE` (now ~4.8 V) | same heat | value | Not in the set, owner's choice: R60 20 k to 21.5 k, floor 4.52 V, saves 0.84 W at 3 A [M]. Does not cover 1 V at 3 A. Recommended instead: firmware power limit F22, 5 W (approved by the owner 12-17, done, PASS [V], HW26 26.104) | [final report](HW-FINAL-report.md) |
| HW-14 | LDO (U13) COS29752 -> LT1764AEQ | low-range noise 3.1 uA -> ~0.78 uA at 400 kSPS [I] | swap | Rejected (owner, 12-15): the LDO is not swapped | [slow-pole report](S10-7-slow-pole-report.md) 7 |
| HW-15 | 4.7 uF `20mR_OUT` to the OUT+ buffer input (U40 in+) + 470 uF `2R_OUT` to GND | low-range noise -> 100 nA [M] | added | Rejected: LOW settles in 150-250 ms, more output capacitance (owner rule: no side effects) | [LR noise report](LR-noise-report.md) |
| HW-16 | HW-15 with 1000 uF + 220 nF across the `VLDO` divider top (R58) | -> 93 nA [M] | added | Rejected, same reason | same |
| HW-17 | 220 nF across R58 + 22 nF with 1 k across the CV integrator input (R49) | -> 567 nA [M] | added | Rejected: HIGH loop 257 -> 7 kHz, 2.9 A recovery 497 us | slow-pole report 7 |
| HW-18 | Feedback lead cap on the VSENSE resistor (R45) 3.3 -> 1 nF, or moved to the forward path | slow setpoint, 3.3 ms | value | Rejected: still over 1 ms, or LOW rings +78 to +145 %. Firmware VSET shaping instead | slow-pole report 4 |
| HW-19 | R42 1 k, C43 220 pF, R61 82 k, C99 10 nF, C101 1 nF, 3.3 nF on R50 | extra loop margin | value | Not fitted, not needed: flat at 1-15 V as built [V] | S4 run log |
| HW-20 | Hysteresis 1.18 M -> 270 k with 10 k on 590 R, low/mid 470 k | range chatter | value | Rejected; firmware hold + HW-2 | S8 |
| HW-21 | INA240 supply `+3.3V` -> `+5V` | bias step | 3 lifted pads | Rejected: only moves the step to ~4.8 V | S8 report 6 |
| HW-22 | BAV99 in series with the fold transistor collector: Q13 pin 3 lifted, BAV99 pin 1 to the `CC_REF` pad, pin 3 to the lifted pin, C7420336 | short holds ~67 mA at any limit, CV collapse at 0.1-0.5 V | lifted pin | Deferred by the owner 12-17 (Q13 was off, bending its legs did not work well), PASS [M]: 1 A limit holds 0.81 A, 3 A holds 1.13 A, 5.2 W. A diode, already on the BOM | [final report](HW-FINAL-report.md) |
| HW-23 | Fold node: R71 (`+5V`) 100 k -> 470 k C2906944, C45 (GND) 470 -> 100 nF C960916 | low limits with HW-22 | value | Deferred by the owner 12-17 (Q13 was off, bending its legs did not work well), PASS [M]: 10 / 20 / 100 mA limits hold 9.0 / 19.0 / 98.8 mA (13.1 mA at 20 mA hot) | [final report](HW-FINAL-report.md) |
| HW-24 | `VPRE` tracking loop cap (C43) 47 -> 100 pF, C48891836 | `VPRE` rings with ~100 uF low ESR at the posts and 2.9 A, as built too [M] | value | **Fitted 12-16 (owner), first with the wrong part**: meant 47 pF stacked (C60137), 94 pF. Ramps on the board match about 82 nF (HW26 26.29, 26.30). Owner 12-16: 100 nF was fitted, now changed to 100 pF. Ramps PASS (HW26 26.31, 26.32). Without it HW-26 rings at 2.9 A with 100 uF [M]. As built: Never seen on the bench. Cost: 0-0.3 A at 5 V 0.53 -> 0.79 ms | [final report](HW-FINAL-report.md) |
| HW-25 | CC loop cap (C40) 4.7 -> 10 nF, C696856 | 40 kHz current pulses in a short [M] | value | Only if bench test 2 shows it. Never seen on the bench | [final report](HW-FINAL-report.md) |
| HW-27 | R80, R81 (0 R, USB-B D+/D- to PB8/PB9) | USB 2.0 high speed for data and our own loader | added | **Planned** (owner, 12-16): fit last, once the loader is flashed. Loader written and tested on a chip model 12-16 ([report](../../firmware/main-h417/reports/USB2-loader-report.md)). Then unplug USB-B to use SWD | DECISIONS.md |
| HW-28 | Fold transistor on `CC_REF` (Q13) removed, nothing in its place | dead short holds ~67 mA at any limit; replaces HW-22 and 23 | part off | **DONE 12-25 (owner). Limits hold on the bench, 5 W limit works, loaded starts work (26.843 to 26.846); a wire short is not tested yet.** Before: PASS [M] with HW-26 and HW-24, 0.05 ohm: limits 20, 100 mA, 1 A hold exactly, 3 A stays 3 A = 13.6 W until the firmware 5 W limit (F22) takes it to 1.04 A, 4.9 W, 1.0 J in the first 0.1 s; no ripple; after the short 5.005 V at most, back in 12 to 16 ms. The diode at `EN_COS` (D15) is not the part: with it out the start is the same and the fold stays. It stays on, no path to `EN_COS` worth counting (netlist 12-25, 26.842). The watchdog is in the firmware since m40 (26.758). Bench: dead short never tested with F22 | [`S10-data/foldoff-1224.txt`](S10-data/foldoff-1224.txt) |
| HW-26 | RC across the LDO divider top R58, `VLDO` to `COS_ADJ` (100 R + 100 R + 470 nF); R55 10 k to 100 k; 47 pF CV amp in- to N2; 3 k + 47 nF in- to GND; BAT54 + 100 R `CC_OUT` to `COS_ADJ`; 100 nF + BAV99 + 100 R `CV_OUT` to `COS_ADJ` (**off since 12-25, wire at D12 (`CV_OUT`) lifted by the owner: it made the changeover to the limit ring, 26.854**) | low-range noise 3.1 uA -> 0.39 uA at 400 kSPS | 1 value, rest added | **Fitted 12-16 (owner). 12-17: BAT54 of job 4 was wired to its empty leg, corrected by the owner, current limit works again (HW26 26.87, 26.91)**, output 1 to 15 V tested, noise and load tests not yet. Alone, without HW-1, 3, 4: 0.35 uA, worst corner 0.39 [M]. Open: overshoot when a load switches on. Fitted 12-16 (owner), board boots, LDO switch-on trip solved on the board by the owner 12-16; 1 to 15 V PASS on the Keithley, no fault [V], [run log](HW26-run-log.md). 18 nF for the 100 nF in the `CV_OUT` branch (owner has 18, 22, 27 nF): 3.3 V to 100 mA 292 -> 174 mV (original board 165), to 300 mA 317 -> 288 (180), to 1 A 297 -> 223 (180); cost: 15 V to 1 A dips 567 mV (401) [M]. The 3 k on in- stays: hard to rework (owner); 4.7 k with 22 nF would give 193 mV at 300 mA. Ringing, short, current limit and tolerance check PASS [M], run at 22 nF with corners +-20 %. Firmware `CFG_HW_NOISE_FIX` is 1. Cost: range-crossing load steps take up to 6 ms to 10 mV | [HW-26 report](HW-26-noise-report.md) |

Accepted as built: pump 8.46 V above `VLDO` at 15 V (8.6 V wanted). Pre-power hand work (fan tach, `LDO_IN` cap): `SMU/MASTER.md` 6.1.

## Firmware changes

| Date | Change | Why | Found by | Result |
|---|---|---|---|---|
| 12-12 ~23:58 | PlatformIO project for both cores, Water Meter layout | start | | builds, no warnings [V] |
| 12-13 ~00:07 | `test_min`: V3F only, UART report, pin table | first contact | | UART, HSE, pins OK; clock label fixed (70 MHz boot clock) [V] |
| 12-13 ~00:19 | one upload writes both cores (`dual_core_upload.py`) | PIO stopped in the monitor after V3F | | `Verified OK` twice [V] |
| 12-13 ~01:00 | `__libc_init_array()` in `main()`; V5F parked in `reset_v3f.S`; WCH memory map | interleaved banner: both cores ran V3F image; C++ globals zero | S0 | BOOT PASS, V5F 400 MHz [V] |
| 12-13 ~01:14 | `test_clock` step test | clock options | | 0 errors to 400/200 MHz [V] |
| 12-13 ~01:46 | `tools/h417_rescue.sh` (erase through reset pin, flash known-good) | soak lock-out | S0 | recovers in 18 s [V] |
| 12-13 ~02:16 | pause in every loop that polls shared SRAM | V5F tight poll starved V3F | S0 soak | 10 min soak 0 errors [V] |
| 12-13 ~02:40 | main rule gate (`fw_rules.py`); console on DMA (USART7); DAC8551 on SPI2 + DMA 12.5 MHz; non-blocking boot steps; Arduino libs moved to `attic/` | owner main rule | | BOOT 7/7, known-good [V] |
| 12-13 ~03:16 | `EN_COS` (PF3) driven low in the pins-safe rung | `EN_COS` floated at 0.436 V, half-on | S1.9c | `EN_COS` 1.6 mV, `CC_REF` 1.126 V, known-good [V] |
| 12-13 ~03:20 | SourceEnable: `en lmr 0|1`, `PG_LMR` edges; `EN_LMR` driven low | S2 | | 8 rungs, PASS [V] |
| 12-13 ~03:30 | `en cos` interlocks (buck on, PG high, ISET set, VSET 0); VSET ramp 1 V/ms | S3 | | interlocks refuse [V], known-good |
| 12-13 ~04:0x | `vout <V>`, `iset ma <mA>`; `PG_LMR` dip now a logged note, not an LDO trip | 4.2a: PG rule turned the LDO off | S4.2a | 5.138 V [V] |
| 12-13 ~06:20 | ChargePump: TIM11 on `CHRG_PWM` 250 kHz 15 %; `pump`, `range auto|high|low` | range FETs were never on | S4.3 root cause | high range flat [V] |
| 12-13 overnight | `range mid` interim | low range oscillation | S4 | built, flash not recorded [I] |
| 12-13 ~21:54 | `CFG_VOUT_MAX_MV` 15.4 V | full 15 V with margin | S4 | 15.324-15.344 V [V], known-good |
| 12-13 ~23:10 | S5: I2c4, Ads1115, Adc51701, SelfTest, Ovp | S5 | | 14 rungs [V] |
| 12-13 ~23:2x | Retain: 512 B RETAIN region at 0x2017FD00 (308 B used); `Fault::begin` called | fault log missing | S5.6b | OVP trip kept after reboot [V], known-good |
| 12-13 ~23:35 | Relay: `k1`, `RELAY_CTRL`; `RLY1` / `RLY_FET` held low | S6 | | 15 rungs, K1 refused with LDO off [V] |
| 12-14 ~00:42 | S7: PumpMon, OutCurrent (IN2 every 2 ms), `pump 0` guard (> 20 mA with K1 closed), rung "pump vmon" | S7 | | guard refuses at 95 mA [V], known-good |
| 12-14 ~01:00 | S8: `range` shows `HIGH_CMP`/`MID_CMP`; `cmp` edge log; one-code `sweep` | S8 | | 3012 edges logged [V] |
| 12-14 ~02:3x | low/mid chatter hold (6 `HIGH_CMP` edges in 50 ms → hold MID) | chatter | S8.1 | 46 edges [V]. First flash used a stale `.pio/build` image (20 KB vs 47 KB): flash_guard added, reflashed |
| 12-14 ~02:5x | mid/high hold (6 `MID_CMP` edges in 150 ms → hold HIGH) | 30 mA chatter | S8.2 | swung low ↔ high, IN2 6.3 mA: reverted to low/mid-only fallback (519536 B) [V] |
| 12-14 ~03:0x | mid/high hold with forced MID for 5 ms on release | fix of the above | | VLDO 5.014-5.017 V held [V] |
| 12-14 03:03 | fast release on both holds ("IN1 fast", "IN2 fast") | slow release | S8 | tests A and B pass [V], known-good |
| 12-14 04:01 | console USART7 115200 → 921600 baud (`CFG_DEBUG_BAUD`, BRR 108, ~+0.5 % error); `sercmd`, `serlive`, `s1_vset_sweep` read `SMU_BAUD`, default 921600 | faster bench tests: 3 commands round trip 0.28 s | | both cores verified, BOOT PASS 17/17 [V] |
| 12-14 to 12-15 | V5F main core, S11-S18, 400/200 MHz, memory passes | | | per change: `git log`, [F27](F27-run-log.md), [F28](F28-run-log.md) |
| 12-15 | `CFG_VOUT_MAX_MV` 15.4 → 15.5 → 15.2 V; OVP trip prints window, envelope, code | output sags above 15.25 V at 2.9 A | S10 10.6 | `vout 15.3` refused, 15.2 V holds [V] |
| 12-15 | VSET shaping in MID/HIGH; short guard, OVP and self-test with a charged DUT cap | S10.7, S11 findings | S10, S11 | both cores build, host tests PASS, not flashed (unit disconnected). [Report](../../firmware/main-h417/reports/S10-S11-firmware-fixes-report.md) |

## Tool and hook changes

| Date | Tool | What |
|---|---|---|
| 12-13 ~01:21 | `tools/serlive.py`, hook `SMU/tools/hw_run_guard.py` | live serial log; refuses end-only captures over 30 s |
| 12-13 ~01:46 | `tools/h417_rescue.sh`, `wch_erase_rst.ps1`, hook `h417_lockout_hint.py` | lock-out rescue |
| 12-13 ~02:03 | `tools/wch_rst.ps1`, `tools/flash_run.sh` | reset pulse; flash and read first lines |
| 12-13 ~02:26 | `tools/margin_sweep.sh`, `tools/reset_torture.sh` | clock margin, reset tests |
| 12-13 ~02:40 | `tools/fw_rules.py`, hook `fw_rules_hook.py` | main rule gate |
| 12-13 ~17:26 | `tools/scope_meas.py`, hook `scope_guard.py` | scope auto-scales on every capture; hand scaling refused |
| 12-14 ~02:4x | hook `flash_guard.py` | flash only the current build from `D:/pio-build` |
| 12-14 | `stream_guard.py` (global) | refuses scripts piped into tail/head/sort |
| 12-14 04:10 | `sercmd.py` and the bench scripts return at the `> ` prompt (or the async line after it, e.g. `adc`), 1.5-2 s cap; waits over 0.3 s kept as settle times | faster tests | board command 2-5 ms instead of 120-300 ms; 32/32 `adc 1` parsed [V] |
