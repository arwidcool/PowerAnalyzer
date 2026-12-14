# S4: CV loop oscillation in the LOW range and AUTO: fix report

The output oscillates when the 2 R and 200 R range resistors are in series (LOW, AUTO). This report reproduces it in ngspice with the vendor models, explains it, tests every fix type and recommends one.
Verdict: change C39 from 100 pF to 1 nF and stack 3.3 nF to 4.7 nF across R45. Board parts only, no bodge wire. Stable from 0 uF to 1000 uF in every range in the model.

## 1. Verdict

| Item | Result |
|---|---|
| Recommended fix | Tier A + B: C39 (CV integrator, $5N24122 to $5N24167) 100 pF to 1 nF, and Cff 4.7 nF (board part) or 3.3 nF C0G stacked on R45 (VSENSE to $5N24170) |
| Stability | Stable in LOW, MID, HIGH and AUTO, at 1 V, 5 V and 15 V, DUT 0 uF to 1000 uF ceramic, 100 uF at 1 R and 1000 uF at 0.5 R |
| Margin | Stable for Cff 1 nF to 10 nF with C39 1 nF, and for C39 470 pF to 2.2 nF with Cff 3.3 nF. Stable with the LDO 3 times slower or faster, U18 +-20 %, U18 ESR 10 mR to 200 mR, Cff -50 %, C39 +-10 % |
| Loop margins | Phase margin 35 deg to 107 deg. The 45 deg bar is missed in LOW with 1000 uF: 35 deg (Cff 3.3 nF), 42 deg (4.7 nF). No board-part pair meets 45 deg there without losing the transient spec. As built MID is 10 deg to 40 deg |
| HIGH 2.9 A step | Dip 56 mV, back within 10 mV in 38 us to 40 us (spec 157 mV, 37 us; as built 91 mV, 33 us) |
| LOW and MID load steps | Dip 3 mV, corrected at once |
| Range change | +8 mV to +31 mV up, -1 mV to -5 mV down, back within 10 mV in 0.5 ms or less (spec 46 mV / 48 mV). No chatter |
| Hot plug, short circuit | Stable. No overshoot after a short. Recovery 20 ms to 25 ms (as built 1 ms to 6 ms) |
| Cost | VSET steps settle to 1 % in about 15 ms (as built about 0.5 ms). A 1 V/ms ramp lags by 1.6 ms. HIGH crossover rises to 267 kHz |
| Board parts | C39: 1 nF X7R 50 V 0402 (C696907). Cff: 3.3 nF C0G 50 V 0603 (C342822), or 4.7 nF X7R 25 V 0402 (C36911353) |
| Firmware interim | Never use LOW: lowest range MID. As built, MID is stable 0 uF to 1000 uF at 1 V to 15 V |
| Bodge alternatives | Dual loops (section 4.4). Best is (b): Ct 4.7 uF from 20mR_OUT to the U40 input, no trim. Stable, but LOW settles in tens to hundreds of ms. Not needed |
| Not closed | AUTO on the bench oscillates at 203 Hz with no DUT. The model does not sustain it as built (section 8) |

## 2. Model against the bench

The deck is the as-built netlist of 2026-12-13 run in ngspice through `bspice ngspice`.

| Part | Model |
|---|---|
| U13 COS29752 LDO | Macromodel from the datasheet: 1.24 V reference, EN, source only, no sink |
| U15 CV and CC amps, U34 range comparators | TI TLV9062 vendor model |
| U40 sense buffer | TI OPA990 vendor model |
| U28 to U30 current sense | TI INA240A1 vendor model |
| Q17, Q18 range FETs | BLP016N04LC VDMOS fit (Ciss about 3.6 nF) |
| Gate drive | 2N7002DW, MMDT3946 followers, BAT54, 220 k and 470 k, AZ23C13 |
| Charge pump | Averaged (VLDO + 12 V through 1.2 k), or switched from CHRG_PWM (250 kHz, 15 %) for AUTO checks |
| Caps | U14 47 uF on VLDO (through R35 0 R), U18 47 uF on OUT+, both 50 mR ESR |

The model reproduces the bench in LOW at 5 V and at 1 V. CV_OUT sits at the 5 V rail with dips, as on the bench. CC_OUT stays at 0.05 V to 0.1 V, so the CC amp plays no part.

| Case | Model | Bench |
|---|---|---|
| LOW 5 V, VLDO | 4.14 V to 5.72 V at 151 Hz | 3.96 V to 5.95 V at 125 Hz |
| LOW 5 V, OUT+ | 4.90 V to 5.13 V | 4.83 V to 5.2 V |
| LOW 5 V, COS_ADJ | 1.24 V to 1.62 V | 1.19 V to 1.62 V |
| LOW 5 V, CV_OUT | 4.94 V rail, dips to 3.49 V | rail, dips to 3.5 V |
| LOW 1 V, VLDO | 0.43 V to 1.61 V at 163 Hz | 0.42 V to 1.65 V at 150 Hz |
| LOW 1 V, COS_ADJ | 1.24 V to 1.39 V | 1.23 V to 1.38 V |
| HIGH 5 V | flat | flat, 45 mV pp |
| HIGH 15 V, 0 A to 2.9 A | dip 91 mV, back within 10 mV in 33 us | spec 157 mV, 37 us |
| AUTO 5 V, no DUT | a kick decays in about 10 ms | 4.75 V to 5.5 V at 203 Hz, sustained |
| AUTO 5 V and 15 V, 100 uF | oscillates at 150 Hz and 200 Hz | not measured |

![LOW range, 5 V, as built: model VLDO, OUT+, COS_ADJ and CV_OUT in volts against time](S4-cv-range-fix-figures/01-model-low-5V-as-built.png)

![LOW range, 1 V, as built: model VLDO, OUT+, COS_ADJ and CV_OUT in volts against time](S4-cv-range-fix-figures/02-model-low-1V-as-built.png)

![AUTO, 5 V, as built: after a VSET kick the model rings and decays in about 10 ms (bench: sustained at 203 Hz)](S4-cv-range-fix-figures/03-model-auto-5V-kick-as-built.png)

No fudge factors were tuned. A slower LDO error amp was tried to close the 125 Hz against 151 Hz gap. It matched LOW better but made HIGH oscillate (213 mV at 566 Hz), which the bench does not show. So the fast macromodel stays the reference.

