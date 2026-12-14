# S4 run log: CV, no load, K1 open, 2026-12-13

Firmware: `vout <V>` (law VSET = 0.159824 x OUT+ + 8.501 mV, ramp 1 V/ms at OUT+), `iset ma <mA>`. Uncalibrated.
Setup: `en lmr 1`, `iset ma 20` (code 173), `en cos 1`. OUT+ read at U18 (47 uF) pin 1. Sweep cut to a few points (owner rule).

| Step | Setting | OUT+ | Expect | Result |
|---|---|---|---|---|
| 4.1 | `vout 1` (code 4413) | 1.065 V | 1.000 V ±0.15 V | PASS (+65 mV) |
| 4.2a | `vout 5`, first try | 67 mV | 5 V | firmware: PG_LMR dipped 9 ms as VPRE tracking lifted, the PG rule turned EN_COS off. Rule changed to a logged note, reflashed |
| 4.2 | `vout 5` | 5.138 V | 5.000 V ±0.15 V | PASS (+138 mV). With 4.1: gain about +1.8 %, offset about +47 mV, uncalibrated. Not yet explained (0.1 % divider) |
| 4.3 | `VPRE`, scope C35, `vout 5` | 124-127 Hz sawtooth 5.15-6.45 V, avg 5.67 V | ~5.4 V steady | **FAIL: VPRE limit cycle.** PG_LMR toggles with it. OUT+ held (LDO rejects it) |
| 4.3a | `SW`, L4 U12 side | ~210 us burst at 1.05 MHz every ~8 ms, irregular pulse widths; then both FETs off (SW floats at VPRE) | continuous 1.1 MHz | buck shuts down after each burst |
| 4.3b | `FB_LM`, U12 pin 7 | during the burst ~0.79 V with a growing oscillation; then jumps to 1.056 V (132 % of 0.8 V) and stays while VPRE drains | 0.8 V steady | [I] tracking injection (U16, R69 100 k, C43 47 pF, R68 4.7 k, D11, R54) drops out as the loop oscillates; FB = VPRE/6 → buck overvoltage stop; restarts when the integrator winds back. C43 is already the 47 pF CS asked for. Fix to be found in simulation, no bodge yet |

## 4.3 root cause found (2026-12-13)

The VPRE sawtooth was not the buck. VLDO itself cycled (1 V out: 0.42-1.65 V, 150 Hz; 5 V out: 4.0-5.93 V, 125 Hz).
CV_OUT (U15.1) sat at its rail and held COS_ADJ above the LDO reference, so U13 delivered nothing for ~8 ms per cycle.
VPRE only followed VLDO + 0.4 V. Foldback (C45) stayed at 0 V. ISET 200 mA made no difference. A 91 uF electrolytic
on VPRE did not help (removed).

Cause: the CV loop senses OUT+, and OUT+ hangs off VLDO through the range shunts R101 20 mR + R102 2 R + R103 200 R.
With CHRG_PWM held low the bypass FETs (Q17, Q18) never turn on, so the CV loop sees VLDO through 202 R x U18 47 uF
= 9.5 ms. The simulation campaign always had the range FETs on (R_RNG 4 mR), so it never showed this.

Proof (new ChargePump module: TIM11 PWM on CHRG_PWM, 250 kHz 15 %; `pump`, `range auto|high|low`):

| Range | VLDO at vout 1 | VLDO at vout 5 |
|---|---|---|
| bypass FETs off (as before) | 0.42-1.65 V, 150 Hz | 4.0-5.93 V, 125 Hz |
| `range high` (both bypasses on) | 0.996 V, 35 mV pp | 4.960 V, 45 mV pp |
| `range low` (both off, pump on) | | 3.97-5.1 V, 130 Hz again |

Open [I] at the time: the low range (light loads, auto range) still oscillated. FIXED on the bench 12-13 by the CV-loop and VPRE caps: RESULTS.md S4 fix-b and the sweeps below.

## 4.4 Fix found in the model (2026-12-13, overnight)

- Fix: C39 (CV integrator, between R55 and the D12 cathode) 100 pF -> 1 nF (board part C696907), and 3.3 nF C0G (C342822) or 4.7 nF X7R 25 V (C36911353) stacked on R45 (VSENSE to the OUT+_BUF side). No wire, no new pad. Both 0402 on top [V, EasyEDA read].
- Model: stable LOW, MID, HIGH, AUTO, 1 V to 15 V, DUT 0 to 1000 uF. 2.9 A step 55 mV / 37 us. Range change +31 / -5 mV. VSET steps now settle in about 15 ms. LOW 1000 uF phase margin 35 to 42 deg.
- Full report: S4-cv-range-fix-report.md, PDF reports/BetterSPICE_PowerAnalyzer_CV-Loop-Range-Oscillation-Fix.pdf. Bench checks in its section 10 [HW].
- Interim without parts: `range mid` in firmware (built, not flashed).

