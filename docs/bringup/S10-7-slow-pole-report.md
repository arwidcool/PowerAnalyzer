# S10.7: slow setpoint response, cause and fix

Sim only, BetterSPICE (`bspice tran` / `ac`, headless). Model: the low-range noise model rebuilt from netlist 2026-12-15 (`lrnoise/gen.py`), board as fitted 12-13: C39 1 nF, 3.3 nF on R45. Scratch and decks: `D:/BetterSPICE-temp/agents/slowpole/`.

## 1. Verdict

| Item | Result |
|---|---|
| Cause | The 3.3 nF stacked on R45 (net VSENSE to $5N24170, OUT+_BUF side of the 1 M). It is a lead in the feedback divider, so the setpoint sees its zero as a closed-loop pole: tau = R45 x Cff = 1 M x 3.3 nF = 3.3 ms [V] |
| Not the cause | C39 1 nF: integrator R49 x C39 = 100 us [V]. With Cff removed the step is t63 0.24 ms [V] |
| Model vs bench | t63 2.97 ms (MID, HIGH), 2.88 ms (LOW). Bench 2.5-3 ms. Within 20 % [V] |
| Fix | Firmware pre-emphasis of the VSET DAC code in MID and HIGH. No part change. t63 0.13 ms, 98 % in 0.98 ms [V] |
| Hardware-only fix | None meets both. Moving the lead out of the divider makes LOW ring (+78 % to +145 %) [V]. Cff 1 nF gives t63 1.07 ms [V] |
| Loop | Unchanged by the fix. HIGH 257 kHz, 72 deg, GM 22.7 dB. MID 8.9 kHz, 99 deg. LOW 311 Hz, 54 deg [V] |
| 10.2 slow climb | Not reproduced. Model tail after 2.86 A is 2.1 mV at 1 ms, 0.2 mV at 10 ms. Not the CV loop [I] |
| Noise, no side effects | 250 nA not reachable. Best: U13 swap to LT1764AEQ, about 780 nA at 400 kSPS [I] (section 7). Swap rejected (owner, 12-15) |
| Ct + Cff58 option | Rejected: LOW settles in 145 ms to 1.7 s, 2.9 A recovery 1.7 ms (section 6) [V] |

## 2. Cause

The CV loop holds VSENSE = VSET. OUT+ = VSENSE / H(s), where H is the sense divider with Cff:

- H(s) = K (1 + s tz) / (1 + s tp), K = 0.160
- tz = R45 Cff = 1 M x 3.3 nF = 3.3 ms
- tp = (R45 || R50 || R46) Cff = 160 k x 3.3 nF = 0.53 ms

So a VSET step gives a jump of tp / tz = 16 % at once, then the rest with tau = 3.3 ms. The loop is fast. The divider is slow [V].

| Case | Bench | Model |
|---|---|---|
| 10.7a, 5.000 to 5.050 V | t63 about 2-3 ms, no overshoot | MID / HIGH: t63 2.97 ms, 90 % at 7.4 ms, 1 % at 15.3 ms, no overshoot. LOW: 2.88 / 6.9 / 14.0 ms |
| 10.7b, 0.300 to 0.350 V | jump about 10 mV, t63 2.5-3 ms, settled 6-8 ms | MID / HIGH: 7.4 mV at 0.2 ms, t63 2.97 ms, within 5 mV at 7.4 ms. LOW: 0.8 mV jump, t63 2.88 ms |
| 10.2, 0 to 2.86 A at 5 V | 50 mV down, slow 20 mV climb over 10 ms | dip 82 mV, back within 10 mV in 43 us, tail 2.1 mV at 1 ms |

- The bench jump (about 20 %) fits MID or HIGH, not LOW. A 50 mV step into 47 uF at t63 3 ms draws about 0.8 mA, over the 0.44 mA LOW trip, so AUTO likely left LOW during the step [I].
- Cff 0 (C39 1 nF): t63 0.24 ms, 1 % at 1.1 ms in HIGH [V]. It brings back the LOW oscillation (S4 section 4.1).
- The model shows the old oscillation: C39 100 pF, no Cff, LOW 5 V: VLDO 3.75 V to 8.0 V at 61 Hz [V]. Bench 125 Hz. The model detects it but its frequency is half [V].
- The 10.2 climb is not in the model. Check the firmware sense trim and the Keithley lead drop on the bench [HW].

## 3. Fix: firmware pre-emphasis

Shape the DAC code so the divider lead cancels. Same transfer as moving the lead into the forward path, but the DAC's analog noise still sees the slow path.

Per DAC update, x = ramped VSET target:

    lp   += (x - lp) * dt / tp
    code  = x + (r - 1) * (x - lp)      clamp to the DAC range

| Range | r | tp | Note |
|---|---|---|---|
| MID, HIGH | 6.26 (R45 / (R45 \|\| R50 \|\| R46)) | 0.527 ms | full cancel |
| LOW | off (lp = x) | | see below |

Results, 50 mV step at 5 V unless noted [V]:

| Case | t63 | 90 % | 2 % | 1 % | Peak |
|---|---|---|---|---|---|
| As built, MID / HIGH | 2.97 ms | 7.41 ms | 12.9 ms | 15.3 ms | 0 |
| Fix, HIGH, 0 / 100 / 1000 uF | 0.13 ms | 0.31 ms | 0.94-0.98 ms | 3.3 ms | 0 |
| Fix, MID, none | 0.13 ms | 0.30 ms | 0.86 ms | 3.2 ms | 0 |
| Fix, MID, 100 uF | 0.15 ms | 0.27 ms | 0.43 ms | 2.9 ms | 0 |
| Fix, MID, 1000 uF | 0.31 ms | 0.43 ms | 2.2 ms | 2.3 ms | +17 % |
| Fix, HIGH, 0.30 to 0.35 V | 0.13 ms | 0.32 ms | 0.98 ms | 3.3 ms | 0 |
| Fix, HIGH, 1 / 10 / 15 V, 2 % step | 0.13 ms | 0.32 ms | 0.98 ms | 3.3 ms | 0 |
| Fix, Cff -10 % (3.0 nF) | 0.13 ms | 0.29 ms | 4.0 ms | 6.1 ms | +4 % |
| Fix, Cff +10 % (3.6 nF) | 0.13 ms | 0.36 ms | 6.2 ms | 8.8 ms | 0 |

- The 1 % tail (about 1.5 % of the step, 3 ms) is the loop's own residue near 48 Hz [V].
- Cff tolerance leaves a tail. Trim r per board from one bench step [I].
- DAC headroom: the 2.5 V reference allows VSET up to 2.5 V. At 15 V the kick clips above about 0.11 V steps, which then fall back to the 3.3 ms tail [I].
- A 1 V/ms ramp leads by 0.44 V of VSET while ramping [I].

LOW, pre-emphasis on (r 3.3, tp 1 ms) [V]:

| DUT | As built t63 / 1 % / peak | Fix t63 / 1 % / peak |
|---|---|---|
| none, 5 V | 2.88 / 14.0 ms / 0 | 0.95 / 6.8 ms / +6 % |
| none, 1 V | | 0.95 / 7.3 ms / +4 % |
| 100 uF, 5 V | 3.28 / 9.3 ms / 0 | 16.1 ms / +39 % |
| 1000 uF, 1 V | 73 ms (5 V) / +38 % | 71 ms / +46 % |

LOW gets worse with a DUT cap, and the firmware does not know the cap. So pre-emphasis stays off in LOW. LOW then stays as built (t63 2.9 ms). A milder setting (r 2.2, tp 1.5 ms) gives t63 1.24 ms and 1 % at 4.7 ms with no DUT [V], not run with caps.

## 4. Hardware alternatives (rejected)

| Option | Parts | HIGH t63 / 2 % / 1 % | LOW, no DUT | Verdict |
|---|---|---|---|---|
| Cff 3.3 nF to 1 nF | value | 1.07 / 4.3 / 5.1 ms | not run here. S4: C39 1 nF + Cff 1 nF stable | not under 1 ms |
| Cff off, 19.1 k + 27 nF in series across R49 | 2 stacked, 1 removed | 0.05 / 3.6 / 6.0 ms | +78 % overshoot, rings, 1 % at 15.5 ms | rejected |
| Same, 4.7 k + 33 nF, R55 10 k to 2.7 k | 3 | 0.02 / 4.0 / 6.6 ms | +145 % | rejected |

- Any lead in the forward path also widens the DAC noise path in LOW by the same amount. The noise runs for these did not complete [I].
- A trace cut does not help: an RC on VSET passes DAC noise the same way [I].

## 5. Loop gain and checks (as built = with the fix)

AC, injection in series with U15A in+ (net VSENSE), linearized at the settled state [V]. LOW with a DUT cap had no settled state in this model: S4 values given [V, S4].

| Range | none | 100 uF | 1000 uF |
|---|---|---|---|
| HIGH | 257 kHz, 72 deg, GM 22.7 dB | 109 kHz, 59 deg, GM 33.1 dB | 66 kHz, 106 deg, GM 34.0 dB |
| MID | 8.9 kHz, 99 deg, GM 44.4 dB | 3.1 kHz, 81 deg | 782 Hz, 54 deg |
| LOW | 311 Hz, 54 deg | S4: 150 Hz, 54 deg | S4: 40 Hz, 35 deg |

Oscillation checks with the fix's kick, last 10 ms under 0.02 mV pp in every case [V]:

| Range | 1 V | 5 V | 10 V | 15 V |
|---|---|---|---|---|
| HIGH | 0, 1000 uF stable | 0, 100, 1000 uF stable | 0 stable | 0, 1000 uF stable |
| MID | | 0, 100, 1000 uF stable | | |
| LOW | 0, 1000 uF stable | 0, 100 uF stable | | 0, 1000 uF stable |