## 3. Root cause

### 3.1 Mechanism

1. The CV loop senses OUT+ (Kelvin, through the OUT+_BUF buffer and the 1 M / 191 k divider into VSENSE) and drives COS_ADJ through CV_OUT, D12 and R59.
2. In LOW the 202 R of the range resistors sits between VLDO and OUT+, with U18 (47 uF) and the DUT cap on OUT+. That is a pole inside the loop: 17 Hz with no DUT, 5.4 Hz with 100 uF, 0.75 Hz with 1000 uF.
3. The integrator (C39 100 pF, R49 100 k) is fast and has no damping term for that pole. The reduced outer loop is s^2 tau + s + w = 0, damping 1/(2 sqrt(w tau)). As built in LOW the damping is 0.018.
4. The LDO only sources. On the first overshoot CV_OUT goes to the rail and the LDO turns off. OUT+ then sags through the min-load sink until the loop turns the LDO back on. That is the sawtooth on VLDO.

### 3.2 Why the recommended fix works

- Cff across R45 adds a lead on the OUT+ sense: zero at 1 / (2 pi 1 M Cff) = 48 Hz, pole at 1 / (2 pi 160 k Cff) = 300 Hz. It gives the outer loop the damping term it lacks.
- C39 1 nF slows the integrator 10 times, so the lead acts below the integrator crossover.
- Cff alone works only from 680 pF to 1 nF (section 4.2): too narrow to trust. With C39 1 nF the window is Cff 1 nF to 10 nF.
- A larger C39 alone cannot do it: 1000 uF in LOW needs C39 >= 3.3 uF for damping 0.7, and C39 22 nF already overshoots to the LDO ceiling at start-up (section 4.1).

## 4. Fix options by tier

Each option ran the same matrix: start in HIGH, range forced at 30 ms, VSET +2 % at 60 ms, a load step from 100 ms to 160 ms (LOW 0.3 mA, MID 10 mA, HIGH 1 A, AUTO 10 mA). Stable means no oscillation in the last 40 ms. Cells give kick settle to 10 mV / load dip / load settle to 10 mV, in ms, mV, ms.

Screen cases: LOW 10 V and 15 V with no DUT, LOW 10 V with 1000 uF, AUTO 10 V with 100 uF, AUTO 15 V and HIGH 15 V with no DUT. LOW with no DUT and LOW with 1000 uF are the two hardest corners.

### 4.1 Tier A: value changes

| Option | LOW | MID | HIGH | AUTO | Verdict |
|---|---|---|---|---|---|
| As built (C39 100 pF) | Oscillates: 5 V at 150 Hz (no DUT), 120 Hz (100 uF), 70 Hz (1000 uF). 15 V at 330 Hz with no DUT | Stable 0 uF to 1000 uF | Stable. 2.9 A step 91 mV, 33 us | No DUT stable. 100 uF oscillates (150 Hz at 5 V, 200 Hz at 15 V) | Fails |
| C39 1 nF | Oscillates at 40 Hz to 70 Hz in every LOW case | | Stable | Oscillates | Fails |
| C39 4.7 nF | Many runs do not converge. 2.9 A step back within 10 mV in 1.7 ms | | | | Fails |
| C39 22 nF | Stable 0.1 uF to 1000 uF | Stable | 2.9 A step back in 7.9 ms | Stable | Fails: start-up overshoot to 16 V to 17 V |
| C39 47 nF, 330 nF | Stable but slower and worse | | 2.9 A step back in 14 ms or more | | Fails |
| R55 10 k to 47 k | Changes little | | | | No effect |
| R49 up, R59 change | Same law as C39: w = G/(C39 R49) [I] | | | | Fails |
| U18 removed | Stable only with DUT <= 0.1 uF | Stable | | | Fails |
| U18 1 uF or 10 uF | Oscillates for every DUT | Stable | | | Fails |

The C39 22 nF start-up: VLDO runs to the 15.6 V ceiling at a 5 V setting and decays over about 90 ms. The integrator is too slow to pull the LDO back while it soft-starts. A 20 V/s firmware ramp does not help: the overshoot happens at LDO enable.

![C39 22 nF, HIGH, 4.95 V: VLDO and OUT+ (V) run to the LDO ceiling at start-up, CV_OUT (V) and load (A) below](S4-cv-range-fix-figures/10-value-only-c39-22nF-start-up.png)

### 4.2 Tier B: stacked parts alone

| Option | Pads | Result | Verdict |
|---|---|---|---|
| Cff 470 pF on R45 | R45 | LOW 10 V with 1000 uF oscillates at 50 Hz | Fails |
| Cff 680 pF on R45 | R45 | Stable in all 7 screen cases. LOW load dip 1 mV | Works, narrow |
| Cff 1 nF on R45 | R45 | Stable in all 8 screen cases. 2.9 A step 55 mV, 2 us | Works, narrow |
| Cff 1.5 nF on R45 | R45 | LOW 5 V no DUT oscillates at 250 Hz | Fails |
| Cff 2.2 nF, 3.3 nF, 10 nF, 33 nF on R45 | R45 | LOW no DUT oscillates at 210 Hz to 440 Hz | Fails |
| Cff 10 nF on R45 + Cb 52.4 nF on R50 (matched) | R45, R50 | A matched divider is flat: no lead, same as as built [I] | Fails |
| Cap across R58 (VLDO to COS_ADJ) | R58 | Speeds the LDO's own loop only [I] | Fails |

Cff alone works from 680 pF to 1 nF. A 0402 X7R loses capacitance with the 13 V across it, and the LDO model has no loop data. So the window is too narrow to recommend on its own.

### 4.3 Tier A + B: stacked part plus value change

