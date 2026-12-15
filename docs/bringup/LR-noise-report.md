# Low-range current noise: cause and fix (BetterSPICE model)

Date 2026-12-15. Bench data: F28 rows 28.33-28.37 (`F28-data/k1noise.txt`, `pumpnoise.txt`).
Work folder: `D:/BetterSPICE-temp/agents/lrnoise/`. Every number below is from BetterSPICE (`bspice ac` and
`bspice tran`, headless) unless marked bench. `[V]` verified, `[I]` inferred.

## 1. Verdict

- **Cause [V in model, I on the board]:** the LDO's own 1.24 V reference noise. The VLDO divider (R58 9.09 k over
  R62 787 || R59 1.87 k) gains it 17.4 times, so VLDO carries about 11 uV/rtHz. That voltage sits across the
  202 Ohm low-range path (20mR_OUT, 2R_OUT, R103) into the 47 uF U18 on OUT+, which holds OUT+ still above 17 Hz.
  The current through the shunt is VLDO noise / 202 Ohm. Flat with output voltage (fixed noise gain), gone at 0 V
  (LDO pinched off): both match the bench.
- **Not the CV loop.** The working idea (CV loop noise moves VLDO) is disproved: TLV9062, OPA990, DAC and divider
  together give 0.35-0.50 uA at 400 kSPS, not 3 uA. The LDO reference gives 2.8 uA.
- Note on the coordinator line "2.5 V reference path": the dominant source is the LDO's internal 1.24 V reference
  (U13, net COS_ADJ). The P2V5 rail (R46 47 M into VSENSE) is negligible.
- **Fix 1 (simplest, 2 added parts):** blend cap 4.7 uF from 20mR_OUT to the OPA990 input + 470 uF from 2R_OUT
  to GND. 3060 nA -> 100 nA at 400 kSPS, 52 nA at 10 kSPS. Meets <= 100 nA at every rate. Cost: LOW-range VSET steps settle in
  150-250 ms (as built 10-15 ms), 1.7 s with a 1000 uF DUT (damped ring, not a limit cycle). MID and HIGH stable.
- **Fix 2 (best result, 3 added parts):** Fix 1 with 1000 uF on 2R_OUT, plus 220 nF across R58. 93 nA at
  400 kSPS, 37 nA at 10 kSPS. Meets the plan at 400 kSPS and close at 100/50 kSPS. The plan at 10 kSPS and below
  (17.6 / 11.1 / 5.5 / 3.5 / 0.8 nA) is **not reachable** with value changes or added parts: the floor there is the
  CV loop's own TLV9062, DAC8551 and LDO-reference low-frequency noise reaching OUT+ (section 6).

## 2. Model

`gen.py` draws the circuit from the 2026-12-15 main board netlist, as fitted 12-13 (C39 1 nF, 3.3 nF on R45).
Wired, no net labels but rails (bspice-check PASS).

| Block | Model |
|---|---|
| U13 COS29752 | S4 macromodel (fast LDO loop, validated by the S4 bench oscillation matches), plus a 0 V source in series with its 1.24 V reference (VNREF) for noise injection |
| U15 TLV9062 | TI vendor model |
| U40 OPA990, DAC8551 out | generic op-amps (no vendor model in the library) |
| INA240 U29, U30 | ideal x20 stand-in for the AC runs (the TI model stops the DC solution); its noise added from the TI model's measured 40 nV/rtHz [V] |
| Q17, Q18 | on 1.6 mOhm / off 1 GOhm |
| Loads | 100 k on OUT+, DUT cap 0 / 100 / 1000 uF |

Noise is computed by injection: `bspice ac` gives the transfer from each source to the low-range shunt current,
linearized at the settled operating point (the run reports `V(INA200)` = 250.1 mV, the right state); each transfer
is weighted by the source density and summed in power. Boxcar averaging is applied exactly as the bench did it.