- LOW 15 V with 1000 uF: 1 % at 1.47 s, same as built. VLDO is at its 15.6 V ceiling [V].
- 2.9 A step, HIGH 15 V: dip 85 mV, back within 10 mV in 46 us. 5 V, 2.86 A: 82 mV, 43 us. Hardware unchanged [V].
- AUTO: not modelled (range FETs are fixed resistors). The fix changes no part, so AUTO is as built [I].

## 6. Ct + Cff58 option (Ct 4.7 uF 20mR_OUT to U40 in+, 220 nF across R58, no 470 uF)

VSET step 5.0 to 5.1 V, settle to 1 % (1 mV) [V]:

| Range | none | 100 uF | 1000 uF | As built |
|---|---|---|---|---|
| LOW | 145 ms, +11 % | 278 ms, +23 % | 1.70 s, +52 % | 14 / 9.3 / 73 ms |
| MID | 14.6 ms | 14.0 ms | 76.6 ms | 15.3 / 15.2 / 15.0 ms |
| HIGH | 15.0 ms | 15.0 ms | 15.0 ms | 15.3 ms |

- 2.9 A, HIGH 15 V: dip 74.5 mV, back within 10 mV in 1.74 ms, still -4.9 mV at 30 ms. As built 46 us [V].
- Oscillation: LOW 1 V and 15 V stable. All 9 steps end under 0.11 mV pp [V].
- With the slow-pole fix: the LOW slowness is the Ct blend, which pre-emphasis cannot cancel [I]. HIGH not run with both.
- Fails the owner's rule: slower LOW and MID settling, slower 2.9 A recovery.
- Fix 1 and Fix 2 (with 470 uF or 1000 uF on 2R_OUT): same Ct blend, LOW 147 ms to 1.7 s (LR-noise report), plus output cap. They conflict with the rule. In HIGH they are as built, so pre-emphasis would work there [I].

## 7. Low-range noise with no side effects

Model, LOW 5 V, 100 k load, nA rms at 400 kSPS / 10 kSPS / 1 kSPS (AC injection, `acnz.py`) [V unless marked]:

| Candidate | Parts | 400k | 10k | 1k | Settling | Loop, 2.9 A | Verdict |
|---|---|---|---|---|---|---|---|
| As built | | 2844 | 2596 | 1068 | ref | ref | bench 3060 |
| A: 220 nF across R58 + 22 nF with 1 k in series across R49 | 3 stacked | 567 | 552 | 389 | as built: LOW 14.2 ms, MID / HIGH 15.5 ms, LOW 1000 uF 72 ms | HIGH 7.0 kHz, 69 deg. MID 3.5 kHz, 19 deg, GM 13 dB. 2.9 A back in 497 us | fails: loop cost |
| A with 470 nF + 47 nF, 1 uF + 100 nF | 3 stacked | LDO term 363, 248 | | | not run | worse than A [I] | fails [I] |
| B: U13 to LT1764AEQ | 1 swap | 784 [I] | 644 [I] | 322 [I] | as built [I] | as built [I] | best with no cost; rejected (owner, 12-15) |
| B + A | 4 | 405 [I] | 391 [I] | 283 [I] | as A | as A | fails |

- Floor with no LDO noise at all: DAC8551 294, OPA990 335, TLV9062 180, INA240 86 nA at 400 kSPS, 485 nA together [V]. These sit inside the CV loop band. Only a slower loop or the Ct blend cuts them.
- So about 250 nA at 400 kSPS has no side-effect-free path in this model.
- Why A costs: 220 nF across R58 cuts the LDO's control gain from N2 by the same factor it cuts the reference noise gain. The 22 nF on R49 restores it only up to the U15A bandwidth, so HIGH crossover falls from 257 kHz to 7 kHz [V].
- B: LT1764A in DD-Pak 5 has the same pin order as the U13 TO-263-5 footprint (EN, IN, GND, OUT, ADJ) [I]. Check the datasheet. Its reference is 1.21 V, so the VLDO ceiling drops from 15.6 V to about 15.2 V [I]. Noise density scaled 0.22 times the fitted COS29752 value, as in the LR-noise report [I]. Its own LDO loop is not modelled [HW].
- B with quieter amps (U40 OPA990 to OPA197, same SOT-23-5 pinout [I]): about 700 nA [I], arithmetic only.

## 8. Bench checks

1. MID or HIGH, 5 V, no load: VSET 5.000 to 5.050 V with pre-emphasis. Expect 90 % in 0.3 ms, no overshoot [HW].
2. Same at 0.30 V and 15 V [HW].
3. 10.2 again with the Keithley on the posts and sense trim off: find the 10 ms climb [HW].
4. LT1764AEQ: not needed, swap rejected (owner, 12-15).

## 9. Not verified

- AUTO range not modelled [I].
- VPRE modelled as an ideal source. The fitted 91 uF electrolytic, Q19 AO3400A and the unknown resistor change are not in the model [I].
- LOW AC with DUT caps: no settled state in this model. S4 numbers used [V, S4].
- AC noise runs with 470 nF or more across R58 gave only the LDO term. The rest had no settled state [V].
- Effort: firmware change and one bench check, about one session [I].

STATUS: DONE