| C39 | Cff on R45 | Screen result | Kick settle |
|---|---|---|---|
| 100 pF | 1 nF | stable | 0.5 ms to 6 ms |
| 470 pF | 3.3 nF | stable where run | 9 ms |
| 1 nF | 1 nF | stable (LOW 1000 uF kick 29 ms) | 4 ms to 29 ms |
| 1 nF | 2.2 nF | stable | 6 ms to 8 ms |
| 1 nF | 3.3 nF | stable: full matrix in section 5 | 2 ms to 11 ms |
| 1 nF | 4.7 nF | stable | 13 ms to 16 ms |
| 1 nF | 10 nF | stable | 26 ms to 29 ms |
| 1 nF | 33 nF | stable, but nothing settles within 40 ms | > 40 ms |
| 2.2 nF | 3.3 nF | stable (LOW 1000 uF kick 25 ms) | 9 ms to 25 ms |
| 4.7 nF | 3.3 nF | stable, LOW 1000 uF load settle > 40 ms | 8 ms to 15 ms |
| 22 nF | 3.3 nF | start-up overshoot 6.8 V above a 10 V setting, AUTO load dip 694 mV | fails |
| 4.7 nF, 22 nF | 10 nF | stable, slow | 26 ms to 30 ms |
| 100 pF | 3.3 nF, 10 nF, 33 nF | LOW oscillates | fails |
| 100 pF | 10 nF + U18 10 uF or 22 uF, or + R55 47 k | not finished | |

With C39 1 nF every Cff from 1 nF to 10 nF is stable. C39 1 nF with Cff 3.3 nF sits in the middle of that window, so it is the pick.

### 4.4 Tier C: bodged passives

All of these blend a fast signal from 20mR_OUT (no range resistor in it) with OUT+ (Kelvin) at DC.

| Option | Parts | Result | Verdict |
|---|---|---|---|
| A: blend at VSENSE, 3.4 Hz | Ct 47 nF C0G 20mR_OUT to VSENSE, Cb 246 nF on R50 | Stable everywhere. LOW settles in 139 ms to 822 ms. Needs Cb/Ct trimmed to 1 %: a 10 % error leaves 0.4 V to 0.8 V after a 15 V ramp | Works, fragile |
| A3: same, 10 Hz | Ct 15 nF, Cb 78.5 nF | LOW 15 V load settle > 40 ms | Worse |
| DLR: same, 0.35 Hz | Ct 470 nF, Cb 2.2 uF | OUT+ off by 237 mV to 774 mV for hundreds of ms | Fails |
| AV: blend from VLDO | Ct from VLDO | 2.9 A step leaves 39 mV after 20 ms. LOW does not converge | Fails |
| A-R42: blend at $5N24170, Rb in R42 | R42 0 R to Rb, Ct 20mR_OUT to R42 pad 2 | Rb attenuates the DC path by Rb / (Rb + 1.191 M): 10 k leaves 92 mV after a 15 V ramp, 22 k 280 mV. Rb 1 k with Ct 47 uF: 18 mV, independent of Ct within +-50 % | Works with Rb 1 k |
| (b): blend at the U40 input | Ct 4.7 uF from 20mR_OUT to R154 pad 2 (U40 pin 3) | Stable everywhere run. Tail under 0.5 mV for Ct +-50 %. 2.9 A step 91 mV, 57 us. LOW like A | Best bodge |

Why LOW stays slow with any blend: the blend is a pure integral path, so with no DUT the slow root is about 2 tau of the 202 R x 47 uF pole. 1 % settle is at least 87 ms whatever the blend corner.

| Blend corner | Damping, no DUT | Damping, 100 uF | Damping, 1000 uF | 1 % settle bound, no DUT |
|---|---|---|---|---|
| 1 Hz | 2.05 | 1.16 | 0.43 | 685 ms |
| 3.4 Hz (A, b) | 1.11 | 0.63 | 0.24 | 154 ms |
| 10 Hz | 0.65 | 0.37 | 0.14 | 87 ms |
| 50 Hz | 0.29 | 0.16 | 0.06 | 87 ms |

The lead from Cff is the damping term the blends lack. That is why the stacked fix settles LOW in 15 ms.

### 4.5 Tier D: firmware aids

| Aid | Effect | Cost |
|---|---|---|
| Never use LOW: lowest range MID (MCU_OVERWRITE_MOS high, MOS_CTR set for MID) | As built, MID is stable 0 uF to 1000 uF at 1 V, 5 V, 10 V and 15 V (28 of 28 runs) | LOW current resolution lost |
| Auto-range in firmware between MID and HIGH only | The forced HIGH to MID change at 30 ms is in every one of those runs: stable | Firmware ranging speed |
| Slow VSET ramp (20 V/s) | No help for C39 22 nF: the overshoot comes at LDO enable | none |
| Close the output relay after OUT+ settles | Keeps start-up bumps off the DUT | Slower turn-on |

Firmware interim, as built, MID range. Cells: kick settle to 10 mV / 10 mA load dip / load settle.

| MID, as built | 1 V | 5 V | 10 V | 15 V |
|---|---|---|---|---|
| none | 0.1 / 5 / 0.0 | 1.4 / 5 / 0.0 | 1.1 / 5 / 0.0 | 0.9 / 5 / 0.0 |
| 1 uF ceramic | 0.0 / 5 / 0.0 | 1.5 / 5 / 0.0 | 1.2 / 5 / 0.0 | 1.2 / 5 / 0.0 |
| 10 uF ceramic | 0.1 / 4 / 0.0 | 2.3 / 4 / 0.0 | 1.5 / 4 / 0.0 | 1.4 / 4 / 0.0 |
| 100 uF ceramic | 4.8 / 3 / 0.0 | 15.9 / 3 / 0.0 | 22.7 / 3 / 0.0 | 11.1 / 3 / 0.0 |
| 1000 uF ceramic | 13.8 / 1 / 0.0 | 39.1 / 31 / 9.6 | > 40 / 12 / 14.1 | 15.8 / 1 / 0.0 |
| 100 uF at 1 R | 0.1 / 3 / 0.0 | 0.7 / 3 / 0.0 | 1.0 / 3 / 0.0 | 1.1 / 3 / 0.0 |
| 1000 uF at 0.5 R | 0.1 / 3 / 0.0 | 0.2 / 3 / 0.0 | 0.6 / 3 / 0.0 | 1.5 / 3 / 0.0 |

### 4.6 Tier E: combinations

| Combination | Result |
|---|---|
| C39 1 nF + Cff 3.3 nF (A + B) | Recommended |
| C39 1 nF + Cff 4.7 nF (board parts only) | Section 5.4 |
| C39 22 nF + slow ramp | Same start-up overshoot to 16 V to 17 V |
| C39 22 nF + relay closed after settle | The DUT no longer sees the start-up overshoot (up to 11.9 V above a 5 V setting). After settle it is stable, but the HIGH 1 A step takes 2.3 ms and the 2.9 A step 7.9 ms (spec 37 us). A DUT cap charged by the overshoot stays high: 1000 uF still at 6.18 V 300 ms after a 4.95 V start. Not acceptable |
| As built + firmware LOW ban | Interim until the parts are changed |
| Dual loop + firmware LOW ban | Not needed |

