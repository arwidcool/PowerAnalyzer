# S7 run log: charge pump and range FETs, 2026-12-14

Written 2026-12-14 from the console output and captures in `S7-data/` and the session transcript. `[V]` measured.
Firmware: ChargePump (TIM11 on `CHRG_PWM`, 250 kHz 15 %), then the S7 build: PumpMon (`CHR_PMP_VCC` on ADC_IN15,
VREFP `+2.5_VREF`, full scale 27.5 V), OutCurrent (`INA_IN_LOW` every 2 ms), `pump 0` guard, rung "pump vmon"
([S7-firmware-notes.md](S7-firmware-notes.md)). Uncalibrated. Times local.

| Step | Setup | Measured | Expect | Result |
|---|---|---|---|---|
| 7.1 | `CHRG_PWM`, scope | 250.00 kHz, ~15 %, 0-3.29 V | 250 kHz, 15 % | PASS [V] |
| 7.2 | `CHR_PMP_VCC` at 5 V, scope | 1.435 V on a 1x setting with a 10x probe = 14.35 V; 11 mV ripple; Keithley ~14 V | > VLDO + 8.6 V | PASS, ~9.0-9.34 V above VLDO [V] |
| 7.4 | `CHR_PMP_VCC`, Keithley | 0 V: 9.91 V (+9.87). 5 V: 14.43 V (+9.41). 15 V: 23.49 V, VLDO 15.020 V (+8.46-8.47) | ≥ +8.6 V | below at 15 V; owner: "8.5 is completely fine" [V] |
| 7.5 | gates at 15 V | 2 Ω bypass FET 25.02 V on, 14.95 V off; 200 Ω bypass FET 25.01 V; Vgs ~10.0 V | ~10 V | PASS [V] |
| 7.6 | 991 Ω, 5.06 mA, VLDO − posts | high 0.171-0.18 mV (34-36 mΩ); mid 10.7 mV (2.12 Ω); low 517-518 mV (~102 Ω) | 20 mΩ / 2 Ω / 202 Ω | PASS. Low clamps at ~0.52 V: body diode of the 200 Ω bypass FET. Harmless [V] |
| 7.7 | mid range, `INA_IN_MID` | 261.6 mV | 0.250 V | PASS [V] |
| 7.8 | 100.4 kΩ | posts 5.0144 V; `INA_IN_HIGH` step 191.9 mV = 47.98 ±0.48 µA; absolute 527 mV | 49.94 µA | -3.9 % [V] |
| 7.9 | KP184 CR 50 Ω, high range | `INA_IN_LOW` 50.67 → 89.53 mV (expect 90.1); step 38.86 mV = 97.2 mA; KP184 0.096 A; posts 5.0144 → 5.0133 V | 100.3 mA | PASS [V] |
| 7.3 | `pump vmon` vs Keithley | low range 14.14 V vs 14.43 V (-2 %); high range 15.49 V | | PASS [V] |
| 7.3b | board, 5 V high, ISET 200 mA | 15.475 V (OUT+ +10.46 V); pump off 3.93 V; pump back on 4.10 V then 15.47 V | | [V] |
| 7.10 | `pump 0`, K1 closed | 50 Ω load: refused "K1 closed, 95 mA out (max 20)". 1 kΩ: accepted, posts 5.0138 V | refuse > 20 mA | PASS [V] |

## High current, 5 V, high range, KP184 CR (00:52-00:56)

ISET code 3966 (`CC_REF` 1.330 V). No-load `INA_IN_LOW` 50.58 mV. First run stopped at 1 A: the Riden limit was 200 mA (boot 7).

| Load | KP184 | Board | Posts |
|---|---|---|---|
| 20 Ω | 0.248 A | 246.1 mA | 5.0119 V |
| 10 Ω | 0.498 A | 498.4 mA | 5.0091 V |
| 5 Ω | 0.999 A, repeat 0.993 A | 999.1, 997.3 mA | 5.0037, 5.0039 V |
| 3.33 Ω | 1.508 A | 1504.3 mA | 4.9982 V |
| 2.5 Ω | 1.979 A, repeat 1.977 A | 1981.1, 1982.9 mA | 4.9930 V |
| 2.0 Ω | 2.455 A, repeat 2.460 A | 2462.3, 2466.5 mA | 4.9879, 4.9876 V |
| 1.67 Ω | 2.880 A | 2891.5 mA | 4.9831 V |
| 1.6 Ω | 3.065 A | 3070.8 mA | 4.9809 V |

- VLDO (board ADC) held 5.014-5.016 V. Posts sag ~10.6-10.7 mΩ × I [V].

**S7 done 2026-12-14.** Open: 7.8 -3.9 % (S14); pump margin at 15 V accepted.
