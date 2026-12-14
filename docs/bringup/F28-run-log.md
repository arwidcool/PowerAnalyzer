# F28 run log: first flash of the merged S11-S18 firmware at 400/200 MHz (2026-12-15)

Board: main board V1.0, 24 V in, output off (`vout 0`, K1 open) the whole run. No LCD panel, no SD card, no USB 3 host.
Images: main `46d6b23` + the I-cache fix (commit after it). Data: `F28-data/`.

| Step | Setup | Measured | Expected | Verdict | Time | Status |
|---|---|---|---|---|---|---|
| 28.1 | `flash_run.sh build` at `46d6b23` (400/200) | flash verified, no serial in 12 s; debugger: chip reset loop (V3F in startup 4 of 5 samples, V5F at 0) | boot table | FAIL [V] | 23:53 | superseded by 28.5 |
| 28.2 | `build100` (400/100), same code | silent | boot table | FAIL: not the clock [V] | 23:54 | LATEST |
| 28.3 | known-good (`9d3259f`) | BOOT PASS 17 rungs, `reset LOCK-UP` | boots | PASS: board and serial fine [V] | 23:55 | LATEST |
| 28.4 | bisect: `32b6b4e` (all S11-S18, before the memory pass) PASS 23 rungs; `ff8170f` (memory pass) silent | | | cause in the memory pass [V] | 23:55-23:56 | LATEST |
| 28.5 | hw breakpoint on the V5F HardFault | mcause 2 (illegal instruction) at `csrw 0xBD0` (mtval 0xbd079073); with 0xBD0 removed, the same at `csrw 0xBC2` (mtval 0xbc279073). The V5F has neither cache CSR, though RM 4.2.3 lists both | | FIXED: `icacheOn()` removed, cold code runs from flash uncached [V] | 23:57-23:59 | LATEST |
| 28.6 | fixed build, 400/200 | BOOT PASS 23 rungs, 38.9 ms (47.5 ms at 100 MHz, `32b6b4e`); clock rung HCLK 200.000 MHz; `cores`: V5F 400, V3F 200, display up, mailbox ok | boots | PASS [V] | 23:59 | LATEST |
| 28.7 | console: `ver`, `help`, `faults`, `k1`, `usb` | replies at once; faults: fonts (no card), usb_link warn (no host); K1 open, setpoint 0 | | PASS [V] | 00:00 | LATEST |
| 28.8 | `acq start`, `acq status`, `acq stats`, `acq stop` | 800 kSPS (TIM9 counted 799,657 /s), gaps 0, overruns 0, slips 0; drops 12, blanks 1; IN0 and IN3 ~0 V (output off) | no gaps or slips | PASS at 200 MHz [V] | 00:00 | LATEST |
| 28.9 | same | IN4 `PSU_VMON` reads 0 V in the stream (boot rung 23.9 V); stream says "lag 2 default (no IN4 code)" | ~23.9 V | OPEN: S12 channel lag, see S12 bench steps [I] | 00:00 | superseded by 28.10 |
| 28.10 | cause of 28.9 | every stream code read ~0: the frame read during conversion and ran 640 ns, past tDATA 263 ns (TPC51701 ds) | | FIXED: read after conversion, CNV high 680 ns (tCONV 668), SCK 50 MHz with SPI2 HSRXEN (late sampling, BR = HCLK / (BR + 2), RM 23.4.10), quiet 40 ns [V] | 00:10 | LATEST |
| 28.11 | `acq start/status/stats` | lag 2 measured, SCK 50 MHz, 1.2 M frames, gaps 0, overruns 0, slips 0; IN0 0.0386 V, IN3 0.0119 V (OUT+ 0.077 V), IN4 23.936 V = `adc 4` | IN4 ~23.9 V | PASS [V] | 00:15 | LATEST |
| 28.12 | `vset raw 100` / `0` x6 during the stream | 6 pauses, 0 gaps, SPI2 0 errors; IN0 min 0.000 V: one zero sample per pause | no zeros | FAIL: CNV forced high on park cut the frame in flight (CNV high = SDO off) [V] | 00:20 | superseded by 28.13 |
| 28.13 | fix: CNV held high only in the update interrupt after the last frame is done; epochs tag frame i (read after conversion) | 6 pauses / 37 periods, gaps 0, IN0 min 0.0307 V; repeated after every flash since | no zeros | PASS [V] | 00:40 | LATEST |
| 28.14 | read-only checks: `check` (23 OK), `i2c` (0x48, 0x50 ACK, 399 kHz), `rails` 23.6 V, `supply`, `sense`, `pd`, `usb`, `logic`, `trig`, `panel`, `cal show`, `set`, `cmp`, `retain`, `fonts`; `eeprom test` PASS 23 ms, `set save/load` OK, `ads` SENSE_DIV - OUT_DIV 1.25 % | all as expected for no panel, card, host or charger | PASS [V] | 00:25 | LATEST |
| 28.15 | software `reboot` after 28.12 | console only at 460800 (half baud), `check clock`: HSE DOWN, PLL ok; boot table of that boot: clock OK | clock OK | FAIL: HSE ready flag lost after a clean boot, once [V]; cause not found [I] | 00:45 | LATEST |
| 28.16 | 16 more software reboots (known-good, current build, after stream and DAC writes) | all clock OK, HSE 25 MHz | | not reproduced [V] | 00:50-01:05 | LATEST |
| 28.17 | runtime HSE watch (Protect::task): HSERDY lost -> K1 open, EN_COS low, VSET 0, EN_LMR low, fault 52 `hse_lost` (error) | built, flashed, 6 reboots: no fault; the trip path itself not exercised (needs the crystal stopped) | | built [V], trip [HW] | 01:05 | LATEST |
| 28.18 | stream current vs KP184 CC (`F28-data/acqcur.py`): 10 V, limit 1.5 A, `range auto`, KP 50/100/200/500/1000 mA | KP 0.049-1.0 A at 10.0 V, OUT+ 10.02 V; no load 98.7 uA (low range, 3 uA rms); with load no current samples: the stream stayed on low, every IN0 sample blanked as saturated. Cause: charge pump off (never turned on), range FETs could not switch; K1 closed and 1 A flowed anyway | stream follows the range | FAIL: K1 allowed with the pump off (TEST-PLAN hazard 1) [V] | 01:20 | superseded by 28.19 |
| 28.19 | fix: `en cos 1` starts the pump; `k1 1` refused unless the pump is on and CHR_PMP_VCC >= OUT+ + 5 V | built, flashed, BOOT PASS 23; `en cos 1` + `k1 1` as before, K1 closed | | PASS [V] | 01:30 | LATEST |
| 28.20 | rerun 28.18 (`F28-data/acqcur2.txt`) | auto-range to high, IN2: KP 50 / 100 / 199 / 500 / 999 mA -> board 27.8 / 76.6 / 176.2 / 478.6 / 983.0 mA (rms 4.1-4.5 mA at 400 kSPS); OUT+ 10.01 V; no fault, gaps 0 | within cal | stream PASS [V]; high range offset about -22 mA, slope +0.7 %: uncalibrated zero (open item 4, S14) | 01:32 | LATEST |
| 28.21 | Keithley DCI in series (OUT+ -> AMPS, LO -> KP184 +), 1 V, KP CC 50 mA (`F28-data/wirecheck.txt`) | -46.7 mA: in series, leads reversed; owner swapped them | | wiring OK [V] | 01:45 | LATEST |
| 28.22 | stream current vs Keithley, 10 V, `range auto`, Keithley fixed range per point (`F28-data/acqcur3.txt`) | KP off: Keithley 16.8 uA, board low 95.8 uA (3.2 uA rms). Mid: 15.29 mA -> 16.14 mA (2.8 mA rms); at 21.5 mA the range went to high inside the window (IN1 21.33, IN2 8.25). High: 41.04 / 196.42 / 995.02 mA -> 22.81 / 176.39 / 983.10 mA (4.5 mA rms) | within cal | stream follows all three ranges, no gaps [V]. High: gain +1.0 %, zero -22.0 mA (two-point fit). Low: +79 uA = current the board draws after the shunt (OUT+ dividers, INA input bias at 10 V) [I]. All zero errors are calibration (S14, zero vs VOUT) | 01:55 | LATEST |
| 28.23 | mid range below the crossover, KP CC 13/15/17/18 mA (`F28-data/acqcur4.txt`) | Keithley 8.13 / 11.52 / 13.59 / 14.30 mA -> board mid 8.86 / 10.82 / 12.79 / 14.17 mA. At 13-17 mA the stream also logged low-range samples (IN0 up to 0.39 mA, IN1 min -1.25 mA): the KP current dips to near zero now and then, the range follows it down and back. At 14.30 mA it stayed mid: -0.13 mA (-0.9 %) | | stream follows the load [V]; KP184 CC unstable below about 20 mA [V], so these points spread +-0.8 mA. Needs a resistor load for the mid and low range | 02:05 | LATEST |

## Open

- 28.22 stream zeros: high -22 mA (gain +1.0 %), mid +0.9 mA at 15 mA, low +79 uA at 10 V: S14 calibration (zero vs VOUT), after the rework.
- 28.15 HSE lost once after a software reboot (1 of 17), cause unknown; watch in place (28.17). Scope the crystal if it recurs.
- LCD bus at 200 MHz (5 ns data hold): waits for the panel.
- I2C at 200 MHz: ADS1115 rung OK at boot; full checks open. USB3 and PD at 200 MHz need a host and a PD charger.
- `flash_run.sh` refused a V5F-only change (V3F ELF not relinked, older than the source): fixed, a build by the script is current by definition.