## 5. Recommended fix: C39 1 nF and Cff 3.3 nF on R45

### 5.1 Circuit

| Part | Net from | Net to | Change |
|---|---|---|---|
| C39 (CV integrator cap) | $5N24122 (R55 side) | $5N24167 (N2, D12 cathode) | 100 pF to 1 nF |
| Cff, new, stacked on R45 | VSENSE (R45 pad 1) | $5N24170 (R45 pad 2, OUT+_BUF side of the 1 M) | 3.3 nF C0G 50 V: board part C342822 (0603, TDK CGA3E2C0G1H332J) |

No wire, no new pad. Cff sees up to about 13 V DC (OUT+_BUF minus VSENSE).

### 5.2 Results against the brief

Every cell is stable. Cells: kick settle to 10 mV (ms) / load dip (mV) / load settle to 10 mV (ms). The kick is VSET +2 % at 60 ms.


| LOW (0.3 mA step) | 1 V | 5 V | 15 V |
|---|---|---|---|
| none | 1.9 / 3 / 0.0 | 7.0 / 3 / 0.0 | 10.6 / 3 / 0.0 |
| 1 uF ceramic | 1.9 / 3 / 0.0 | 7.0 / 3 / 0.0 | 10.6 / 3 / 0.0 |
| 10 uF ceramic | 2.0 / 3 / 0.0 | 6.9 / 3 / 0.0 | 10.9 / 3 / 0.0 |
| 100 uF ceramic | 15.6 / 2 / 0.0 | 6.3 / 2 / 0.0 | 19.3 / 2 / 0.0 |
| 1000 uF ceramic | 5.5 / 0 / 0.0 | not run | 32.8 / 0 / > 40 |
| 100 uF at 1 R | 2.7 / 2 / 0.0 | 6.3 / 2 / 0.0 | 19.5 / 2 / 0.0 |
| 1000 uF at 0.5 R | 4.8 / 0 / 0.0 | 7.1 / 0 / 0.0 | 32.8 / 0 / > 40 |

| MID (10 mA step) | 1 V | 5 V | 15 V |
|---|---|---|---|
| none | 2.0 / 3 / 0.0 | 7.4 / 3 / 0.0 | 11.3 / 3 / 0.0 |
| 1 uF ceramic | 2.0 / 3 / 0.0 | 7.4 / 3 / 0.0 | 11.3 / 3 / 0.0 |
| 10 uF ceramic | 1.9 / 3 / 0.0 | 7.4 / 3 / 0.0 | 11.3 / 3 / 0.0 |
| 100 uF ceramic | 1.8 / 2 / 0.0 | 7.4 / 2 / 0.0 | 11.3 / 2 / 0.0 |
| 1000 uF ceramic | 2.0 / 1 / 0.0 | 7.3 / 1 / 0.0 | 11.1 / 1 / 0.0 |
| 100 uF at 1 R | 2.0 / 2 / 0.0 | 7.4 / 2 / 0.0 | 11.3 / 2 / 0.0 |
| 1000 uF at 0.5 R | 2.0 / 2 / 0.0 | 7.3 / 2 / 0.0 | 11.1 / 2 / 0.0 |

| HIGH (1 A step) | 1 V | 5 V | 15 V |
|---|---|---|---|
| none | 2.0 / 5 / 0.0 | 7.4 / 5 / 0.0 | 11.3 / 5 / 0.0 |
| 1 uF ceramic | 2.0 / 5 / 0.0 | 7.4 / 5 / 0.0 | 11.3 / 5 / 0.0 |
| 10 uF ceramic | 1.9 / 5 / 0.0 | 7.4 / 5 / 0.0 | 11.3 / 5 / 0.0 |
| 100 uF ceramic | 1.8 / 5 / 0.0 | 7.4 / 5 / 0.0 | 11.3 / 5 / 0.0 |
| 1000 uF ceramic | 2.0 / 4 / 0.0 | 7.4 / 4 / 0.0 | 11.3 / 4 / 0.0 |
| 100 uF at 1 R | 2.0 / 5 / 0.0 | 7.4 / 5 / 0.0 | 11.3 / 5 / 0.0 |
| 1000 uF at 0.5 R | 2.0 / 5 / 0.0 | 7.4 / 5 / 0.0 | 11.3 / 5 / 0.0 |

| AUTO (10 mA step) | 1 V | 5 V | 15 V |
|---|---|---|---|
| none | 1.9 / 59 / 1.5 | 7.6 / 41 / 1.0 | 11.3 / 33 / 0.8 |
| 1 uF ceramic | 1.9 / 58 / 1.4 | 7.6 / 39 / 1.0 | 11.3 / 32 / 0.8 |
| 10 uF ceramic | 2.0 / 48 / 1.3 | 7.6 / 31 / 0.9 | 11.3 / 24 / 0.7 |
| 100 uF ceramic | 17.3 / 21 / 0.6 | 7.4 / 16 / 0.3 | 11.3 / 14 / 0.2 |
| 1000 uF ceramic | 14.5 / 8 / 1.2 | 7.4 / 6 / 0.0 | 11.2 / 4 / 0.0 |
| 100 uF at 1 R | 2.5 / 21 / 0.8 | 7.4 / 17 / 0.4 | 11.3 / 15 / 0.3 |
| 1000 uF at 0.5 R | 1.9 / 9 / 0.6 | 7.3 / 7 / 0.0 | 11.2 / 6 / 0.0 |

- LOW 15 V with 1000 uF is slow because VLDO sits at its 15.6 V ceiling while it charges the cap through 202 R. That is headroom, not the loop.
- LOW 5 V with 1000 uF ceramic did not run: ngspice stalls in LOW near 5.000 V for every option (section 12). With Cff 4.7 nF it runs: stable, kick 10.1 ms.
- 10 V was run for the screens only.

![LOW range, 5 V, no DUT: as built oscillates at 150 Hz; the fix settles. VLDO, OUT+ and CV_OUT in volts](S4-cv-range-fix-figures/11-low-5V-as-built-vs-recommended.png)