## Bench fix and final S4 results (added 2026-12-14, results rebuild)

Times local. Ripple in mV pp on `VLDO`, ranges high / auto / low, no load, K1 open. Captures: `S4-data/`.

| Step | Board state | Measured | Result | Status |
|---|---|---|---|---|
| fix-a | pump FET (Q19) 2N7002 → AO3400A, 17:12 | 5 V: high 4.972 V 20 mV pp (was 45); auto 4.78-5.76 V at 201 Hz; low 3.97-5.93 V at 128 Hz | high cleaner, no fix [V] | superseded |
| fix-b | + CV integrator cap (C39) 100 pF → 1 nF, + 3.3 nF C0G on the VSENSE resistor (R45), 17:23 | 5 V: 4.956 / 4.970 / 4.970 V, 27 / 34 / 34 mV pp. 1 V: 28 / 32 / 31. 10 V: high 111-114 (1 kHz), auto 0.40-0.457 V pp 117-145 Hz, low 0.44 V pp. 15 V: high 171, auto 0.74 V pp 87 Hz, low 0.45 V pp | PASS 1-5 V, FAIL 10-15 V [V] | superseded |
| fix-b | same, 5 V at 10 mV/div, 17:31-17:34 | 31 / 36 / 26; low 22-26 at 250 kHz (pump) | PASS [V] | superseded |
| fix-c | + 91 µF 0.35 Ω electrolytic + 2 × 22 µF ceramic on `VPRE`, 21:38 | 10 V: 19 / 29 / 29. 15 V AC 1x: 11 / 26 / 26 at 250 kHz | PASS [V] | superseded by sweeps |
| sweep AC | 21:46 | 1 V 13/17/18; 5 V 13/20/21; 10 V 12/21/21; 15 V 12/27/27 | PASS [V] | superseded |
| step | low and auto, 10 → 9 V, 15 → 13.5 V, 21:47 | no cycling; 20-26 mV pp after 1 s | PASS [V] | LATEST |
| sweep DC | DC 10x, 21:50 | 1 V 16/21/21; 5 V 16/25/24; 10 V 17/28/28; 15 V ~138/141/136 (scope floor) | PASS [V] | superseded |
| 15.4 V | `CFG_VOUT_MAX_MV` build, 21:54 | `vout 15.4`: 15.324 / 15.344 / 15.344 V. `vset raw 64950`: 15.373 / 15.391 / 15.393 V | PASS [V]. AC ripple not read | LATEST |
| MCU | MCU killed by accident, replaced by the owner, latest build reflashed, ~22:25 | | | |
| sweep DC | after MCU swap, 22:28 | 1 V 19/24/24 at 1.0046/1.0042/1.0042 V; 5 V 17/26/26 at 4.9827/4.9973/4.9973 V; 10 V 19/30/29 at 9.9834/10.0000/9.9998 V; 15 V 141/149/146 at 14.937/14.956/14.956 V | PASS [V] | LATEST |
| 4.4 | Keithley on `VLDO`, high range, 0-15 V in 0.5 V, 22:36 | fit 1-15 V: gain 0.999686, offset +15.38 mV, max residual 4.91 mV; bows to ~+15 mV mid-range, +6 mV at 15 V (15.00576 V) | PASS, limit 5 mV [V] | LATEST |
| 4.5 | `vset raw 65535` | 15.5935 V | PASS (15.31-15.71) [V] | LATEST |
| 4.6 | `vout 0` | 70.09 mV (sweep start 70.57 mV) | FAIL (≤ 30 mV); owner: not a big deal, parked [V] | LATEST |
| 4.3k | Keithley `VLDO` − `VPRE`, 0-15 V, 22:40 | 0-4 V: -4.7308 to -0.7865 V (VPRE floor ~4.80 V). 4.5-15 V: -0.3976 to -0.3994 V | PASS [V] | LATEST |
| 4.7 | `VPRE` ripple at 15 V, AC 1x, 22:42 | 7.7 mV pp at 1 µs/div; 12.7 mV pp at 2 ms/div | PASS [V] | LATEST |

- 4.1 (1.065 V) and 4.2 (5.138 V) meter readings are superseded by the Keithley sweep 4.4.
- Scope DC reads ~60 mV low at 15 V (14.94 V vs Keithley 15.006 V). Use the Keithley for DC.
- Inductor squeal heard at 10-15 V after fix-b; not reported after fix-c [I].
- Unidentified: the owner said he did "the 1 resitor change, the cap on top of the resistor and the mlcc + electrolytic". The resistor is not identified in the evidence.
- Model parts not fitted: R42 1 k, C43 220 pF, R61 82 k, C99 10 nF, C101 1 nF, 3.3 nF on R50 [M].

**S4 done 2026-12-13.** Open: 4.6 minimum output 70 mV.