Source densities: LDO reference 0.64 uV/rtHz with two poles at 2.5 and 4 kHz (fitted to the bench spectrum; the
datasheet's 390 uVrms at 10 uF gives 0.6-0.8 uV/rtHz, so the amplitude agrees [I]); TLV9062 from its vendor model
(314 nV at 1 Hz to 11 nV at 100 kHz) plus divider thermal noise; OPA990 28 nV/rtHz; DAC8551 80 nV/rtHz; INA240
0.2 nA/rtHz.

## 3. Model vs bench (as built, 5 V, LOW, 100 k)

| Rate | 400k | 100k | 50k | 10k | 4k | 1k | 390 | 18 |
|---|---|---|---|---|---|---|---|---|
| Bench 28.37 (nA) | 3060 | 2940 | 2924 | 2745 | 2394 | 1886 | 827 | 48 |
| Model (nA) | 2864 | 2843 | 2828 | 2619 | 2177 | 1102 | 411 | 20 |
| Model / bench | 0.94 | 0.97 | 0.97 | 0.95 | 0.91 | 0.58 | 0.50 | 0.42 |

| Band (bench PSD, 28.36) | 0-0.5k | 0.5-1k | 1-2k | 2-4k | 4-8k | 8-16k | 16-32k | 32-64k |
|---|---|---|---|---|---|---|---|---|
| Bench nA/rtHz | 57 | 51 | 55 | 28.6 | 14.3 | 3.6 | 1.8 | 1.1 |
| Model nA/rtHz | 54 | 62 | 47 | 30 | 13 | 4.3 | 1.5 | 1.0 |

- Within 10 % from 400 to 4 kSPS, where 95 % of the power is [V].
- Below 1 kSPS the model is 1.7-2.4 times low: the real CV loop suppresses less below about 300 Hz than the model,
  or there is other low-frequency content (mains, the pot, drift) [I]. Fix numbers at 1 kSPS and below may be up to
  2.4 times optimistic; the bench-scaled column in section 5 shows that worst case.
- Mid range (forced, same load): model 69 uA rms at 400 kSPS, bench 111 uA [I, 0.6 times].
- The 16-64 kHz floor (1.0-1.8 nA/rtHz) is the CV loop electronics reaching VLDO through the fast LDO, which
  supports the fast-LDO picture.

## 4. Noise sources, ranked (as built, nA rms)

| Source | 400k | 10k | 1k | 390 |
|---|---|---|---|---|
| U13 LDO 1.24 V reference x 17.4 | 2822 | 2600 | 1076 | 389 |
| OPA990 OUT+ buffer (U40) | 327 | 86 | 45 | 19 |
| DAC8551 on VSET | 302 | 281 | 206 | 112 |
| TLV9062 CV amp + VSENSE divider | 180 | 130 | 108 | 69 |
| INA240 x20 (U30) | 86 | 14 | 4.5 | 2.8 |

The charge pump and buck were already ruled out on the bench (28.33, 28.35).

## 5. The two fixes

### Fix 1: simplest

| Part | Nets | Value | How | Function |
|---|---|---|---|---|
| Ct | 20mR_OUT (R101 pad 2 / R102 pad 1) to U40 in+ (R154 pad 2, U40 pin 3) | 4.7 uF X7R 25 V | added, air wire about 49 mm (S4 bodge (b)) | CV loop regulates 20mR_OUT above 3.4 Hz, OUT+ below |
| C2 | 2R_OUT (R102 pad 2 / R103 pad 1) to GND | 470 uF, 25 V, low ESR | added, stacked on R103 pad 1, short lead to GND | RC filter with the 2 Ohm shunt: 170 Hz corner ahead of the 200 Ohm |

BOM reuse: Ct = board part C116 (0603 4.7 uF) if it is rated 25 V; C2 = C11 (470 uF THT, 10 mm) [I: check its
voltage rating >= 25 V and ESR].

### Fix 2: best result

| Part | Nets | Value | How | Function |
|---|---|---|---|---|
| Ct | as Fix 1 | 4.7 uF | added, air wire | as Fix 1 |
| C2 | 2R_OUT to GND | 1000 uF (2 x C11 470 uF, or one 1000 uF 25 V) | added | 80 Hz filter |
| Cff58 | VLDO to COS_ADJ, across R58 | 220 nF (BOM C98 0603 220 nF) | stacked on R58 | cuts the LDO reference gain from 17.4 to 1 above 80 Hz |

### Before and after (nA rms, 5 V, LOW, 100 k)

| Rate | 400k | 100k | 50k | 10k | 4k | 1k | 390 | 18 |
|---|---|---|---|---|---|---|---|---|
| Plan | 111 | 55.5 | 39.2 | 17.6 | 11.1 | 5.5 | 3.5 | 0.8 |
| Bench as built | 3060 | 2940 | 2924 | 2745 | 2394 | 1886 | 827 | 48 |
| Model as built | 2864 | 2843 | 2828 | 2619 | 2177 | 1102 | 411 | 20 |
| Fix 1 model | 100 | 68 | 60 | 52 | 48 | 38 | 30 | 6 |
| Fix 1 bench-scaled | 107 | 70 | 62 | 55 | 53 | 65 | 60 | 14 |
| Fix 2 model | 93 | 56 | 47 | 37 | 35 | 29 | 25 | 6 |
| Fix 2 bench-scaled | 99 | 58 | 48 | 39 | 38 | 50 | 50 | 14 |

Bench-scaled = model times the as-built bench/model ratio of section 3 (worst case for the low rates).

Other options run, for reference:

| Option | 400k | 10k | 1k | Verdict |
|---|---|---|---|---|
| Cff58 220 nF alone | 1066 | 1060 | 988 | moves the noise to 100-300 Hz, fails |
| Ct 4.7 uF alone | 330 | 270 | 71 | 10 times better, fails above 1 kSPS |
| Cff58 220 nF + Ct | 248 | 221 | 82 | fails above 1 kSPS |
| More C on VLDO | no effect | | | the LDO's output impedance is low (fast loop) [I] |
| Cap across R103 | | | | only filters the reading (same as averaging), not a fix |

### Sensitivity

| Case | 400k | 10k | 1k | 390 |
|---|---|---|---|---|
| Fix 1, DAC8551 at 250 nV/rtHz (datasheet curve 100-350) | 114 | 76 | 65 | 58 |
| Fix 2, DAC8551 at 250 nV/rtHz | 104 | 60 | 55 | 51 |
| Fix 1, C2 ESR 0.3 Ohm instead of 0.05 (all 8 rates: 106 / 76 / 69 / 60 / 51 / 37 / 29 / 6) | 106 | 60 | 37 | 29 |

A plain electrolytic (ESR 0.3 Ohm) loses about 10 % against a low-ESR one. Fix 1 then sits 6 % over 100 nA at
400 kSPS only.

### Stability and settling (VSET step 5.0 -> 5.1 V, 100 k load, `bspice tran` from the settled state)

Cells: settle to 1 mV (1 % of the step) / to 10 mV / overshoot. Every case is stable: none ends in a limit
cycle (last 10 ms under 0.3 mV pp, the 1000 uF LOW cases checked over 2 s).

| Range, DUT cap | As built | Fix 1 | Fix 2 |
|---|---|---|---|
| LOW, none | 14 ms / 7 ms / 0 | 147 ms / 63 ms / 13 mV | 148 ms / 69 ms / 14 mV |
| LOW, 100 uF | 9 ms / 6 ms / 0 | 198 ms / 151 ms / 25 mV | 252 ms / 154 ms / 27 mV |
| LOW, 1000 uF | 73 ms / 38 ms / 38 mV | 1.74 s / 0.99 s / 53 mV | 1.74 s / 1.00 s / 54 mV |
| MID, none | 15 ms / 7 ms / 0 | 42 ms / 8 ms / 1 mV | 76 ms / 9 ms / 3 mV |
| MID, 100 uF | 15 ms / 7 ms / 0 | 51 ms / 8 ms / 2 mV | 81 ms / 10 ms / 3 mV |
| MID, 1000 uF | 15 ms / 7 ms / 0 | 94 ms / 11 ms / 4 mV | 108 ms / 12 ms / 6 mV |
| HIGH, none / 100 uF / 1000 uF | 15 ms / 7 ms / 0 | 15 ms / 7 ms / 0 | 15 ms / 7 ms / 0 |

- **The cost is LOW settling.** The blend makes the slow path a pure integral (S4 section 4.4): LOW settles in
  150-250 ms instead of 10-15 ms, and with 1000 uF it rings (damping about 0.24, period about 0.7 s, 53 mV on a
  100 mV step) and takes 1.7 s to 1 mV. This matches the S4 blend table (3.4 Hz corner: damping 0.24 at 1000 uF).
- MID gets a slow 1-6 mV tail (to 10 mV in 8-12 ms, unchanged in practice). HIGH is unchanged.
- The S4 LOW oscillation fix (C39 1 nF, 3.3 nF on R45) stays fitted in both fixes; no oscillation in any case.
- Trade options, not simulated here [I]: Ct 15 uF (1 Hz blend) raises the 1000 uF damping to about 0.43 but no-DUT
  LOW settling grows to about 0.7 s (S4 table). Firmware can hide most of it: make every VSET change in MID and drop
  to LOW once settled (the auto-range already moves to LOW only at low current).
- AUTO range not simulated (section 7).

## 6. Why the plan is not reachable below 10 kSPS

After Fix 2 the rest (10 kSPS: LDO 27, DAC 16, TLV 14, INA 14 nA) comes in below about 80 Hz, where the CV loop
itself sets OUT+: any noise on VSET, VSENSE or the LDO reference moves OUT+, and the 47 uF U18 and the 100 k turn
that into real current through the shunt. The plan's 17.6 nA at 10 kSPS is the INA240 white noise alone; it leaves
no room for the source's own noise. To get there would take a quieter LDO (a part swap: a pin-compatible LT1764A-class
LDO cut the reference term from 27 to 6 nA in the model, unverified pinout and loop), a quieter CV amp than
TLV9062, and a filtered VSET (DAC side RC, a lifted R49 pad). Even then the model floor is about 21 nA at 10 kSPS.
Not recommended before the deadline.

