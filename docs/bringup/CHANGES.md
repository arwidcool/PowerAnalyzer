# PowerAnalyzer bring-up: board and firmware changes

Every change made during bring-up, oldest first. Rebuilt 2026-12-14 from the run logs and the session transcript.
Times local (UTC+2); `~` = time taken from the transcript, within a few minutes. `[V]` measured, `[I]` inferred, `[M]` model.
Results: [RESULTS.md](RESULTS.md).

## Firmware on the board

| | Build | What |
|---|---|---|
| **On the board, known-good** | 2026-12-14 04:01 | console 921600 baud on top of the 03:03 build. BOOT PASS 17/17, both cores verified [V] |
| Previous (`flash_run.sh prev`) | 2026-12-14 03:03 | chatter holds at both boundaries + fast release, console 115200 baud |

Flash only with `bash tools/flash_run.sh build|prev|known-good`; images in `D:/pio-build` (flash_guard hook).

## Board changes

| Date | Change (net, value, function) | Why | Found by | Result after |
|---|---|---|---|---|
| 12-13 ~05:54 | 91 µF electrolytic tried on `VPRE` | VPRE sawtooth (4.3) | S4.3 | no fix, still 132 Hz 4.75-6.3 V; removed ~06:04 [V] |
| 12-13 ~17:12 | Charge-pump FET on `CHRG_PWM` (Q19): 2N7002 → AO3400A | model: 2N7002 threshold up to 2.5 V gives a weak pump | S4 model | high range 45 → 20 mV pp; auto and low still oscillate [V]. `CHR_PMP_VCC` not measured before or after |
| 12-13 ~17:23 | CV integrator cap (C39) 100 pF → 1 nF; 3.3 nF C0G stacked on the VSENSE-to-`OUT+_BUF` resistor (R45) | CV loop limit cycle with the range shunts in the loop | S4.3 root cause, model fix | flat at 1 V and 5 V all ranges; still 0.4-0.74 V pp at 10-15 V in low/auto [V] |
| 12-13 ~21:38 | 91 µF 0.35 Ω electrolytic + 2 × 22 µF ceramic stacked on the `VPRE` caps (C36/C37, 10 µF 25 V 1206) | leftover oscillation at 10-15 V | S4 fix-b | 12-27 mV pp all ranges 1-15 V, no cycle [V] |
| 12-13 ? | "1 resistor change" (owner's words) | | | NOT IDENTIFIED: the evidence does not say which resistor |
| 12-13 ~22:25 | MCU replaced (killed by accident), latest build reflashed | | | ripple and DC re-measured, same as before [V] |
| 12-14 ~02:09 | HIGH_CMP filter cap (C101) 47 → 100 nF | low/mid chatter; model predicted 94 nF cures it | S8.1 | edges 3012 → 846, cycle 9-12 ms; not cured [V] |

Planned in the model, not fitted [M]: R42 1 k, C43 220 pF, R61 82 k (owner asked "will 82K work"; model yes), C99 10 nF,
C101 → 1 nF, 3.3 nF on R50. Hysteresis change (1.18 M → 270 k, 10 k on 590 Ω, low/mid 470 k) simulated, not adopted.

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
| 12-14 04:01 | console USART7 115200 → 921600 baud (`CFG_DEBUG_BAUD`, BRR 108, ~+0.5 % error); `sercmd`, `serlive`, `s1_vset_sweep` read `SMU_BAUD`, default 921600 | faster bench tests: 3 commands round trip 0.28 s | | both cores verified, BOOT PASS 17/17 [V]. **Known-good**; prev = 03:03 build |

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
