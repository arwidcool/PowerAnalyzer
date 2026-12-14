# S6 run log: relay K1 and current measurement, 2026-12-13 to 12-14

Written 2026-12-14 from the console output in `S6-data/` and the session transcript. `[V]` measured, `[I]` inferred.
Firmware: Relay module (`k1`, `RELAY_CTRL`; `RLY1` / `RLY_FET` held low; rung "relay"; 15 rungs). Uncalibrated.
Setup: low range, pump off, `iset ma 20`, 5 V unless stated. Posts read on the Keithley. Times local.

Amp names follow gain, so they read backwards: `INA_IN_HIGH` (IN0) = 200 Ω shunt, 4000 V/A;
`INA_IN_MID` (IN1) = 2 Ω shunt, 40 V/A; `INA_IN_LOW` (IN2) = 20 mΩ shunt, 0.4 V/A. Pedestal `INA_REF` 50.08 mV.

| Step | Setup | Measured | Expect | Result |
|---|---|---|---|---|
| 6.0 | `k1 1` with LDO off | refused | refuse | PASS [V] |
| 6.1 | K1 closed at 0 V | OUT+ 0.077 V | ~0 | PASS [V] |
| 6.1b | K1 toggled 10× at 5 V | OUT+ 5.014-5.015 V, clicks heard | clean | PASS [V] |
| 6.2 | posts vs board | 5.0144 V vs 5.013 V | | PASS [V] |
| 6.3 | 1.007 MΩ | posts 5.0144 V; `INA_IN_HIGH` step 5.29 ±0.44 µA | 4.980 µA | PASS (+6 %) [V] |
| 6.3b | zero load, 8-read means | K1 closed 350.6 / 348.9 mV, open 330.9 mV on `INA_IN_HIGH`; `INA_IN_MID` 58.97 mV; `INA_IN_LOW` 50.44-50.93 mV | pedestal | ~71 µA above pedestal at 5 V: calibration item [V]. Cause found in S8 (INA240 input bias above ~3.5 V) |
| 6.4a | 9.80 kΩ | posts 5.0143 V; `INA_IN_MID` 498.6 ±3.3 µA; `INA_IN_HIGH` clipped at 2279 mV | 511.7 µA | -2.6 % [V] |
| 6.4b | 991 Ω | posts 5.0143 V; `INA_IN_MID` 5065.8 ±7.2 µA; `INA_IN_HIGH` clipped 2500 mV | 5059.8 µA | PASS (+0.12 %) [V] |
| 6.5 | 991 Ω at 10 V | posts 10.0113 V, OUT+ 10.014 V; `INA_IN_MID` 10092 ±12 µA | 10102 µA | PASS (-0.10 %) [V] |
| 6.6 | `vout 0` from 10 V, then `k1 0` | 10.0106 V → 63.99 mV at 0.6 s; OUT+ 0.065 V closed, 0.078 V open; posts 0.00 mV after `k1 0` | discharges | PASS [V] |

- Earlier single reads (superseded by 6.3b): `INA_IN_LOW` 50.4-50.9 mV, `INA_IN_MID` 59.0 mV, `INA_IN_HIGH` 331-351 mV [V].
- `VLDO` was not scoped in S6.

**S6 done 2026-12-14.** Open: 6.4a -2.6 % (S14 calibration).