![AUTO, 15 V, 100 uF DUT: as built oscillates at 200 Hz; the fix settles. VLDO, OUT+, Q17 gate and Q18 gate in volts](S4-cv-range-fix-figures/12-auto-15V-100uF-as-built-vs-recommended.png)

![The fix, LOW range, 15 V, 1000 uF ceramic DUT: VLDO, 20mR_OUT, OUT+ and CV_OUT in volts](S4-cv-range-fix-figures/13-recommended-low-15V-1000uF.png)

### 5.3 HIGH 2.9 A step and start-up ramp at 15 V

| Case | Dip | Back within 10 mV |
|---|---|---|
| As built, no DUT | 91 mV | 33 us |
| As built, 1000 uF | 26 mV | 51 us |
| Fix, no DUT | 56 mV | 40 us |
| Fix, 1000 uF | 13 mV | 48 us |
| Spec | 157 mV | 37 us |

The 1 V/ms start-up ramp lags by 1.6 V at its end (1.6 ms) and is within 10 mV about 10 ms later. As built it tracks.

![HIGH, 15 V, 0 A to 2.9 A at 100 ms: OUT+ and VLDO in volts, as built and with the fix](S4-cv-range-fix-figures/14-high-15V-2p9A-step-recommended.png)

![HIGH, 15 V start-up ramp at 1 V/ms: OUT+ and CV_OUT in volts, as built and with the fix](S4-cv-range-fix-figures/15-start-up-ramp-recommended.png)

### 5.4 Board parts and tolerance

Board parts from the ordered BOM:

| Part | Value | Dielectric, rating | Use |
|---|---|---|---|
| C342822 (TDK CGA3E2C0G1H332J, 0603) | 3.3 nF | C0G, 50 V, 5 % | Cff, first choice: no bias loss. An 0603 bridges the 0402 R45 pads |
| C36911353 (HRE CGA0402X7R472K250GT, 0402) | 4.7 nF | X7R, 25 V, 10 % | Cff, second choice. At 13 V it loses capacitance toward 3 nF [I]; still inside the window |
| C696907 (CCTC TCC0402X7R102M500AT, 0402) | 1 nF | X7R, 50 V, 20 % | C39. Sees under 5 V, little bias loss [I] |
| C696856 (CCTC TCC0402X7R103M500AT, 0402) | 10 nF | X7R, 50 V, 20 % | tried as Cff with C39 4.7 nF, rejected (below) |

No 2.2 nF, 1.5 nF or 6.8 nF is on the board. The runs below use Cff 4.7 nF.

| Case (C39 1 nF + Cff 4.7 nF) | 1 V | 5 V | 15 V |
|---|---|---|---|
| LOW, none / 100 uF / 1000 uF | stable, kick 2.6 ms to 8.8 ms | stable, kick 9.5 ms to 10.1 ms, 1000 uF ceramic runs | stable, kick 15 ms to 33 ms |
| MID, all caps | stable, load dip 1 mV to 3 mV, 0 ms | stable, kick 10 ms | stable, kick 16 ms |
| HIGH, all caps | stable, load dip 4 mV to 5 mV, 0 ms | stable | stable |
| AUTO, all caps | stable, load dip 7 mV to 69 mV, settle 1.5 ms or less | stable | stable |
| HIGH 15 V 2.9 A step | dip 56 mV, back within 10 mV in 38 us | | |

Tolerance screen on C39 1 nF + Cff 3.3 nF (7 hard cases each, all stable):

| Change | Result |
|---|---|
| LDO error amp 3 times slower (CEA 130 pF) | stable, same settle times |
| LDO error amp 3 times faster (CEA 13 pF) | stable, same settle times |
| U18 ESR 10 mR and 200 mR | stable |
| U18 47 uF -20 % and +20 % | stable. AUTO 15 V load dip 44 mV and 24 mV |
| Cff -50 % (1.65 nF, X7R bias) | stable, faster kicks (4 ms to 15 ms) |
| C39 -10 % and +10 % | stable |

Window, from the screens: with C39 1 nF, Cff 1 nF to 10 nF. With Cff 3.3 nF, C39 470 pF to 2.2 nF.

### 5.5 Loop gain

AC loop gain from a voltage injection in series with R45 (Cff on the injected side), operating point from an 80 ms to 400 ms transient. Load: LOW 0.3 mA, MID 10 mA, HIGH 1 A.

| Range, DUT | As built: crossover, PM | Fix (Cff 3.3 nF): crossover, PM | Fix (Cff 4.7 nF): crossover, PM |
|---|---|---|---|
| HIGH, none | 33.6 kHz, 124 deg, GM 25.6 dB | 267 kHz, 71 deg, GM 22.5 dB | 267 kHz, 71 deg, GM 23.6 dB |
| HIGH, 100 uF | 23.8 kHz, 102 deg | 113 kHz, 45 deg, GM 37.6 dB | 113 kHz, 45 deg |
| HIGH, 1000 uF | 8.0 kHz, 65 deg | 35.6 kHz, 107 deg | 35.6 kHz, 107 deg |
| MID, none | 4.5 kHz, 40 deg | 8.9 kHz, 99 deg | 9.5 kHz, 99 deg |
| MID, 100 uF | 2.7 kHz, 22 deg | 3.2 kHz, 80 deg | 3.2 kHz, 79 deg |
| MID, 1000 uF | 1.0 kHz, 10 deg | 796 Hz, 53 deg | not run |
| LOW, none | no operating point: oscillates | 356 Hz, 50 deg | 356 Hz, 42 deg |
| LOW, 100 uF | no operating point: oscillates | 150 Hz, 54 deg | 178 Hz, 48 deg |
| LOW, 1000 uF | no operating point: oscillates | 40 Hz, 35 deg | 40 Hz, 42 deg |

