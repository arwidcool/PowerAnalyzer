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
| 28.9 | same | IN4 `PSU_VMON` reads 0 V in the stream (boot rung 23.9 V); stream says "lag 2 default (no IN4 code)" | ~23.9 V | OPEN: S12 channel lag, see S12 bench steps [I] | 00:00 | LATEST |

## Open

- 28.9 IN4 in the stream reads 0 V: S12 lag detection (S12 bench 12.x).
- LCD bus at 200 MHz (5 ns data hold): waits for the panel.
- I2C at 200 MHz: ADS1115 rung OK at boot; full checks open. USB3 and PD at 200 MHz need a host and a PD charger.
- `flash_run.sh` refused a V5F-only change (V3F ELF not relinked, older than the source): fixed, a build by the script is current by definition.
