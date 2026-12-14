# F27 run log: V5F main core firmware, first flash (2026-12-14)

Build `v5f-main` 4586b8e (FW 0.1.0+4586b8e, 16:16). KORAD 24.0 V, 0.4 A limit, board 24-27 mA idle. COM17 console.
Keithley 2000 DCV, owner says on the output posts. No SD card. No load.

| Step | Setup | Measured | Expected | Verdict | Time |
|---|---|---|---|---|---|
| 27.1 | `flash_run.sh build` | both images Verified OK, BOOT PASS 14.6 ms, 17/17 rungs, banner within 10 s | boot | PASS [V] | 16:40 |
| 27.2 | boot report | SYS 400, V5F 400, HCLK 100 MHz; V3F up at 100 MHz, beating | 400/100 | PASS [V] | 16:40 |
| 27.3 | `cores` | V5F 400, V3F 100, display up, beat counting, mailbox ok | alive | PASS [V] | 16:41 |
| 27.4 | no card, `fonts`, `faults` | SD no card, `fonts` warn logged | warn | PASS on console [V]; screen check waits for the panel | 16:41 |
| 27.5 | `lcd te` | 0 edges, 0 Hz | ~60 Hz | not run: no display panel fitted yet (owner) | 16:41 |
| 27.6 | `supply` | "24 V in no reading" while boot rung reads PSU_VMON 23.9 V | 23.9 V | FAIL, open (console reading) | 16:41 |
| 27.7 | `reboot` | both cores back, reset SOFTWARE, BOOT PASS | back | PASS [V] | 16:43 |
| 27.8 | reset cause after the flash | LOCK-UP (boot #2) | power-on or external | open: likely the OpenOCD reset path, recheck | 16:40 |
| 27.9 | `en lmr 1`, `iset ma 20`, `range high`, `en cos 1`, `k1 1` | buck PG 10 ms, self-test PASS, LDO on, K1 closed | on | PASS [V] | 16:47 |
| 27.10 | `vout 1`, `vout 5` | ADS OUT+ 1.0130 / 5.0085 V, SENSE+ 1.0135 / 5.0070 V, SENSE-OUT 0.048 / 0.029 % | 1 / 5 V | PASS [V] | 16:47 |
| 27.11 | Keithley on the posts at 1 / 5 V | -0.065 / -0.117 V (same as before the output was on) | 1 / 5 V | not valid: Keithley not set up (owner); board ADS readings stand | 16:47 |
| 27.12 | `vout 10` (5 to 10 V, 1 V/ms ramp), limit 20 mA | FOLD TRIP 38 mA over 19 mA: K1 open, EN_COS low, VSET 0 | 10 V | FAIL: ramp charge current of the output caps (~47 uF x 1 V/ms = 47 mA) trips the F21 short guard at a 20 mA limit | 16:47 |
| 27.13 | output off | `vout 0`, `k1 0`, `en cos 0`, `en lmr 0` | off | done | 16:48 |

Script: `F27-data/outtest.py`.
| 27.14 | rerun after the owner re-set the Keithley, limit 100 mA, `vout 1/5/10` | OUT+ held at 37 mV for every setpoint, Keithley 0.0232 at each step (0.6 uV before, 1.5 uV after); no trip | 1/5/10 V | posts shorted through the meter: reads as about 23 mA in the amps input; the source folded and held, no damage. Rerun with the meter on volts | 17:05 |
| 27.15 | Keithley DCV on the posts, limit 100 mA, no load, `vout 1/5/10` | Keithley 1.0110 / 5.0131 / 10.0088 V; ADS OUT+ 1.0125 / 5.0085 / 9.9960 V; SENSE-OUT 0.049 / 0.039 / 0.030 %; no fault, no trip at 100 mA | 1/5/10 V (uncalibrated) | PASS [V] | 17:12 |
| 27.16 | after the second flash (LOCK-UP reset, boot #5): SPI2 frozen, `spi` busy at 350 transfers, `supply` no reading, `k1 1` refused | debugger: SPI2 RX DMA (DMA1 ch4) 1 byte short, SPI2 STATR 0x42 = overrun | | cause: the display's FSMC DMA on the same controller (DMA1 ch7) at boot. Fix: display DMA moved to DMA2 ch1; SPI2 restarts a stalled or overrun transfer and raises `spi2_stall` after 3 tries | 17:40 |
| 27.17 | flash the fix (LOCK-UP reset, boot #6) | BOOT PASS 17/17; `spi` idle, 22251 transfers, 0 errors, 0 recovered; `supply` 23.942 V | stall gone | PASS [V] | 17:50 |
| 27.18 | flash again (LOCK-UP reset, boot #7), console checks | BOOT PASS 17/17; `cores` OK; `spi` 50283 transfers, 0 errors, 0 recovered; `supply` 23.939 V; I2C4 ADS + EEPROM ACK | stall gone on a second flash | PASS [V] | 18:00 |
| 27.19 | output test, limit 100 mA, Keithley DCV on the posts | Keithley 1.0111 / 5.0135 / 10.0097 V; ADS OUT+ 1.0125 / 5.0090 / 9.9970 V; no fault; off after: 0.059 V; SPI2 428908 transfers, 0 errors, 0 recovered | 1/5/10 V (uncalibrated) | PASS [V] | 18:02 |
| 27.20 | ramp fix: the VSET ramp slows so the output caps (47 uF [I]) charge at 75 % of the current limit; 1 V/ms when the limit allows. Flashed, boot #8 PASS 17/17 | | | | 18:40 |
| 27.21 | limit 20 mA, no load: 0->10, 10->1, 1->10, 10->0 V | ramp 0.301 V/ms; Keithley 10.0101 / 1.0113 / 10.0103 / 0.077 V; no trip | the 27.12 trip case | PASS [V] | 18:45 |
| 27.22 | limit 100 mA, no load: 0->10->0 V | ramp 1.000 V/ms; Keithley 10.0096 / 0.077 V; no trip | full rate | PASS [V] | 18:46 |
| 27.23 | limit 20 mA, KP184 CC 10 mA on: 0->5->10->0 V | Keithley 5.0138 / 10.0104 / 0.000 V; no trip; fold armed, 116487 reads, max gap 292 us, 0 trips. The KP184 read 0.0 A throughout, so its current is not confirmed (output fell to 0.000 V at 0 V, so the load is connected) | | PASS for the ramp [V]; load current [HW] | 18:47 |

Script: `F27-data/ramptest.py`, output `F27-data/ramptest-1.txt`.
| 27.24 | KP184 current read: 10 V out, limit 100 mA, load CC 10 then 50 mA | at 10 mA the KP184 reads 0.0 A (below what it reports; Keithley 10.0027 V shows the draw); at 50 mA it reads 0.05 A. One Keithley read at 50 mA gave 9.435 V | the 0 A in 27.23 is the KP184, not the output | finding [V] | 18:55 |
| 27.25 | repeat 50 mA, five reads | Keithley 10.0088-10.0090 V (no load 10.0096); KP184 10.03 V, 0.049-0.050 A; ADS OUT+ 9.9975 V; no fault. The 9.435 V in 27.24 did not repeat (one read while the load was switching on [I]) | load step 50 mA: 0.8 mV drop | PASS [V] | 18:58 |
| 27.26 | current limit, KP184 in CR (250/100/50 R at 20/50/100 mA) | every overload tripped the guard at about the full load current (36 / 95 / 189 mA); guard off at 20 mA: readings jump 2.9-10 V, ADS OUT+ 0.17 V | | INVALID method: S9 9.4 already found the KP's CR mode fights the CC loop (use CC or CV). Not read before this run | 19:10 |
| 27.27 | current limit, S9 9.4e method: 10 V set, KP184 in CV at 8 V then 5 V, guard on | 100 mA: KP 101-104 mA, Keithley 7.9995 / 4.9996 V. 50 mA: KP 50 mA, 7.9985 / 4.9977 V. 20 mA: KP 44-45 mA, 7.9980 / 4.9970 V. No trip, no fault; 10.0099 V again after load off | CC at the limit | 100 and 50 mA PASS [V]. 20 mA: the KP reads 44 mA but the guard (trips over 35 mA) did not trip; S9 9.5b measured 22.3 mA at this limit with the Keithley in series. Open: repeat 20 mA with the Keithley on amps in series [HW] | 19:20 |

Scripts: `F27-data/cctest.py` (CR, invalid), `ccstatic.py` (CR, guard off, invalid), `cctest-cv.py` (CV, valid).
| 27.28 | correction from the past KP184 data (S9-data/9.5-range-edge-5V-50mA.txt, Keithley in series) | the KP in CC draws less than set: set 10 mA draws 0.007 mA, 20 -> 14.3, 25 -> 19.6, 45 -> 40.4 mA. So 27.23 and 27.24 at "10 mA" had no real load (the 0 A was true; 27.24's "Keithley 10.0027 V shows the draw" is wrong). Board CC at a 20 mA limit is 22.34-22.40 mA real (S9 9.5b, Keithley); 100 mA is 102.9 (S9 9.1b) | 27.27 20 mA: real current about 22.3 mA, the KP's 44 mA reading is the KP, consistent with the guard not tripping (over 35 mA) | 27.27 PASS at all three limits [V by S9 data + guard]; KP current readings below about 50 mA not used | 19:35 |