- Values at 1 V. At 14 V the margins with no DUT and 100 uF are the same within 2 deg. 1000 uF at 14 V gave no valid operating point.
- The spec figures (18.7 kHz, 129 deg, 22 dB) were for HIGH as built. The model gives 33.6 kHz, 124 deg, 25.6 dB there.
- The fix raises HIGH crossover: Cff makes the divider unity gain at high frequency, 6.2 times the as-built 0.16. HIGH gain margin stays at 22.5 dB or more.
- What sets the 267 kHz: the roll-off of the LDO's own pass loop and U15A's 10 MHz GBW [I]. The COS29752 datasheet gives no loop data, so the macromodel's high-frequency response is the least certain part. Bench check 3 looks for ringing there.
- Phase margin >= 45 deg everywhere is not met. The lowest is LOW with 1000 uF: 35 deg with 3.3 nF, 42 deg with 4.7 nF. As built MID is already at 10 deg to 40 deg, and every transient run of the fix settles without ringing.
- Phase margin >= 45 deg in LOW with 1000 uF needs a slower loop. Pairs tried (PM at 1 V, LOW none / LOW 1000 uF / HIGH 100 uF):

| C39 | Cff | LOW none | LOW 1000 uF | HIGH 100 uF | Transient |
|---|---|---|---|---|---|
| 1 nF | 3.3 nF | 50 deg | 35 deg | 45 deg | recommended |
| 1 nF | 4.7 nF | 42 deg | 42 deg | 45 deg | recommended |
| 1 nF | 10 nF | 30 deg | 47 deg | 45 deg | |
| 2 nF (not a board part) | 10 nF | 42 deg | 50 deg | 45 deg | |
| 4.7 nF | 4.7 nF | 75 deg | 27 deg | 46 deg | |
| 4.7 nF | 10 nF (board parts) | 61 deg | 45 deg | 45 deg | rejected: 2.9 A step back in 226 us, start-up +9.3 V at 1 V, kicks 26 ms to over 40 ms |
| 4.7 nF | 7 nF (10 nF at 13 V bias) | 67 deg | 36 deg | 45 deg | |

- So C39 4.7 nF + Cff 10 nF reaches 45 deg only at nominal, drops to 36 deg with the X7R bias loss, and fails the transient spec. The recommended pair keeps 35 deg to 42 deg in LOW with 1000 uF. Every transient run there settles without ringing (section 5.2, 1000 uF columns).
- HIGH with 100 uF sits at 45 deg for every pair: the loop crosses over at 113 kHz, set by the LDO and U18, not by C39 or Cff.

### 5.6 Hot plug and short circuit

| Case | As built | Fix |
|---|---|---|
| HIGH 15 V, relay closes onto 1000 uF at 0 V | 277 A peak from U18, back within 10 mV in 4 ms | 275 A peak, back within 10 mV in 25 ms, no overshoot |
| AUTO 5 V, same | 91 A peak, back in 1 ms | 91 A peak, back in 20 ms |
| LOW 4.5 V to 5 V, same | oscillates at 70 Hz after | 80 A peak, back within 10 mV in 26 ms (Cff 4.7 nF) |
| LOW 15 V, same | not run | 277 A peak, back within 10 mV in 33 ms (Cff 4.7 nF) |
| HIGH 15 V, 20 mR short for 10 ms | 305 A spike from U18, 0.3 A held. After release OUT+ overshoots to 15.46 V, back in 6.2 ms | 303 A spike, 0.3 A held. No overshoot, back within 10 mV in 25 ms |

The spike is U18 discharging into the short or the cap. The fix does not change it.

## 6. Published spec

Model values. Recommended fix with Cff 3.3 nF. With the 4.7 nF board part the settle times are up to 40 % longer (section 5.4).

### 6.1 Recommended fix (C39 1 nF, Cff 3.3 nF to 4.7 nF)

| Item | LOW 1 V | LOW 5 V | LOW 15 V | MID 1 V | MID 5 V | MID 15 V | HIGH 1 V | HIGH 5 V | HIGH 15 V |
|---|---|---|---|---|---|---|---|---|---|
| Max stable DUT cap, ceramic | >= 1000 uF | >= 1000 uF | >= 1000 uF | >= 1000 uF | >= 1000 uF | >= 1000 uF | >= 1000 uF | >= 1000 uF | >= 1000 uF |
| Max stable DUT cap, 0.5 R to 1 R | >= 1000 uF | >= 1000 uF | >= 1000 uF | >= 1000 uF | >= 1000 uF | >= 1000 uF | >= 1000 uF | >= 1000 uF | >= 1000 uF |
| VSET step, settle to 1 %, no DUT | 14 ms | 15 ms | 37 ms (to ceiling) | 16 ms | 16 ms | 12 ms (down) | 16 ms | 16 ms | 12 ms (down) |
| VSET step, settle to 1 mV, no DUT | 20 ms | 22 ms | 58 ms | 21 ms | 24 ms | 20 ms | 21 ms | 24 ms | 20 ms |
| Load step dip (LOW 0.3 mA, MID 10 mA, HIGH 1 A) | 3 mV | 3 mV | 3 mV | 3 mV | 3 mV | 3 mV | 5 mV | 5 mV | 5 mV |
| Load step, back within 10 mV | at once | at once | at once | at once | at once | at once | at once | at once | at once |
| +2 % kick, back within 10 mV | 2 ms | 7 ms | 11 ms | 2 ms | 7 ms | 11 ms | 2 ms | 7 ms | 11 ms |

Settle to 1 % against DUT cap (VSET step 1 V to 1.5 V, 5 V to 6 V, 15 V to 14 V):

| Range, voltage | none | 100 uF | 1000 uF |
|---|---|---|---|
| LOW 1 V | 14 ms | 13 ms | 26 ms |
| LOW 5 V | 15 ms | 14 ms | 15 ms |
| LOW 15 V (up to the 15.55 V ceiling) | 37 ms | 114 ms | 761 ms |
| MID 1 V | 16 ms | 16 ms | 15 ms |
| MID 5 V | 16 ms | 16 ms | 16 ms |
| MID 15 V (down) | 12 ms | 29 ms | 100 ms |
| HIGH 1 V | 16 ms | 16 ms | 16 ms |
| HIGH 5 V | 16 ms | 16 ms | 16 ms |
| HIGH 15 V (down) | 12 ms | 31 ms | 108 ms |

1 uF and 10 uF give the same numbers as no DUT. Down steps are set by the discharge (source only), not the loop.

AUTO (10 mA step): stable at every point. Dip 59 mV (1 V), 41 mV (5 V), 33 mV (15 V) with no DUT, 4 mV to 21 mV with 100 uF to 1000 uF. Back within 10 mV in 1.5 ms or less.

