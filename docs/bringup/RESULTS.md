# PowerAnalyzer bring-up: master results

One record of every bring-up result, S0 to S8. Rebuilt 2026-12-14 from the run logs, the bench scripts' console
output and the session transcript. Plan: `../TEST-PLAN.md`. Board and firmware changes: [CHANGES.md](CHANGES.md).
Captures and graphs: [FIGURES.md](FIGURES.md). How this was rebuilt and what stays unsure: [REBUILD-REPORT.md](REBUILD-REPORT.md).

- `[V]` measured, `[I]` inferred, `[M]` model.
- Times are local (UTC+2). Board = main board V1.0, uncalibrated unless stated.
- **LATEST** marks the reading that stands. A superseded row names what replaced it.
- Circuits are named by net. A designator appears only in brackets beside its net; designators get renumbered.
- Update this file the same turn a test runs.

## Stage status

| Stage | What | Status | Run log | Open |
|---|---|---|---|---|
| S0 | MCU bring-up: clock, cores, flash, rescue | Done 12-13 | [below](#s0-mcu-bring-up-2026-12-12-to-12-13) | 2 h soak, hot/cold; main firmware 400/200 from 12-15 (owner), boots (F28) |
| S1 | Reference, VSET DAC, ISET DAC | Done 12-13 | [S1-run-log.md](S1-run-log.md) | |
| S2 | Output buck (VPRE) | Done 12-13 | [S2-run-log.md](S2-run-log.md) | |
| S3 | LDO on at zero | Done 12-13 | [S3-run-log.md](S3-run-log.md) | |
| S4 | CV, no load | Done 12-13 | [S4-run-log.md](S4-run-log.md), [fix report](S4-cv-range-fix-report.md) | 4.6 minimum output 70 mV (parked) |
| S5 | Sense, ADS1115, self-test, OVP, fault log | Done 12-13 | [S5-run-log.md](S5-run-log.md) | |
| S6 | Relay K1 and current measurement | Done 12-14 | [S6-run-log.md](S6-run-log.md) | 6.4a -2.6 % |
| S7 | Charge pump and range FETs | Done 12-14 | [S7-run-log.md](S7-run-log.md) | 7.8 -3.9 %; pump 8.46 V above VLDO at 15 V (accepted) |
| S8 | Hardware auto-range | Done 12-14 | [S8-run-log.md](S8-run-log.md) | software range 12-16: LOW/MID 0 of 4800 over 15 us, worst 12.86; MID to HIGH worst 5.11 us on the KP184 ([26.58](HW26-run-log.md)); near 40 mA the KP184 bounces, not the range (26.61); fast edge 12.5 us at most in the model, accepted by the owner 12-16 |
| S9 | CC limit | Done 12-14 | [S9-run-log.md](S9-run-log.md) | 12-23: CC repaired, 25 points within 0.59 mA (26.481), trips on an overload fixed, 0 of 9 (26.500), 20 points again within 1.47 mA (26.499); 9.2 1 A, 9.3 2.9 A, 9.4 handover, 9.5 range edge PASS; 9.6 FAIL thermal at 3 V / 3 A (96 °C in 40 s, no heatsink); with heatsink PASS, 83 °C settled at 5.3 W; 0 V / 3 A needs an LDO power limit (F22, 5 W): done, PASS [V] 12-17, 1.3 A at 0.93 V and 1.9 A at 2.1 V, 3 A from 3.5 V (HW26 26.104) (KP CR mode fights the CC loop: use CC/CV modes); 9.1 CC offset +2.3-2.9 mA at low limits (S14); supply drop logs no fault; low limits not held in a hard short (foldback ~67 mA) |
| F27 | V5F main core firmware, first flash | 12-14, in progress: SPI2 stall after flash fixed (display DMA on DMA2, SPI2 restart), 2 flashes PASS, CV 1/5/10 V PASS on the Keithley; ramp follows the current limit, no trip at 20 mA; current limit holds at 100 / 50 / 20 mA with the KP in CV (20 mA is ~22.3 mA real, S9 offset) | [F27-run-log.md](F27-run-log.md) | no panel yet (TE, screen, shot wait); fonts with card not run |
| F28 | Merged S11-S18 firmware, first flash, 400/200 | 12-15 00:00: memory pass locked the V5F up (cache CSRs 0xBC2 / 0xBD0 do not exist, illegal instruction); fixed. BOOT PASS 23 rungs at 400/200, console, `acq` 800 kSPS no gaps or slips; stream read fixed (read after conversion, 50 MHz HSRXEN): IN4 23.94 V, no zero samples across DAC writes; read-only checks PASS; K1 now needs the charge pump up (hazard 1); stream current vs Keithley in series follows low, mid and high: high gain +1.0 %, zero -22 mA; mid +0.9 mA at 15 mA; low +79 uA at 10 V (uncalibrated, S14) | [F28-run-log.md](F28-run-log.md) | HSE lost once after a software reboot (1 of 17, cause unknown, runtime watch + fault 52 added); LCD at 200 MHz waits for the panel |
| S10 | | 10.1 PASS [V] 12-15 (owner): 2.9 A step at 15 V and 10 V, DC drop 30 mV (~10 mOhm past sense), no dip above probe noise, no fault; 10.2 PASS [V] 12-15 (owner): 2.86 A step at 5 V, ~50 mV step, no sharp dip, 29 mV settled; 10.3 PASS [V] 12-15 (owner): short at the lead ends holds 3 A then folds back after ~4 ms (guard off), guard trips in 1 ms when on; 10.4 PASS [V]: recovers to 5.015 V, no fault; `S10-run-log.md`. 10.3 foldback current: covered by S9 9.1 (66.9-67.8 mA, Keithley as the short, limits 1-100 mA; 3 A limit not read); 10.6 [V] 12-15 at the new 15.5 V max: 15.502 V no load, 15.123 V at 2.89 A (>= 15.000 V) but sags 380 mV vs 30 mV at 15 V, sense trim did not act (sag accepted and closed, owner 12-15); max setpoint set to 15.2 V (holds at 3 A, 24 V in; 21 V in deferred to the USB-PD (S15) bench, owner 12-15); 10.7a [V] 12-15: 50 mV setpoint step at 5 V no load rises first-order, tau about 2-3 ms, no overshoot or ringing (bandwidth about 50-80 Hz [I]); 10.7b DC coupled, sense off at 0.3 V: same, real, in the analog loop; 10.7c cause found in sim [I]: 3.3 nF on R45, 1 M x 3.3 nF = 3.3 ms (model t63 2.97 ms); fix = firmware VSET shaping in MID/HIGH (10.7d), written and built 12-15, not flashed, bench check open; 10.8 ripple x1 rerun [V] 12-15 (10.8e-g): at the room/probe floor at 1-15.2 V x 0-2.9 A, under 6 mV pp and 0.8 mV rms at 2 us/div (floor 4-8 mV pp, 0.7 mV rms), 5 ms/div 12-15 mV pp, 3.2-3.3 mV rms of which the KP connection adds ~1.6 mV rms; averaged: no buck ripple visible; earlier 10.8a-d INVALID (probe x10, scope x1): below the scope floor at 1-15.2 V x 0-2.9 A (< 1 mV pp, < 0.1 mV rms, 20 MHz, x1 spring tip on 10 uF), no fault (`S10-ripple-plan.md`); 50 R coax run skipped (owner 12-15); 5 ms/div (to 20 Hz): 1.1-1.4 mV pp, 0.34-0.36 mV rms at 1-15.2 V, 0 and 2.9 A, the scope floor (10.8d) | | |
| S11 | Output discharge | 12-15 bench: 11.1-11.7 PASS [V]: tau 87-92 ms (plan 94 +-20 %), stop at 1.0 s below 0.5 V, auto discharge on `en cos 0` and after an OVP trip, interlocks refuse; 11.4 time-out at 10.0 s with fault 40 (Riden 5 V on the posts) | [S11-run-log.md](S11-run-log.md) | three firmware findings (short guard on a big DUT cap, OVP on `vout 0` into a charged cap, self-test with charged posts): fixes written and built 12-15, not flashed, bench check open (11.8) |
| S12 | Fast sampling | Done 12-16. 12-15 bench: 12.1-12.3, 12.5, 12.5c, 12.7 PASS [V], 799999 frames/s, gaps 0 (F28 28.28); ranges vs Keithley 28.20, 28.22; LOW noise accepted by the owner 12-16 | [F28-run-log.md](F28-run-log.md) | clock jitter (12.4, scope on `ADC_CONVERSION`) not measured, only if a reading looks wrong |
| S13 | Remote sense and rails | 13.1, 13.2 PASS [V] after the fix (28.31, 28.34) | [F28-run-log.md](F28-run-log.md) | 13.3-13.5 sense leads at 1 A |
| S14 | Calibration | EEPROM and store steps 1, 2, 4-7, 9-11 PASS [V] (28.30); zero-load table, 43 points x 3 ranges, retaken 12-17 (`HW26-data/zero2-1.txt`) | [F28-run-log.md](F28-run-log.md) | **voltage 12-17**: one nudge after settling, then kept; 27 of 29 set voltages within 0 to +0.5 mV after a power cycle ([26.73 to 26.78](HW26-run-log.md)). Open: 15.2 V up to +0.64 mV, 10 to 12 V limited by the Keithley's range change, the nudge with a load and in current limit (with the current hookup). **LOW current 12-17**: was 2.4 % low, now 13 of 14 points within 0.56 uA, 17 to 366 uA ([26.79 to 26.84](HW26-run-log.md)). Open: zero creep, -0.95 uA after a big step down. **Zero jump between starts fixed 12-17** (pump lost its lock to the samples, 26.107, 26.108). **Auto-zero at start 12-17**: all ranges in 1.3 s, idle within 6 nA, LDO on within 0.1 uA (26.113, 26.116). Open: HIGH 2.7 mA low at 150 mA, 15 V (26.115). **Current 12-17**: BAT54 of job 4 corrected, current limit works again. MID, HIGH and limit calibrated and saved: MID within 0.03 mA, HIGH within 1.7 mA, limit within 1.1 mA ([26.90 to 26.97](HW26-run-log.md)). Hard load switch-on holds at 50 mA and over since the guard waits 5 ms (26.99). Open: under about 55 mA a near short gives 69 mA and the guard switches off, HW-22 and 23 (26.101); 10 to 5 V snap at 0.7 A and over swings (26.102); HIGH below 4.5 V not measured; step 8 |
| S15 | USB-PD 21 V | rails read on 24 V in (28.31) | [F28-run-log.md](F28-run-log.md) | 15.1 DMM on 24 V, all PD steps |
| S16-S19 | USB 3.0, panel link, logic port, Ethernet and SD clips | Ethernet 12-17: DHCP, SCPI, VISA *IDN?, 60 s stream at 800 kSPS with 0 lost after the first second, live page, output by SCPI [V]. SD card reads 14.9 MB/s at 50 MHz, 9.2 needed [V] ([26.110, 26.111](HW26-run-log.md)). The rest not started on the bench | `S19-data/` | Ethernet: cable pull. SD clips with the LCD, SD write speed, USB 3.0, panel, logic port |
| FP | Front panel (V203) alone on power | 12-23 10:34: panel functions by test keys on the unit PASS for what was tried; 22:48: graph, statistics and log keys and the set voltage after a sweep PASS (FP.52). 23:38: settings kept over a restart, PASS, put back and confirmed 12-24 01:40 (FP.53). Open: a real trigger edge, backlight by eye (FP.50, FP.52). 12-22 07:47: screens on the device PASS with the output off (FP.41); set voltage shown wrong at 0 V, fixed, PC and panel agree both ways, PASS (FP.42); panel changes show in the PC app within 0.4 s (FP.43). Open: panel crystal lost once (FP.39). 12-22: intro from the SD card with the jingle at 30.1 fps, 0 late, 0 torn, PASS (FP.35) [V]; SD write fault found, first fix (FP.36) not enough, card damaged again 12-22 11:35 (26.351), new driver flashed 13:02, two uploads of 20 files with 0 bytes different, PASS (26.353); junk on the display seen by the owner, cause OPEN (FP.44); current shown as 0.00 to 999.99 uA, then mA with 3 decimals, PASS on the PC, not flashed (FP.45); the earlier damage was repaired and that one upload compared right (FP.36) [V]. 12-22: all review findings fixed in code, PC tests pass (FP.26); on the new panel: boot, link and display controller PASS; backlight on by itself PASS (FP.28); open: key test, waits for the silicone keypad (tweezers bounced the POWER contact, FP.27). 12-21: POWER LED lost its first bit to a stale DMA request (FP.23), fixed in firmware, pin readback 24 bits in the right slots, owner sees blue [V]; all 7 POWER LED states PASS by eye (FP.24). 12-21: link clean both ways after the cable fix and an H417 parser fix (FP.20): 60 s, 0 bad frames each way, panel STATUS read [V]. 12-21: on the wire (FP.19): panel switches the H417 on [V]. 12-21: both programmers can stay plugged in, each picked by serial (FP.18) [V]. 12-21: H417 side of link v2 and the update relay on the board 02:04 (FP.16, FP.17): works without a panel, one save bug fixed; real wire not run (panel not cabled). FP.2 PASS 12-20: CH32V203C8T6 (ID 0x20310500, 64 KB). FP.3a/b PASS 12-20. 12-20 17:40: all modules but the update loader on the board, BOOT PASS 13 of 13 rungs at 100 MHz; key scan 540/s, LED frames 30.0/s, buzzer exact 500 Hz-8 kHz, RTC and watchdog reset proven, link proven by console inject. 12-20 18:50: update loader on the board, updates over the console proven (8.0 s for 33 KB, cut update safe, wrong CRC refused, link UPDATE frame). Open: H417 sender and the 1 Mbaud link path; owner tests (keys, LEDs seen, POWER key, jingle pick), real H417 link, NTC part (reads 73 k), fan 12-20 23:25: 24 V in; LED frames ended after 1 us (stale DMA TC flag), fixed, now 722 us and all 26 POWER LED bytes [V]; owner: all LEDs lit with the test pattern, PASS. Themes and effects on the board (12, default brand orange), render 121-165 us a frame. NTC reads open with +5V up: no NTC on H2 [I]. 12-21: link v2 panel side (theme, brightness, buzzer, sound, fan, STATUS) PASS by console inject (FP.15b), and seen and heard with 24 V in (owner, FP.15c); jingle 5 rejected, pick open; H417 side open (`firmware/main-h417/PANEL-H417-BRIEF.md`). | [FP-run-log.md](FP-run-log.md) | FP.1-FP.14; fan and NTC later (owner 12-19) |

## S0 MCU bring-up, 2026-12-12 to 12-13

No separate run log. Data: `S0-data/`.

| Step | Setup | Measured | Expected | Verdict | Date | Status |
|---|---|---|---|---|---|---|
| UART | `test_min`, COM17 | clean text at 115200 | readable | PASS [V] | 12-13 00:09 | LATEST |
| HSE | `test_min` | 25 MHz crystal starts in 2 ms | starts | PASS [V] | 12-13 00:09 | LATEST |
| Boot clock | `test_min`, no SystemInit | 70 MHz (boot ROM clock) | 25 MHz (wrong label) | label fixed [V] | 12-13 00:09 | LATEST |
| Pins safe | `test_min` | 30 control nets at safe levels. `PG_LMR` reads 1 with the buck unpowered (10 k pull-up), `PSU_OK` 0 below ~15 V in | all safe | PASS, two expectations corrected [V] | 12-13 00:09-00:37 | LATEST |
| Dual-core boot | main firmware | banner printed twice, interleaved: both cores ran the V3F image | one banner | FAIL, fixed in linker map [V] | 12-13 00:40 | superseded by next row |
| Dual-core boot | linker map fixed, C++ constructors called | BOOT PASS, V5F 400 MHz, V3F 100 MHz | PASS | PASS [V] | 12-13 01:24 | LATEST |
| Clock steps | `test_clock`, rated core voltage | 0 errors at V5F/V3F 300/150, 312.5/156, 325/162.5, 350/175, 375/187.5, 400/200 MHz | 0 errors | PASS [V] | 12-13 01:14 | LATEST |
| Soak lock-up | soak image | LOCK-UP reset loop, debugger locked out; rail `+1.23V` clean on the scope | runs | FAIL, cause: V5F tight poll on shared SRAM starved V3F [V] | 12-13 01:21-02:03 | superseded by next row |
| Soak 10 min | 400/200 MHz, both cores loaded | 0 errors: V3F 33,758 passes, V5F 124,119, DMA 101,275 copies, 30.0 M timer interrupts, 777,082 blocks V5F to V3F | 0 errors | PASS [V] | 12-13 02:16 | LATEST |
| Margin | soak at 425/212, 450/225, 500/250 MHz | 0 errors (45 s, 30 s, 30 s); pass counts scale 1.063 / 1.126 / 1.251 | 0 errors | PASS [V] | 12-13 02:26 | LATEST |
| Reset torture | 20 reset-pin resets at 400/200 | 20 / 20 reach full load | 20 / 20 | PASS [V] | 12-13 02:26 | LATEST |
| Lock-out rescue | `tools/h417_rescue.sh` (erase through reset pin, flash known-good) | board back in 18 s, BOOT PASS | recovers | PASS [V] | 12-13 01:46 | LATEST |
| 2 h soak, hot/cold | | not run | | OPEN | | |

- Main firmware clock: 400/200 MHz by default from 12-15 (owner decision, for 30 fps on the display). 400/200 is past the 160 MHz V3F rating at rated core voltage; proven only by the 10 min soak above. Fallback 400/100: `tools/flash_run.sh build100`.
- Main-rule gate (no blocking, no bit-banging) and DMA console in place before S1; BOOT 7/7 [V], 12-13 02:40.

## S1 reference and DACs (detail: S1-run-log.md)

| Step | Setup | Measured | Expected | Verdict | Date | Status |
|---|---|---|---|---|---|---|
| 1.1 | `+2.5_VREF` | 2.49950 V | 2.5000 V ±1.25 mV | PASS [V] | 12-13 | LATEST |
| 1.1b | `+2.5_VREF` read by the ADS1115 (S5) | 2.498375 V | 2.5 V | consistent [V] | 12-13 23:11 | LATEST (cross-check) |
| 1.2 | `INA_REF`, COM far away | 51.107 mV | 50.07 mV ±0.3 | ground drop [V] | 12-13 | superseded by 1.2a/1.2b |
| 1.2a | `INA_REF` divider tap | 50.06 mV | 50.07 mV | PASS [V] | 12-13 | LATEST |
| 1.2b | `INA_REF`, local ground | 50.4 mV | 50.07 mV | PASS, +0.33 mV buffer offset [V] | 12-13 | LATEST |
| 1.2c | `INA_REF`, scope | ~1 mV peaks at 140 MHz | stable | PASS, pickup [V] | 12-13 | LATEST |
| 1.3 | `VSET`, `vset raw 0` | 2.2 mV | 0-12 mV | PASS [V] | 12-13 | LATEST |
| 1.4 | `VSET`, code 32768 | 1.252 V | 1.24975 V ±12.5 mV | PASS [V] | 12-13 | LATEST |
| 1.5 | `VSET`, code 63067 | 2.407 V | 2.4054 V ±13 mV | PASS [V] | 12-13 | LATEST |
| 1.6 | `VSET`, code 65535 | 2.501 V | 2.4995 V ±12.5 mV | PASS [V] | 12-13 | LATEST |
| 1.7 | `VSET` linearity, 4 points | offset +2 mV, gain error < 0.03 % | monotonic | PASS [V]. Rigol sweep script abandoned (owner: no long sweeps) | 12-13 | LATEST |
| 1.8 | `ISET`, code 173 | 111.25 mV | 105.57 mV | +5.7 mV offset [V] | 12-13 | LATEST |
| 1.9a | `ISET`, code 0 | 5.5 mV | 0 | PASS, offset +5.5 mV, gain +0.17 % [V] | 12-13 | LATEST |
| 1.9b | `ISET`, code 4095 | 2.495 V | 2.4989 V ±1 % | PASS, gain -0.37 % [V]; CC full scale ~3.3 A [I] | 12-13 | LATEST |
| 1.9c | `CC_REF`, code 4095, `EN_COS` floating | 0.492 V | ~1.0 V | FAIL: `EN_COS` floated at 0.436 V [V] | 12-13 03:13 | superseded by 1.9e |
| 1.9d | `EN_COS` after fix | 1.6 mV | ~0 V | PASS [V] | 12-13 03:18 | LATEST |
| 1.9e | `CC_REF`, code 4095 | 1.126 V | 0.9-1.4 V | PASS [V] | 12-13 03:18 | LATEST |

## S2 output buck, VPRE (detail: S2-run-log.md)

| Step | Setup | Measured | Expected | Verdict | Date | Status |
|---|---|---|---|---|---|---|
| 2.0 | `PG_LMR` after `en lmr 1` | high after 9 ms | high | PASS [V] | 12-13 | LATEST |
| 2.1 | `VPRE`, LDO off | 4.809 V | 4.75-4.85 V | PASS [V] | 12-13 | LATEST |
| 2.2 | `PG_LMR` | 3.3 V | high | PASS [V] | 12-13 | LATEST |
| 2.3 | buck switch node | 1.01 MHz | 0.99-1.21 MHz | PASS, low edge (-8 %), RT 13 k [V] | 12-13 | LATEST |
| 2.3b | buck switch node, scope (S4) | 1.008 MHz continuous | | consistent [V] | 12-13 05:56 | LATEST (cross-check) |
| 2.4 | 24 V input current, buck on | +25 to 38 mA | few mA | NOTED: forced PWM cost [V] | 12-13 | LATEST |
| 2.4a | `VLDO`, LDO off | 75 mV | ~0 | PASS, min-load sink [V] | 12-13 | LATEST |
| 2.5 | enable cycles x10 | PG up 9-10 ms every time | clean | PASS 10/10 [V] | 12-13 | LATEST |

## S3 LDO on at zero (detail: S3-run-log.md)

| Step | Setup | Measured | Expected | Verdict | Date | Status |
|---|---|---|---|---|---|---|
| 3.0 | interlocks | refused: buck off, ISET unset, VSET not 0 | refuse | PASS [V] | 12-13 | LATEST |
| 3.2 | `VLDO`, meter | 75 mV | < 60 mV [I], no jump | NOTE [V] | 12-13 | superseded by 3.2b |
| 3.2b | `VLDO`, scope single trigger 150 mV | 73.1 mV off, 73.2 mV on, 85 mV peak, no trigger | no spike | PASS [V] | 12-13 | LATEST |
| 3.3 | CV control node (C39 junction) | 4.662 V | 4.4-4.8 V | PASS [V] | 12-13 | LATEST |
| 3.4 | foldback node (C45) | 0.639 V | 0.6-0.8 V | PASS [V] | 12-13 | LATEST |
| 3.5 | `CC_REF` | 78 mV | 50-100 mV | PASS [V] | 12-13 | LATEST |
| 3.6 | foldback node, `en cos 0`/`1` | 0.170 V / 0.638 V | resets, re-trips | PASS [V] | 12-13 | LATEST |

## S4 CV, no load, K1 open (detail: S4-run-log.md)

| Step | Setup | Measured | Expected | Verdict | Date | Status |
|---|---|---|---|---|---|---|
| 4.1 | `vout 1`, meter on OUT+ | 1.065 V | 1.000 V ±0.15 | PASS [V] | 12-13 ~04:00 | superseded by 4.4 (Keithley) |
| 4.2a | `vout 5`, first try | 67 mV | 5 V | firmware PG rule turned the LDO off [V] | 12-13 | superseded by 4.2 |
| 4.2 | `vout 5`, meter | 5.138 V | 5.000 V ±0.15 | PASS [V] | 12-13 | superseded by 4.4 (Keithley) |
| 4.3 | `VPRE`, scope, `vout 5`, range FETs off | sawtooth 5.15-6.45 V at 124-127 Hz | ~5.4 V steady | FAIL [V] | 12-13 04:22 | superseded by 4.3k |
| 4.3 | `VPRE`, meter | 5.65 V, then 5.4 V | | readings during the cycle [V] | 12-13 | superseded |
| 4.3a | buck switch node | ~210 µs bursts at 1.05 MHz every ~8 ms | continuous | buck stops between bursts [V] | 12-13 04:28 | historic |
| 4.3b | `FB_LM` | ~0.79 V in burst, then 1.056 V | 0.8 V | overvoltage stop [V] | 12-13 04:31 | historic |
| 4.3c | 91 µF electrolytic on `VPRE` | still 132 Hz, 4.75-6.3 V; buck switches 1.008 MHz throughout | steady | no fix, removed [V] | 12-13 05:54 | historic |
| 4.3d | `VLDO`, ISET 200 mA | 4.0-5.94 V, 125 Hz | steady | same, not the CC limit [V] | 12-13 06:07 | historic |
| 4.3e | foldback node (C45) at 1 V and 5 V | flat ~0 V | | foldback ruled out [V] | 12-13 06:09 | historic |
| 4.3f | `VLDO` at 1 V / 5 V, range FETs off | 0.42-1.65 V at 150 Hz / 4.0-5.93 V at 125 Hz | steady | **root cause: VLDO itself cycles** [V] | 12-13 06:11 | historic |
| 4.3g | `COS_ADJ` at 5 V | 1.55-1.62 V, dips to ~1.2 V | | holds the LDO off ~8 ms per cycle [V] | 12-13 06:12 | historic |
| 4.3h | `CV_OUT` (U15.1) | at 4.97 V rail, dips to 4.3 V at 1 V out, to 3.5 V at 5 V out (150 Hz) | | loop saturated [V] | 12-13 06:15 | historic |
| 4.3i | pump on, `range high` | 1 V: 0.996 V, 35 mV pp. 5 V: 4.960 V, 45-46 mV pp | flat | **proof: range shunts × 47 µF in the CV loop** [V] | 12-13 06:21-06:24 | superseded by later ripple rows |
| 4.3j | pump on, `range low` / `range auto`, 5 V | low 3.96-5.95 V (also logged 3.97-5.1 V, 130 Hz); auto 4.75-5.5 V at 200-203 Hz | flat | FAIL [V] | 12-13 06:25 | superseded by fix rows |
| fix-a | pump FET (Q19) AO3400A, 5 V | high 4.972 V, 20 mV pp. Auto 4.78-5.76 V at 201 Hz. Low 3.97-5.93 V at 128 Hz | flat | high cleaner, no fix [V] | 12-13 17:15 | superseded by fix-b |
| fix-b | + 1 nF CV integrator (C39) + 3.3 nF C0G on the VSENSE resistor (R45), 5 V | high 4.956 V 27 mV pp; auto 4.970 V 34 mV pp; low 4.970 V 34 mV pp, flat | flat | PASS at 5 V [V] | 12-13 17:23 | superseded by fix-c |
| fix-b | same, 1 V | high/auto/low 28 / 32 / 31 mV pp, flat | flat | PASS [V] | 12-13 17:24 | superseded by fix-c |
| fix-b | same, 10 V | high 111-114 mV pp (1 kHz); auto 0.40-0.457 V pp at 117-145 Hz; low 0.44 V pp at ~66-206 Hz | flat | FAIL [V] | 12-13 17:24 | superseded by fix-c |
| fix-b | same, 15 V | high 171 mV pp; auto 0.74 V pp at 87 Hz; low 0.45 V pp | flat | FAIL [V] | 12-13 17:25 | superseded by fix-c |
| fix-b | same, 5 V, 10 mV/div | low 22-26 mV pp at 250 kHz (pump); high 31, auto 36, low 26 mV pp | | PASS [V] | 12-13 17:31-17:34 | superseded by fix-c |
| fix-c | + 91 µF 0.35 Ω electrolytic + 2 × 22 µF ceramic on `VPRE`, 10 V | high 19, auto 29, low 29 mV pp | flat | PASS [V] | 12-13 21:38 | superseded by ripple sweep |
| fix-c | same, 15 V, AC 1x | high 11, auto 26, low 26 mV pp at 250 kHz | flat | PASS [V] | 12-13 21:45 | superseded by ripple sweep |
| ripple AC | AC 1x, mV pp high/auto/low | 1 V 13/17/18; 5 V 13/20/21; 10 V 12/21/21; 15 V 12/27/27 | no cycle | PASS [V] | 12-13 21:46 | superseded by MCU-swap rescope |
| step | low and auto, 10 → 9 V and 15 → 13.5 V | no cycling; 20-26 mV pp after 1 s | settles | PASS [V] | 12-13 21:47 | LATEST |
| ripple DC | DC 10x, mV pp high/auto/low, avg | 1 V 16/21/21 at 1.005 V; 5 V 16/25/24 at 4.980-4.994 V; 10 V 17/28/28 at 9.976-9.992 V; 15 V ~138/141/136 (scope floor) at 14.921-14.941 V | | PASS [V] | 12-13 21:50 | superseded by next row |
| ripple DC | same, after MCU replaced | 1 V 19/24/24 at 1.0046/1.0042/1.0042 V; 5 V 17/26/26 at 4.9827/4.9973/4.9973 V; 10 V 19/30/29 at 9.9834/10.0000/9.9998 V; 15 V 141/149/146 (scope floor) at 14.937/14.956/14.956 V | | PASS [V] | 12-13 22:28 | LATEST |
| 15.4 V | `vout 15.4`, scope DC avg | 15.324 / 15.344 / 15.344 V (high/auto/low) | 15.4 V | PASS [V], AC ripple not read (would not fit) | 12-13 21:54 | LATEST |
| 15.4 V | `vset raw 64950` | 15.373 / 15.391 / 15.393 V | | [V] | 12-13 21:55 | LATEST |
| 4.3k | `VLDO` − `VPRE`, Keithley, 0-15 V in 0.5 V | 0-4 V: -4.73 to -0.79 V (VPRE floor ~4.80 V). 4.5-15 V: -0.3976 to -0.3994 V | -0.4 V | PASS [V] | 12-13 22:40 | LATEST |
| 4.4 | `VLDO`, Keithley, high range, 0-15 V | fit 1-15 V: gain 0.999686, offset +15.38 mV, max residual 4.91 mV. Bows to ~+15 mV mid-range, +6 mV at 15 V | ≤ 5 mV | PASS, just [V] | 12-13 22:36 | LATEST |
| 4.5 | `vset raw 65535` | 15.5935 V | 15.31-15.71 V | PASS [V] | 12-13 22:36 | LATEST |
| 4.6 | `vout 0` | 70.09 mV (sweep start 70.57 mV) | ≤ 30 mV | FAIL, parked by owner [V] | 12-13 22:36 | LATEST |
| 4.7 | `VPRE` ripple at 15 V, AC 1x | 7.7 mV pp at 1 µs/div (4 mV triangle ~1.1 MHz); 12.7 mV pp at 2 ms/div | small | PASS [V] | 12-13 22:42 | LATEST |
| scope | Keithley vs scope DC at 15 V | 15.006 V vs 14.94 V: scope DC ~60 mV low | | use Keithley for DC [V] | 12-13 22:36 | LATEST |

- Inductor squeal heard at 10 V and 15 V after fix-b; gone with fix-c [I] (not reported again).
- Model fix (overnight 12-13): stable all ranges 1-15 V, DUT 0-1000 µF [M]. See [fix report](S4-cv-range-fix-report.md).

## S5 sense, ADS1115, self-test, OVP (detail: S5-run-log.md)

| Step | Setup | Measured | Expected | Verdict | Date | Status |
|---|---|---|---|---|---|---|
| boot | S5 build | 14 rungs pass; I2C 396 kHz | PASS | PASS [V] | 12-13 23:10 | superseded by later builds (17 rungs) |
| 5.0 | `PSU_VMON` | 23.9 V vs KORAD 24.0 V | | PASS [V] | 12-13 23:10 | LATEST |
| 5.0b | output off | OUT+ tap 79 mV vs `LDO_VOLT` 77 mV; taps 0.62 % apart | | [V] | 12-13 23:10 | LATEST |
| 5.1 | 5 V high range, K1 open: `SENSE+` vs OUT+ | 5.010 vs 5.011 V | equal | PASS [V] | 12-13 23:11 | LATEST |
| 5.2 | divider taps | 0.6263 / 0.6264 V, 0.029 % apart (0.079 % photo-MOS open) | close | PASS [V] | 12-13 23:11 | LATEST |
| 5.3 | `LDO_VOLT` | 0.7722 V (OUT+ 5.015 V) | | PASS [V] | 12-13 23:12 | LATEST |
| 5.4 | `selftest` | PASS, 1 mV apart | ≤ 25 mV | PASS [V] | 12-13 23:12 | LATEST |
| 5.6 | `ovp 6` then `vout 7` | trip | trip | PASS [V] | 12-13 23:13 | LATEST |
| 5.6b | fault log | not logged: `Fault::begin` never called | logged | FAIL, fixed [V] | 12-13 23:14 | superseded by 5.7 |
| 5.7 | Retain build, OVP trip, `reboot` | `ovp_trip=1`, 1999 mV, at 25 s; kept after reboot (boot 2) | kept | PASS [V] | 12-13 ~23:25 | LATEST |

## S6 relay and current (detail: S6-run-log.md)

| Step | Setup | Measured | Expected | Verdict | Date | Status |
|---|---|---|---|---|---|---|
| 6.0 | `k1 1` with LDO off | refused | refuse | PASS [V] | 12-13 23:38 | LATEST |
| 6.1 | K1 closed at 0 V | OUT+ 0.077 V | ~0 | PASS [V] | 12-13 23:39 | LATEST |
| 6.1b | K1 toggled 10× at 5 V | OUT+ 5.014-5.015 V, clicks heard | clean | PASS [V] | 12-13 23:39 | LATEST |
| 6.2 | posts vs board, 5 V | 5.0144 V vs 5.013 V | | PASS [V] | 12-13 23:4x | LATEST |
| 6.3 | 1.007 MΩ, low range | posts 5.0144 V; `INA_IN_HIGH` step 5.29 ±0.44 µA | 4.980 µA | PASS (+6 %) [V] | 12-13 23:5x | LATEST |
| 6.3b | zero load, K1 closed vs open | `INA_IN_HIGH` 350.6 / 348.9 mV closed, 330.9 mV open; ~71 µA above pedestal | ~0 | calibration item [V] | 12-13 23:49 | LATEST |
| 6.4a | 9.80 kΩ | posts 5.0143 V; `INA_IN_MID` 498.6 ±3.3 µA; `INA_IN_HIGH` clipped 2279 mV | 511.7 µA | -2.6 % [V] | 12-14 00:0x | LATEST |
| 6.4b | 991 Ω | posts 5.0143 V; `INA_IN_MID` 5065.8 ±7.2 µA | 5059.8 µA | PASS (+0.12 %) [V] | 12-14 00:0x | LATEST |
| 6.5 | 991 Ω at 10 V | posts 10.0113 V, OUT+ 10.014 V; `INA_IN_MID` 10092 ±12 µA | 10102 µA | PASS (-0.10 %) [V] | 12-14 00:0x | LATEST |
| 6.6 | `vout 0` from 10 V, then `k1 0` | 10.0106 V → 64 mV at 0.6 s → 0.00 mV after `k1 0` | discharges | PASS [V] | 12-14 00:07 | LATEST |

## S7 charge pump and range FETs (detail: S7-run-log.md)

| Step | Setup | Measured | Expected | Verdict | Date | Status |
|---|---|---|---|---|---|---|
| 7.1 | `CHRG_PWM` | 250.00 kHz, ~15 %, 0-3.29 V | 250 kHz 15 % | PASS [V] | 12-14 00:15 | LATEST |
| 7.2 | `CHR_PMP_VCC`, 5 V | scope 14.35 V (probe ratio corrected); Keithley ~14 V; ~9.0-9.34 V above VLDO | > VLDO + 8.6 V | PASS [V] | 12-14 00:19 | superseded by 7.4 |
| 7.4 | `CHR_PMP_VCC`, Keithley | 0 V: 9.91 V (+9.87). 5 V: 14.43 V (+9.41). 15 V: 23.49 V, VLDO 15.020 V (+8.46-8.47) | ≥ +8.6 V | below at 15 V; owner accepted [V] | 12-14 00:2x | LATEST |
| 7.3 | board `pump vmon` vs Keithley | low range 14.14 V vs 14.43 V (-2 %); high range reads 15.49 V | | PASS [V] | 12-14 00:42 | LATEST |
| 7.3b | board reading, 5 V, high range, ISET 200 mA, K1 closed | 15.475 V (OUT+ +10.46 V); pump off 3.93 V | | [V] | 12-14 00:43 | LATEST |
| 7.5 | gates at 15 V | 2 Ω bypass FET 25.02 V on / 14.95 V off; 200 Ω bypass FET 25.01 V; Vgs ~10.0 V | ~10 V | PASS [V] | 12-14 00:2x | LATEST |
| 7.6 | 991 Ω, 5.06 mA, VLDO − posts | high 0.171-0.18 mV (34-36 mΩ); mid 10.7 mV (2.12 Ω); low 517-518 mV (~102 Ω, body diode of the 200 Ω bypass FET clamps) | | PASS, harmless [V] | 12-14 00:30 | LATEST |
| 7.7 | mid, `INA_IN_MID` | 261.6 mV | 0.250 V | PASS [V] | 12-14 00:3x | LATEST |
| 7.8 | 100.4 kΩ | posts 5.0144 V; `INA_IN_HIGH` step 191.9 mV = 47.98 ±0.48 µA; absolute 527 mV | 49.94 µA | -3.9 % [V] | 12-14 00:3x | LATEST |
| 7.9 | KP184 CR 50 Ω, high range | `INA_IN_LOW` 89.53 mV (expect 90.1); step 38.86 mV = 97.2 mA; KP184 0.096 A; posts 5.0144 → 5.0133 V | 100.3 mA | PASS [V] | 12-14 00:41 | LATEST |
| 7.10 | `pump 0` guard | refused at 95 mA ("max 20"); accepted at ~0 mA, posts 5.014 V | refuse > 20 mA | PASS [V] | 12-14 00:43 | LATEST |

### High-current check, 5 V, high range, KP184 CR (S7 extra, 12-14 00:52-00:56)

| Load | KP184 | Board `INA_IN_LOW` | Posts | Status |
|---|---|---|---|---|
| 20 Ω | 0.248 A | 246.1 mA | 5.0119 V | LATEST |
| 10 Ω | 0.498 A | 498.4 mA | 5.0091 V | LATEST |
| 5 Ω | 0.999 / 0.993 A | 999.1 / 997.3 mA | 5.0037 / 5.0039 V | LATEST (repeat) |
| 3.33 Ω | 1.508 A | 1504.3 mA | 4.9982 V | LATEST |
| 2.5 Ω | 1.979 / 1.977 A | 1981.1 / 1982.9 mA | 4.9930 V | LATEST |
| 2.0 Ω | 2.455 / 2.460 A | 2462.3 / 2466.5 mA | 4.9879 / 4.9876 V | LATEST |
| 1.67 Ω | 2.880 A | 2891.5 mA | 4.9831 V | LATEST |
| 1.6 Ω | 3.065 A | 3070.8 mA | 4.9809 V, VLDO 5.016 V | LATEST |

- VLDO held 5.014-5.016 V; posts sag ~10.6-10.7 mΩ × I (relay and wiring) [V]. First try stopped at 1 A: Riden limit 200 mA [V].

## S8 auto-range

All rows live in [S8-run-log.md](S8-run-log.md) (8.1-8.5, chatter, INA240 bias step). Summary rows:

| Step | Measured | Verdict | Date | Status |
|---|---|---|---|---|
| 8.1 low/mid, 9.07 kΩ, 47 nF filter | first edge 3.221 V; band 3.136-3.283 V; 3012 edges, bursts every 7.5 ms | chatters [V] | 12-14 01:03 | superseded |
| 8.1 with 100 nF filter (C101) | 846 edges, cycle 9-12 ms | not cured [V] | 12-14 02:09 | superseded |
| 8.1 with firmware hold | 46 edges, hold 8×, `INA_IN_MID` 66.0 mV while held | PASS [V] | 12-14 ~02:45 | LATEST |
| 8.1 hold, load step KP184 20 Ω 161 mA | hold released by `MID_CMP`, posts 3.2329 → 3.2284 V | PASS [V] | 12-14 ~02:50 | LATEST |
| 8.2 mid/high at 3.22 V | up 27.5-33 mA, down 32.5-28.5 mA | band [V] | 12-14 | LATEST |
| 8.2 30 mA parked at 5 V, 12 s | ~800 `MID_CMP` edges (~65/s, 285 lost) | chatters [V] | 12-14 | superseded by hold rows |
| hold build 1 (mid/high) | swung low ↔ high; `INA_IN_LOW` read 6.3 mA | FAIL, reverted to low/mid-only (519536 B) [V] | 12-14 | superseded |
| hold, forced mid 5 ms | VLDO 5.014-5.017 V, posts 5.0145 V ±0.3 mV, hold avg 26-27 mA at 30 mA | PASS [V] | 12-14 | superseded by fast release |
| fast release A | high hold, load off: released "IN2 fast" within 1.4 s, posts 5.0150 V | PASS [V] | 12-14 ~03:06 | LATEST |
| fast release B | mid hold, 3.12 → 0.5 V: released "IN1 fast"; KP on shifts band to 3.10-3.12 V, chatter from 3.04 V | PASS [V] | 12-14 ~03:06 | LATEST |
| 8.3 mid/high 1 V, 10 V, 15 V | 24-35 / 25-35 / 25-35 mA (KP184); board noisy 14-25 mA at 1 V | no shift [V] | 12-14 03:19-03:22 | LATEST |
| 8.3 low/mid, pot 39.31 kΩ | up 8.17 V = 0.208 mA; down 7.62 V = 0.194 mA | shift = INA240 bias [V] | 12-14 03:42-03:45 | LATEST |
| 8.4 gate timing | `MID_CMP` falling to 2 Ω bypass gate 0.6 / 1.8 / 4.75 µs (10/50/90 %) | [V] | 12-14 02:34 | LATEST |
| 8.5 output steps, 5 V AC | no load 15.7, 20 mA 16.6, toggle mid/high 15.9, low/mid 18.0 mV pp; mid→high +19.3 mV ~0.2 ms (ends -0.6 mV); others < 5 mV | PASS [V] | 12-14 03:25-03:30 | LATEST |
| 8.5 DC check | scope CH2 4.96 V vs Keithley 5.0145 V | scope DC low [V] | 12-14 03:29 | LATEST |
| probe pickup | OUT+ ~80 mV pp spikes; shorted tip 33-45 mV pp | pickup [V] | 12-14 03:33 | LATEST |

## Cross-stage: switching points

DUT current at the posts. Bands, because the comparators chatter without the firmware hold.

| Boundary | OUT+ | Up | Down | How | Source |
|---|---|---|---|---|---|
| Low/mid | ~3.1-3.3 V | 0.33-0.36 mA band | | 9.07 kΩ, sweep | S8.1 [V] |
| Low/mid | 1.3-1.4 V | 0.460 mA (1.44 V) | 0.424 mA (1.33 V) | pot 3.131 kΩ, sweep | S8.3 [V] 12-14 |
| Low/mid | 7.6-8.2 V | 0.208 mA (8.17 V) | 0.194 mA (7.62 V) | pot 39.31 kΩ | S8.3 [V] |
| Low/mid | 12.9-14.0 V | 0.175 mA (14.00 V) | 0.160 mA (12.86 V) | pot 80.04 kΩ, sweep | S8.3 [V] 12-14 |
| Mid/high | 1 V | 24-35 mA band | | KP184 CC | S8.3 [V] |
| Mid/high | 3.22 V | 27.5-33 mA | 32.5-28.5 mA | KP184 CC | S8.2 [V] |
| Mid/high | 10 V, 15 V | 25-35 mA band | | KP184 CC | S8.3 [V] |
| Hold release | 5 V | firmware release ~24 mA | | firmware constant, uncalibrated | [I] |
| Model | any | low/mid 0.444 mA, mid/high 30.0-30.5 mA | | BetterSPICE | [M] |

Low/mid falls with voltage because of the INA240 input bias step above ~3.5 V. Mid/high does not move.

## Cross-stage: timing and steps

| Item | Value | Source |
|---|---|---|
| `PG_LMR` after `en lmr 1` | 9-10 ms | S2 [V] |
| VSET ramp | 1 V/ms at OUT+ (firmware) | S3 [V] |
| `MID_CMP` falling to 2 Ω bypass gate 10/50/90 % | 0.6 / 1.8 / 4.75 µs | S8 [V] |
| Output step mid → high | +19.3 mV, ~0.2 ms | S8.5 [V] |
| Output step low→mid, mid→low, high→mid | < 5 mV | S8.5 [V] |
| Range-change step | +31 / -5 mV (was 46/48 mV) | [M] |
| 2.9 A load step | 55 mV / 37 µs (was 157 mV) | [M] |
| VSET step settling after fix | ~15 ms | [M] |
| HIGH_CMP filter | 221 → 470 µs (47 → 100 nF) | [M] |
| Down-ranging | ~0.9 / 1.8 ms | [M] |
| 5 mA step | -47 → -64 mV, 257 → 330 µs | [M] |
| 100 mA step | -87 → -91 mV, 46 → 50 µs | [M] |
| Return to low | 0.63 → 1.25 ms | [M] |
| Full up-range time | 12.1 µs | [M], bench OPEN |
| Hold release | within first poll, 0.5-1.4 s on the bench; firmware ~4 ms | S8 [V], [I] |
| `vout 0` from 10 V, K1 closed | 64 mV at 0.6 s | S6.6 [V] |

## Cross-stage: accuracy and offsets (uncalibrated)

| Quantity | Value | Source |
|---|---|---|
| `+2.5_VREF` | 2.49950 V (-0.5 mV) | S1 [V] |
| `INA_REF` | 50.06 mV tap, 50.4 mV buffered | S1 [V] |
| VSET DAC | offset +2 mV, gain < 0.03 % | S1 [V] |
| ISET DAC | offset +5.5 mV, gain -0.37 % end to end | S1 [V] |
| VLDO vs setpoint, 1-15 V | gain 0.999686, offset +15.38 mV, max residual 4.91 mV | S4.4 [V] |
| Minimum output | 70 mV at `vout 0` | S4.6 [V] |
| VPRE headroom | 0.398-0.399 V above VLDO, floor ~4.80 V | S4.3k [V] |
| SENSE+ vs OUT+ | 1 mV at 5 V | S5 [V] |
| 200 Ω range | +6 % at 5 µA (6.3); -3.9 % at 50 µA (7.8) | [V] |
| 2 Ω range | -2.6 % at 0.51 mA; +0.12 % at 5.06 mA; -0.10 % at 10.1 mA | [V] |
| 20 mΩ range | -3.1 % at 100 mA; -0.8 % at 248 mA; +0.0-0.4 % at 0.5-3 A | [V] |
| Pump reading | -2 % vs Keithley | S7.3 [V] |
| Scope DC | ~50-60 mV low at 5-15 V; use the Keithley | S4, S8 [V] |
| Post sag | ~10.6-10.7 mΩ × I | S7 extra [V] |

## Calibration items for S14

| Item | Found | Size | Plan |
|---|---|---|---|
| INA240 bias step above ~3.5 V OUT+ | S8.3 | ~200 µA on the 2 Ω amp, ~35 µA on the 200 Ω amp, no load | TEST-PLAN 14.7 |
| INA pedestal | S6 | 50.08 mV nominal; `INA_IN_LOW` ~3 mA low at 30 mA | 14.3 |
| Zero-load offset, 200 Ω range | S6.3b | ~71 µA at 5 V | 14.4 / 14.7 |
| 200 Ω and 2 Ω range gain | S6.4a, S7.8 | -2.6 %, -3.9 % at the bottom of range | 14 |
| VSET law | S4.4 | +15.4 mV offset, bowed ±5 mV | 14 |
| ISET offset | S1.9 | +5.5 mV | 14 |
| Pump monitor | S7.3 | -2 % | 14 |
| ADS1115 channels | S5 | taps 0.029 % apart | 14 |
| Hold release point | S8 | ~24 mA constant, uncalibrated | 14 |

## Open items

1. 4.6 minimum output 70 mV at `vout 0` (parked by owner, limit 30 mV).
2. (closed 12-14) 8.3 low/mid trip measured at 1.4, 3, 8 and 14 V.
3. Full up-range time with a fast load step.
4. `INA_IN_LOW` ~3 mA low at 30 mA (pedestal; S14). F28 28.22 (Keithley in series, 10 V): stream high zero -22 mA, gain +1.0 %; mid +0.9 mA at 15 mA; low +79 uA (board draw after the shunt). 28.27: mid zero vs VOUT same as S8 (+0.25 mA step at 3-5 V, flat to 9 V); the 28.25 growth at 7 V was the pot heating, not the board. 28.29-28.35: low-range noise 3.2 uA rms at 1-10 V vs 0.111 uA planned (0.47 uA at 0 V): inside the board before K1: CV loop noise on VLDO drives current through the shunt into the 47 uF on OUT+ (28.36); cause is the LDO reference noise, fix HW-26 [M], fitted 12-16, bench check open. <!-- status-ok --> 28.37: averaged it is 2.7 uA at 10 kSPS, 0.83 uA at 390 SPS, 48 nA at 18 SPS (plan 17.6 / 3.5 / under 1 nA).
5. 6.4a -2.6 % and 7.8 -3.9 % offsets (S14).
6. (closed 12-16) Pump now 9.3 V above OUT+ at 15 V (400 kHz, 16 %, synced to the ADC; HW-26 26.17), above the 8.6 V minimum.
7. Board changes: set of 12-16 is HW-26, 24 and heatsink HW-12 (HW-1, 3, 4 out: owner, no rewiring of the current sensing) ([CHANGES.md](CHANGES.md#hardware-suggestions-every-one-and-its-state), [report](HW-26-noise-report.md), [steps](rework-guide/rework-guide.html)), results [M]. **HW-26 + 24 (jobs 1 to 6) soldered by the owner 12-16; new firmware flashed 12-16, BOOT PASS 24 rungs [V]; LDO switch-on trip solved on the board by the owner 12-16; 1 to 15 V PASS on the Keithley, no fault [V] ([run log](HW26-run-log.md)).** Open: load-on overshoot; 18 nF for the 100 nF in job 5 checked PASS [M], fitted by the owner 12-16, job 3 stays. Low-range noise 3.1 uA -> 0.35 uA at 400 kSPS. The hardware trip stays as built; firmware F20 holds a settled load in the finest range that fits (LOW to 0.40 mA, 0.36 at 15 V, MID to 50 mA), hardware release in 4 us at most [I], replaced 12-16 by the software range (LOW to 400 uA, MID to 40 mA, settable), bench PASS with the KP184 (26.58) ([F20 report](../../firmware/main-h417/reports/F20-low-hold-report.md)). HW-22 + 23 (dead short current) wait for the owner; HW-2 optional. Firmware `CFG_HW_NOISE_FIX` is 1 since 12-16. Minimum output (70 mV) stays. Owner decision: heat at 3 A below 3 V out, F22 or HW-13. 12-16 measured: LOW 0.64 uA rms at 400 kSPS at 5 V (was 3.1), model 0.35, limit was 0.45; 0.69 at 5 V accepted by the owner 12-16, closed; all ranges and rates in the run log (26.21, 26.22) [V]. Forced ranges and F20 holds did nothing until the 26.20 fix. Source search 26.23-26.25: the growing part is a 0.8-0.9 kHz wave, not the pump; next the scope on `VPRE`. OVP trip during a ramp fixed (26.28). Slow ramp and 5.17 V overshoot fixed: C43 had 100 nF, now 100 pF; 13 V in 22-26 ms, 5 V peaks at 5.01 V (26.31, 26.32). LOW noise did not improve: 0.67-0.69 uA at 5 V, 1.81-2.18 at 15 V (26.33). <!-- status-ok -->
8. The owner's "1 resistor change" is not identified.
9. 15.4 V on every unit (tolerance of the VSET divider) not proven.
10. 15.4 V ripple not read in AC.
11. Hold release point (~24 mA) and hold timing uncalibrated.
12. ADS1115 and zero-load calibration (S14).
13. 2 h soak and hot/cold run (S0); main firmware clock. 12-15: owner made 400/200 the default (full-screen animation needs it for 30 fps: model 17-20 ms per frame at 200 MHz, 30-38 ms at 100 MHz). Flashed 12-15 (F28): boots, console and `acq` fine at 400/200. Bench checks open: LCD data hold 5 ns vs panel 10 ns (waits for the panel: not connected on 12-15) (`bash tools/flash_run.sh debug`, then `lcd screen bars` and `anim`), full I2C checks, USB3 and PD at 200 MHz, the 2 h hot/cold soak. Steps in `firmware/main-h417/reports/CLK-200-report.md`. Fallback 400/100: `bash tools/flash_run.sh build100`.
14. S16-S19 not started on the bench; S12-S15 partly run 12-15 (stage table). All firmware for S11-S18 written and merged into main 12-15 (last 761103e), both cores build, no warnings, host tests PASS, flashed 12-15 (F28): BOOT PASS 23 rungs after the cache fix. Bench steps per stage in `firmware/main-h417/reports/`: `S11-discharge-report.md`, `S12-acq-report.md`, `S13-S15-sense-rails-report.md`, `S14-cal-store-report.md`, `S15-usbpd-report.md`, `S16-usb3-report.md`, `S17-S18-panel-logic-report.md`. Memory pass (`OPT-V5F-memory-report.md`, `OPT-V3F-display-report.md`): V5F code RAM 33.1 %, data RAM 44.9 %, shared RAM 26.3 %; cold code runs from flash uncached (the V5F has no cache CSRs, F28). Open: LCD bus 50 ns and `anim` MAX (panel), HSE lost once after a software reboot (F28 28.15, watch added 28.17).
16. USB 2.0 update loader: written 12-16, chip model PASS [M] ([report](../../firmware/main-h417/reports/USB2-loader-report.md)), not flashed. Check the first flash, then USB after R80/R81 (HW-27).
17. Ethernet (SCPI, VISA, stream) and SD card clips: written 12-16, PC test and timed model PASS [M] ([report](../../firmware/main-h417/reports/S19-ethernet-sd-report.md)), not flashed. Bench: the 6 checks in the report.
15. Board rework (the final set in item 7, rework guide) parked to the end by the owner 12-14: not blocking; S14 calibration after it.
16. OPEN, FAIL: reading drifts after a voltage step with nothing connected. 12-23 02:30: the 117 steps again on firmware 01:55: worst 0.1 s reading 26.8 uA after a rise, 8.9 uA after a fall; at rest offset median 35.9, noise 34.0 nA. A false 425 mA sample came from a forgotten ADC pause: fixed, flashed 02:37, the list again gives 0 false samples, 0 lost, tallest sample 6.0 mA (26.449, 26.451). The offset at rest is mostly not random. Its level jumps when the zero sweep's new line goes in, about 29 s into the list; that sweep reads about 17 nA low in 3 of 4 runs, cause OPEN; averaging two sweeps is not better on every test, not used (26.452 to 26.455). What is left per stop comes back within about 3 to 9 nA and depends on the steps before; more branches or hysteresis terms do not carry over to other step lists, refit closed (26.461, 26.462). 12-23 05:10: false HIGH visits come from a range trip that compares 20 ms old samples in some rounds, fix in the source, not flashed (26.472). No capacitor on `OUT+`: works in the simulation, but 744 mV over after a load jump, owner decides (26.475). 12-23 05:22: ramp terms halve the median move error but 107 of 429 moves get worse, not offered; noise is 16 to 49 nA above 4 V through the `OUT+` reading (26.478, 26.479). The staying offset is the zero sweep's line, its slope most; the change MID to LOW put 3 to 5 uA into each rise (26.463 to 26.470), OPEN until both are on the unit. 12-23 01:59: a cause found: the ADC pauses at each step of a ramp and the app did not count that time. Corrected in the app, and every fall is slow so MID reads it. Worst 0.1 s reading after a fall 168 to 16 uA, after a rise 63 to 20 uA. Offset (median 18 nA) and noise (median 34 nA) at rest are not better ([26.438 to 26.446](HW26-run-log.md)). 12-22 21:59: zeroing HIGH more often does not fix big falls, taken out again; the error moves with use. It is an offset of HIGH that is there only with the output on ([26.419 to 26.422](HW26-run-log.md)). Measuring it with the output on was tried: it depends on the voltage, taken out again (26.424, 26.425). MID's error in slow falls came mostly from that uncounted time, not from its gain (26.441). At rest the level is set at each start-up, 0 to -38 nA; a table by voltage does not fix it (26.428, 26.429). Noise at rest is mostly the error of the OUT+ reading at the edges of each 0.1 s, 13 nA under 4 V to 51 nA over 13 V; better weights do not lower it (26.431, 26.432). Extra slow capacitor branches do not lower the level at rest either (26.433). 12-22 21:39: big falls are wrong because of the HIGH range, not the capacitor: its gain moves 1 % per volt at a few mA and its zero 50 uA with warm-up; a fix for the gain is measured, not on the unit ([26.416 to 26.418](HW26-run-log.md)). 12-22 21:24: the app added noise at rest since the evening's spike fix, 89 nA median; fixed, 34 on three full runs, 18 on a new short one; the highest 0.1 s reading in the app is 168 uA, falls over 5 V ([26.412 to 26.415](HW26-run-log.md)). 12-22 20:59: identical runs differ by 8.1 nA median, 41.3 worst from 3 s, so the 5 nA limit needs a steadier zero level, not only a better model; on slow staircases the model is up to 42 nA short going up ([26.409 to 26.411](HW26-run-log.md)). 12-22 20:54: the tick at the start of moves is capacitor charge and comes off in the app, 5.06 to 5.95 V now peaks at 1.89 mA; still open: falls over 1.25 V, 320 to 400 nA too low for 0.1 s after small rises, settled limit ([26.404 to 26.408](HW26-run-log.md)). 12-22 20:43: the 40 mA spike and the gaps on moves are fixed at the cause, the app now draws 3.4 mA at most on 5.06 to 5.95 V; still over the limits: a 0.1 ms tick at the start of moves, 0.2 to 0.7 mA at 1 ms in falls over 1.25 V, early peaks 228 nA median, settled 16.1 nA median from 1 s ([26.395 to 26.403](HW26-run-log.md)). 12-22 17:39: three unseen repeats FAIL, from 3 s median 10.8, worst 58.2 nA, target 5; this kind of model is at its limit, even fitted on the same steps it leaves 12 to 14 nA rms ([26.390 to 26.394](HW26-run-log.md)). 12-22 17:20: zero table corrected from 4 to 5 V, on the unit; a new unit search gives no gain on held out runs, rejected; the same run is being recorded three times to see if the leftover error repeats ([26.385 to 26.389](HW26-run-log.md)). 12-22 16:49: N13 to N15 on the corrected table read a median of 7.9 nA from 3 s, worst 47.0, target 5; part of the rest is detail the zero table misses, up to 32 nA, whole range being surveyed; samples lost every 30 s fixed, 0 lost in four records ([26.381 to 26.384](HW26-run-log.md)). 12-22 16:31: zero table on the unit was 7 to 34 nA low from 15:34 to 16:17 (converted twice), corrected; N10 to N12 read a median of 20.9 nA from 3 s, worst 67.4, target 5; N13 to N15 on the corrected table being recorded ([26.375 to 26.380](HW26-run-log.md)). 12-22 16:07: zero table corrected from 2.5 to 4.5 V and on the unit; six earlier runs replayed with it read a median of 11.3 nA per stop from 3 s, worst 88, target 5; three new unseen runs being recorded ([26.374](HW26-run-log.md)). 12-22 15:22: three unseen runs on the 60 unit build read a median of 14.5 nA from 3 s, worst 169.6, target 5: the first sweep after a start is wrong and the zero table is off by up to 156 nA under 130 mV; both corrections made, not on the unit yet ([26.366 to 26.370](HW26-run-log.md)). 12-22 14:50: 60 unit model and the corrected zero table flashed, not scored on the board yet; the build before it reads a median of 8.3 nA from 3 s on three more unseen runs, worst 94, target 5 ([26.362 to 26.364](HW26-run-log.md)). 12-22 14:20: the board now measures its own level and slope at start-up; three unseen runs read a median of 12.8 nA from 3 s, target 5; found that every zero table made so far was on the wrong voltage scale, fix not on the board yet ([26.358 to 26.361](HW26-run-log.md)). 12-22 13:30: the board's own current moves by a level and a slope between runs; relay open reads the same as closed, so the board can measure it; on the PC that takes the unseen runs from 20.5 to 8.9 nA median, best case, not on the board yet ([26.355 to 26.357](HW26-run-log.md)). 12-22: three identical runs show 20 of the 23 nA settled error repeats, so the model causes it; the fit forgave constant errors, corrected on the PC: unseen runs from 3 s median 12.9 to 8.2 nA, not on the board yet ([26.348 to 26.350](HW26-run-log.md)). Three newer runs gave 21.6 nA: up to 10 nA/V from a state of the board not found yet ([26.352](HW26-run-log.md)). Build 12-22 11:18 on the board, 3 new raw runs: mean from 3 s median 13 nA, 90 % 41, worst 313 (target 5); any reading median 198, worst 3370 (40); noise median 22, worst 93 (15) ([26.343](HW26-run-log.md)). Before that: Build flashed 12-22 04:58 not accepted: raw left over 128 / 35 / 22 / 12 / 5 nA rms, peaks to 610 nA on the slider moves, about +500 nA standing at 0.24 V ([26.312](HW26-run-log.md)). Before that: Refit on the board since 12-22 04:30, 3 s hold out: left over 87 nA rms at 0.5-1.5 s (was 114), 41 at 1.5-3 s (52), 20 from 3 s on (30 to 34) [V raw]; target 5. Settled page readings -31 to -77 nA with no Zero since the flash; a 0.2 s hold is left ([26.310](HW26-run-log.md)). Next build, not flashed: refit with the capacitor's real history (left-out records 122 to 45 nA at 0.8-1.5 s, 27 to 15 at 3-6 s, 25 to 5 at 6-12 s), history kept over a reset, 0.1 s readings up to half as noisy [M] ([26.311](HW26-run-log.md)).