## 7. Not verified

- The LDO reference density and its 2.5 / 4 kHz roll-off are fitted to the bench, not measured on U13 [I]. A
  slower LDO loop would also fit the spectrum, but it made the LOW CV loop oscillate in the model, which the bench
  does not show, so the fast S4 macromodel was kept (same finding as S4 section 2).
- `bspice noise` could not be used: it linearizes at ngspice's 10 us fallback state for this circuit without a
  warning (BetterSPICE gap: `noise` is not given the found DC state). The AC injection method was used instead.
- DAC8551 noise at our code and reference: 80 nV/rtHz assumed, datasheet curve 100-350 nV/rtHz at mid-scale.
- AUTO range was not simulated (FETs modelled as fixed resistors). C2 adds one effect there: in LOW, 2R_OUT sits
  I x 200 Ohm above OUT+ (up to about 90 mV at the 0.44 mA trip). When Q18 closes, C2 shares that with U18 and
  OUT+ steps up by up to about 80 mV (Fix 1) or 85 mV (Fix 2) before the loop pulls it back [I].
- In MID and HIGH, C2 is on OUT+ (Q18 on): 517 or 1047 uF of output capacitance before K1. A DUT short draws that
  charge unlimited by the current limit (0.06 J / 0.12 J at 15 V) [I].