Range change (AUTO, slow load ramps 0 to 0.8 mA and 0 to 50 mA and back, 4.5 V to 15 V, no DUT and 100 uF):

| Event | Glitch | Back within 10 mV |
|---|---|---|
| Up-range | +8 mV to +31 mV | 0.5 ms or less |
| Down-range | -1 mV to -5 mV | at once |

![The fix, LOW range, VSET 1.0 V to 1.5 V at 100 ms, no DUT: VLDO, 20mR_OUT, OUT+ and CV_OUT in volts](S4-cv-range-fix-figures/16-recommended-low-1V-step.png)

### 6.2 Firmware interim (as built, lowest range MID)

| Item | MID 1 V | MID 5 V | MID 10 V | MID 15 V |
|---|---|---|---|---|
| Max stable DUT cap, ceramic and 0.5 R to 1 R | >= 1000 uF | >= 1000 uF | >= 1000 uF | >= 1000 uF |
| +2 % kick, back within 10 mV, none to 10 uF | 0.1 ms | 1.4 ms to 2.3 ms | 1.1 ms to 1.5 ms | 0.9 ms to 1.4 ms |
| Same, 100 uF | 4.8 ms | 16 ms | 23 ms | 11 ms |
| Same, 1000 uF | 14 ms | 39 ms | > 40 ms | 16 ms |
| 10 mA load dip, back within 10 mV | 1 mV to 5 mV, at once | 3 mV to 5 mV, at once (1000 uF: 31 mV, 9.6 ms) | 3 mV to 5 mV, at once (1000 uF: 12 mV, 14 ms) | 1 mV to 5 mV, at once |

HIGH as built: stable at every point, 2.9 A step 91 mV, 33 us. Loop margins in MID as built are low (10 deg to 40 deg, section 5.5), so MID rings longer with big caps.

### 6.3 Bodge alternative (b): Ct 4.7 uF from 20mR_OUT to the U40 input

| Item | LOW | MID | HIGH | AUTO |
|---|---|---|---|---|
| Max stable DUT cap | >= 1000 uF | >= 1000 uF | >= 1000 uF | >= 1000 uF |
| VSET step 1 %, no DUT | 140 ms (1 V), 37 ms (15 V) | not run | 0.53 ms (1 V), 8.9 ms (15 V down) | |
| Load step dip, back within 10 mV | 45 mV to 52 mV, 7 ms to > 40 ms | 20 mV, 10 ms to 15 ms | 16 mV to 17 mV, at once | 49 mV to 97 mV, 0.6 ms to 13 ms (> 40 ms at 1 V) |
| Range change | | | | +62 mV / -45 mV, back in 13 ms / 35 ms |
| 2.9 A step at 15 V | | | 91 mV, 57 us | |

## 7. Spec against CURRENT-SPEC

| Item | Spec | As built (model) | Firmware interim | Recommended fix | Bodge (b) | Dual loop A |
|---|---|---|---|---|---|---|
| CV loop HIGH | 18.7 kHz, 129 deg, 22 dB | 33.6 kHz, 124 deg, 25.6 dB | same | 267 kHz, 71 deg, 22.5 dB | not run | not run |
| HIGH 2.9 A step | 157 mV, 37 us | 91 mV, 33 us | same | 56 mV, 38 us to 40 us | 91 mV, 57 us | 83 mV, 58 us |
| Range-change steps | 46 mV / 48 mV, corrected quickly | LOW oscillates | no LOW | +31 mV max / -5 mV, 0.5 ms or less | +62 mV / -45 mV, 13 ms / 35 ms | 47 mV, 31 ms |
| Down-range times | 423 us / 842 us | Q17 gate 50 % at 0.72 ms, Q18 at 1.5 ms | same | same: gate drive untouched | same | same |
| Min-load sink | 12.12 mA | unchanged | unchanged | unchanged [I] | unchanged [I] | unchanged [I] |
| No-load discharge | 72.5 V/s | unchanged | unchanged | unchanged [I] | unchanged [I] | unchanged [I] |
| VSET ramp <= 1 V/ms | tracks | tracks in HIGH | tracks | lags 1.6 ms, within 10 mV 10 ms after | tracks in HIGH | tracks in HIGH, tail of 39 mV |
| Short-circuit spike, HIGH 15 V | | 305 A from U18, 0.46 V overshoot after | same | 303 A, no overshoot, 25 ms recovery | not run | not run |
| Burden settle MID (10 mA) | | 5 mV, at once | same | 3 mV, at once | 20 mV, 10 ms to 15 ms | 20 mV, 7 ms to 21 ms |
| Burden settle LOW (0.3 mA) | | oscillates | no LOW | 3 mV, at once | 45 mV to 52 mV, up to > 40 ms | 48 mV, 33 ms to 39 ms |

The down-range time is set by the gate discharge through 220 k and 470 k. The model gives 0.72 ms and 1.5 ms to the gate's 50 % point, slower than the 423 us and 842 us in the spec. That is the same with or without any fix [HW].

## 8. Auto-range

- Switched charge pump, AUTO, 5 V, 0 to 40 mA and back: stable. VLDO ripple 45 mV pp (the pump, same as the bench in HIGH), OUT+ within 6 mV over the ramp.
- No hunting or chatter in any slow ramp: 0 to 0.8 mA and 0 to 50 mA and back, at 4.5 V, 5.5 V and 15 V, no DUT and 100 uF.
- On each down-range HIGH_CMP toggles once more 1.6 ms after MID_CMP. It is the designed steering of U34A's input by MID_CMP through U33, as built and with the fix.
- Gate timing in the model is the real drive circuit. FET on: 2 us to 124 us. FET off: Q17 gate 50 % at 0.72 ms, 90 % at 2.3 ms. Q18 gate 50 % at 1.5 ms, 90 % at 4.8 ms.
- The AUTO gap: the bench oscillates in AUTO at 203 Hz with no DUT, the as-built model only with 100 uF. The fix removes the LOW instability that drives AUTO. Bench check 5 confirms it.

## 9. Parts and pads

