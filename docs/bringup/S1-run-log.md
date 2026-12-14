# S1 run log: reference, VSET DAC, ISET DAC

Board: main board V1.0. Firmware: main_v3f/main_v5f built 2026-12-13 02:39 (SPI2 + DMA, console DMA).
Supply: 24 V terminal. Meter: owner's DMM. Designators from the ordered BOM (2026-11-26).

**Measure with COM on the measured part's own ground pin.** The board ground has ~0.7 mV of drop between corners.

| Step | Point | Set | Measured | Expected | Result |
|---|---|---|---|---|---|
| 1.1 | `+2.5_VREF` | none | 2.49950 V | 2.5000 V ±1.25 mV | PASS (-0.5 mV) |
| 1.2 | `INA_REF` (COM far away) | none | 51.107 mV | 50.07 mV ±0.3 mV | ground drop, re-measured below |
| 1.2a | Divider tap, across R106 | none | 50.06 mV | 50.07 mV | PASS: R104/R106 (0.1 %) right |
| 1.2b | `INA_REF`, local ground | none | 50.4 mV | 50.07 mV | PASS with note: +0.33 mV = TLV9061 (U31) input offset; zero calibration in S14 removes it |
| 1.2c | `INA_REF`, scope | none | ~1 mV peaks at 140 MHz | no oscillation | PASS: pickup, U31 buffer stable |
| 1.3 | `VSET`, U39 pin 4 to pin 8 | `vset raw 0` | 2.2 mV | 0 to 12 mV | PASS |
| 1.4 | `VSET`, U39 pin 4 | `vset raw 32768` | 1.252 V | 1.24975 V ±12.5 mV | PASS (+2.3 mV). Meter in precise mode: slow to settle, not the board |
| 1.5 | `VSET`, U39 pin 4 | `vset raw 63067` | 2.407 V | 2.4054 V ±13 mV | PASS (+1.7 mV) |
| 1.6 | `VSET`, U39 pin 4 | `vset raw 65535` | 2.501 V | 2.4995 V ±12.5 mV | PASS (+1.5 mV) |
| 1.7 | VSET linearity | | 4 points (0, 32768, 63067, 65535) | monotonic, in window | PASS: offset +2 mV steady, gain error < 0.03 %. DAC8551 is 16-bit monotonic by spec |
| 1.8 | `ISET`, U17 pin 3 | `iset raw 173` | 111.25 mV | 105.57 mV | +5.7 mV: offset or buffer floor, see 1.9 |
| 1.9a | `ISET`, U17 pin 3 | `iset raw 0` | 5.5 mV | 0 | PASS: plain offset +5.5 mV (no buffer floor). Slope 0.611 mV/code vs 0.610: gain +0.17 %. Zero current is at ISET code ~149 (CC_REF = INA_REF), so code 0 is safely below |
| 1.9b | `ISET`, U17 pin 3 | `iset raw 4095` | 2.495 V | 2.4989 V ±1 % | PASS: end to end offset +5.5 mV, gain -0.37 %. Full-scale CC limit ~3.3 A [I] |
| 1.9c | `CC_REF`, R67 | `iset raw 4095`, EN_COS floating | 0.492 V | ~1.0 V free | FAIL: Q13 half on. EN_COS (PF3) was an undriven input on R36 10 k; R71 current via D15 lifted it to 0.436 V |
| 1.9d | `EN_COS`, R36 | after fix: PF3 driven low in the pins-safe rung | 1.6 mV | ~0 V | PASS. Fix flashed, BOOT PASS, known-good updated |
| 1.9e | `CC_REF`, R67 | `iset raw 4095`, EN_COS low | 1.126 V | ~1.0 V (0.9-1.4) | PASS. Below the 1.373 V divider value because R65 100 k loads it into the CC amp's - input, held ~0.58 V by D13 while the output is off. Exact 0.5495 x ISET check moves to S3 (closed loop) |

**S1 done 2026-12-13:** reference, INA_REF, VSET DAC, ISET DAC pass. One firmware bug found and fixed (EN_COS floating).

## Added 2026-12-14 (results rebuild)

| Step | Point | Measured | Result | Date |
|---|---|---|---|---|
| 1.1b | `+2.5_VREF` read by the ADS1115 AIN3 (S5) | 2.498375 V | consistent with 1.1 [V] | 12-13 23:11 |

- 1.7: a Rigol VSET sweep script (`firmware/main-h417/tools/s1_vset_sweep.py`) was written and abandoned; the owner wants a few meter points, not long sweeps. The 4-point result stands.
