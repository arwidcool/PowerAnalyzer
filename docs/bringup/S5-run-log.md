# S5 run log: sense, ADS1115, self-test, OVP, fault log, 2026-12-13

Written 2026-12-14 from the console output of `S5-data/s5.py` and the session transcript. `[V]` measured, `[I]` inferred.
Firmware: S5 modules I2c4, Ads1115, Adc51701, SelfTest, Ovp ([S5-firmware-notes.md](S5-firmware-notes.md)), then Retain.
Setup: `en lmr 1`, `iset ma 20`, `range high`, `en cos 1`, `vout 5`. K1 open. Times local.

| Step | Probe / command | Measured | Expect | Result |
|---|---|---|---|---|
| boot | S5 build, 23:10 | 14 rungs pass, I2C4 396 kHz, ADS1115 at 0x48, EEPROM at 0x50, TPC51701 CFG 0x3C58 read back | PASS | PASS [V] |
| 5.0 | `PSU_VMON` | 23.9 V | KORAD 24.0 V | PASS [V] |
| 5.0b | ADS1115 AIN3 `+2.5_VREF` | 2.498375 V | 2.5 V | PASS [V] |
| 5.0c | output off | OUT+ tap 79 mV, `LDO_VOLT` 77 mV, taps 0.62 % apart | | NOTE: near-zero ratio noise [V] |
| 5.1 | `SENSE+` vs OUT+ (ADS AIN0 / AIN1) | 5.0075 V / 5.0115 V photo-MOS open; 5.010 / 5.011 V with `cal 1` | equal | PASS [V] |
| 5.2 | taps `SENSE_DIV` / `OUT_DIV` | 0.626250 / 0.626437 V, 0.029 % apart (0.079 % photo-MOS open) | close | PASS [V] |
| 5.2b | ADS AIN2 `SENSE-` | 1.645 V open, 1.643 V closed | | NOTE [V] |
| 5.3 | `LDO_VOLT` | 0.7722 V at OUT+ 5.015 V | | PASS [V] |
| 5.4 | `selftest` (photo-MOS on `CAL_VOLT_MOS`) | PASS, 1 mV apart | ≤ 25 mV | PASS [V] |
| 5.6 | `ovp 6`, then `vout 7` | output trips | trip | PASS [V] |
| 5.6b | fault log after the trip | nothing logged: `Fault::begin` never called | logged | FAIL, fixed by the Retain build [V] |
| 5.7 | Retain build: OVP trip, then `reboot` | `ovp_trip=1`, 1999 mV, at 25 s; after reboot (boot 2) the record is kept | kept | PASS [V]. Saved known-good |

**S5 done 2026-12-13.** Sense path, ADS1115, self-test and OVP pass. Faults now survive a reset (512 B RETAIN region).