- The 0 V case (0.47 uA bench) was not run: the LDO is off there, the reference has no path [I].
- U14 47 uF IS on VLDO (via R35 0R, netlist 2026-12-15) [V]; the "only 220 nF on VLDO" note in 28.36 is C98.

## 8. Bench check (owner, a few points)

1. Fit Ct (air wire 20mR_OUT to R154 pad 2). 5 V, LOW, 100 k, Keithley on the posts: `log` rms. Expect about
   0.3 uA (from 3.1).
2. Add C2 470 uF on 2R_OUT. Same test. Expect about 0.1 uA at 400 kSPS; rerun the 28.37 averaging table.
3. VSET step 5.0 -> 5.1 V in LOW: settles in about 150 ms (as built about 15 ms). MID and HIGH steps: no ringing on
   the scope. If a 1000 uF cap is at hand: LOW step rings once (about 50 mV) and settles in under 2 s.
4. AUTO through the LOW/MID trip with 100 k: OUT+ bump under 100 mV.
5. Fix 2 only if step 2 reads over 100 nA: add Cff58 220 nF on R58 and a second 470 uF.

## 9. Files

- `D:/BetterSPICE-temp/agents/lrnoise/base.bsc` as built, `v3.bsc` Fix 1, `v4.bsc` Fix 2 (drawn, bspice-check PASS).
- `gen.py` circuit generator, `acnz.py` noise by injection, `recomb.py` sensitivity, `trn.py` step test,
  `*.acnz.json` transfers, `fix*.txt` noise results, `trn_all.txt` (fixes), `trn_ab.txt` (as built and 2 s runs),
  `trn_long.txt` raw step results.
- Generic substitutions: OPA990 and DAC8551 output as generic op-amps, INA240 as an ideal x20 (noise added
  separately), Q17/Q18 as resistors, VPRE fixed at 8 V.

STATUS: DONE