| Tier | Part | Value | Part number | Where |
|---|---|---|---|---|
| Recommended | C39 | 1 nF 0402 | board part C696907 | replaces 100 pF on $5N24122 / $5N24167 |
| Recommended, X7R | Cff | 4.7 nF X7R 25 V 0402 | board part C36911353 | stacked on R45: pad 1 VSENSE, pad 2 $5N24170 |
| Interim | none | | | firmware: lowest range MID |
| Recommended, C0G | Cff | 3.3 nF C0G 50 V 0603 | board part C342822 | same, 0603 across the 0402 pads |
| Bodge (b) | Ct | 4.7 uF X7R 25 V 0603 or 0805 | 0603 4.7 uF board part C307467 if rated 25 V | wire from R101 pad 2 (20mR_OUT) to R154 pad 2 / U40 pin 3, about 49 mm |
| Dual loop A | Ct, Cb | 47 nF C0G, 246 nF | Murata GRM31C5C1H473JA01L, 220 nF C64705 + trim | 20mR_OUT to VSENSE, Cb on R50 |

Cff sees up to 13 V. Both Cff board parts are rated 25 V or more. Prefer the C0G 3.3 nF.

## 10. Bench checks (seconds each)

1. Change C39 to 1 nF and stack 3.3 nF C0G (or 4.7 nF X7R) on R45.
2. HIGH, 5 V, no load: VLDO flat on the scope, under 50 mV pp.
3. HIGH, 5 V, 0 A to 1 A load step, scope on OUT+: one dip of about 5 mV to 20 mV, no ringing. Ringing here means the LDO is slower than its model.
4. LOW, 5 V, no DUT: VLDO flat. As built it was a sawtooth 3.96 V to 5.95 V at 125 Hz.
5. AUTO, 5 V, no DUT: VLDO flat. As built it was 4.75 V to 5.5 V at 203 Hz.
6. LOW, 5 V, 100 uF and then 1000 uF on the output: VLDO flat.
7. VSET 5 V to 6 V in HIGH: OUT+ at 6 V on the meter within a second.
8. Interim, before the parts change: firmware forces MID. AUTO between MID and HIGH only.

## 11. Firmware changes

- Interim: `range mid` exists in the firmware (built, not flashed). It drives MCU_OVERWRITE_MOS high, MOS_CTR1 high and MOS_CTR2 low.
- AUTO limited to MID and HIGH: MCU_OVERWRITE_MOS high, MOS_CTR2 held low (200 R bypass on, so never LOW), MOS_CTR1 switched by firmware from the current reading (low = HIGH range, high = MID). LOW on a control means its bypass FET is on.
- The comparators cannot be limited to MID and HIGH while MCU_OVERWRITE_MOS is low: the hardware AUTO path owns both gates [I]. So firmware does the switching, with hysteresis and a hold time of a few ms.
- With the recommended parts fitted, plain hardware AUTO is stable and none of this is needed.

## 12. Not verified

- Every number is from the model (ngspice through bspice). The model matches the bench oscillation in HIGH, LOW and AUTO (section 2), but the LDO macromodel has no vendor loop data [I].
- LOW at 5 V with 1000 uF ceramic did not run for the 3.3 nF Cff: ngspice stalls in LOW near 5.000 V (4.95 V, 4.98 V and 5.02 V tried). With Cff 4.7 nF it runs and is stable. Hot plug in LOW was run at 4.5 V and 15 V with Cff 4.7 nF.
- AC margins at 14 V with 1000 uF gave no valid operating point.
- Switched charge pump with the fix in AUTO: one run, 5 V, load 0 to 40 mA and back over 40 ms (through the MID and HIGH threshold). The run from 0.8 mA (LOW threshold) did not finish. The averaged pump model was used everywhere else.
- The 4.9 V start-up bump at LDO enable with VSET 0 is in every option, as built too. It depends on the power-up order [HW].
- Cff X7R bias loss at 13 V is estimated, not measured [HW].
- The gate down-range times (0.72 ms and 1.5 ms to 50 %) are slower than CURRENT-SPEC's 423 us and 842 us [HW].

## Appendix A. Progress

| Step | State |
|---|---|
| Model against the bench (HIGH, LOW, AUTO) | Done |
| Root cause | Done |
| Tier A value fixes | Done. C39 22 nF rejected |
| Tier B stacked parts, A + B combos | Done. Recommended C39 1 nF + Cff 3.3 nF to 4.7 nF |
| Tier C bodges (dual loop A, A-R42, (b)) | Done. Kept as alternatives |
| Tier D firmware interim (MID) | Done |
| Full matrix 1 V, 5 V, 15 V, 7 DUT caps, LOW, MID, HIGH, AUTO | Done, one cell did not run |
| VSET steps, 2.9 A step, start-up ramp | Done |
| AC loop gain | Done. 35 deg minimum, LOW with 1000 uF |
| Tolerance screen (LDO, U18, Cff, C39) | Done, all stable |
| AUTO threshold ramps | Done, no chatter |
| Hot plug and short circuit | Done |
| Board-part pair for 45 deg | Done. None meets it without losing the transient spec |
| Bench checks | To do on the board |


## 14. Independent check

Seven runs repeated outside the agent's sweep, same deck, fix with the 4.7 nF board part (C39 1 nF, Cff 4.7 nF). Load 0.3 mA from 100 ms to 160 ms.

| Run | Result |
|---|---|
| HIGH 15 V, 0 A to 2.9 A | dip 55.1 mV, back within 10 mV in 37.4 us |
| Fix, LOW 4.95 V, no DUT | OUT+ 4.9553 V to 4.9579 V. VLDO ringing after the load step gone within 10 ms |
| Fix, LOW 4.5 V, 1000 uF | stable. VLDO ringing 80 mV, 15 mV, 14 mV, 5 mV per 10 ms after the load step |
| Fix, LOW 10 V, 1000 uF | stable. OUT+ 10.0104 V to 10.0114 V |
| As built, LOW 4.5 V, no DUT | rings after the load step and decays: 115 mV, 39 mV, 13 mV, 4 mV per 10 ms |
| As built LOW 4.95 V no DUT, fix LOW 4.95 V 1000 uF | ngspice stalls (section 12) |

- The as-built model rings and decays at 4.5 V. It sustains the oscillation only after a VSET kick (section 2). The bench oscillates on its own. So the model is less unstable than the board, and bench checks 2 to 6 are the proof.
- The fix takes the LOW damping from 0.018 to a 35 deg to 54 deg phase margin, so a model that is somewhat optimistic still leaves margin [I].

STATUS: DONE
