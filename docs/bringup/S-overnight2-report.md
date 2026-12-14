# Overnight 2: hard short holds 67 mA (item 4) and minimum output 70 mV (item 3): fix report

Opus agent, 2026-12-14. Simulation and analysis only: no bench, no flashing.
Work folder: `D:/BetterSPICE-temp/agents/overnight2/` (decks, `r/` run outputs, `q*.txt` result lines, `PROGRESS.md`).
Tags: [V] simulated, [I] inferred, [HW] needs the bench.

## 1. Verdict

**Item 4, short holds ~67 mA at any limit: SOLVED in sim. Hardware fix needed; F21 alone is not enough.**
- Cause [V]: when folded, the fold transistor on `CC_REF` (Q13, MMBT3904) is saturated with almost no collector
  current. Its inverse-mode offset (~22 mV) plus Ib x 100 R (~4 mV) holds `CC_REF` 26 mV above `INA_REF`: 66 mA
  by the CC law. Under that it pushes `CC_REF` up through its B-C junction, so a low limit is overridden.
- F21 alone [V]: at limits 1-30 mA the DUT gets 56-116 mA peak for 1.3 ms (28-65 uC over the limit) before the
  trip. At 52-66 mA it never trips and 67 mA flows for good.
- As built also fails CV at low setpoints [V]: 9 of 16 cases at 0.1-0.5 V sag to the 67-93 mA fold (row 9).
- Fix: Q13 to a 2N7002K (proportional fold, 2.17 % of the limit, no offset), R72 to 1.00 k, C45 to 220 nF, and
  the fold gated by CC mode: a second 2N7002K holds the fold gate low while the CV amp is in control
  (`CV_OUT` high). The fold now acts only in a real short (CC mode and `VLDO` under 0.57 V).
- Result [V]: hard short held at the limit at 1 mA to 3 A, then 2.17 % of the limit after the blanking
  time. CV holds at 0.1, 0.3, 0.5 and 1 V into loads up to the limit at 10 mA to 3 A. No firmware change.

**Item 3, minimum output 70 mV at `vout 0`: standing level, not decay. SOLVED in sim.**
- Decay [V]: the output caps (47 uF on `OUT+`, 47 uF on `VLDO`) discharge through the minimum-load sinks
  (Q10/Q11) at 10.4 mA: 111 V/s, then a 12.8 ms tail. Settled by 150 ms.
- Standing [V]: 72 mV (bench 70-75 mV), the same with the LDO off and when starting from 0 V. The min-load
  sinks saturate near 0 V and their whole base drive (1.1 mA) flows in their 100 R emitter resistors; the LDO
  ADJ divider adds 0.14 mA into `VLDO`. No wait brings it under 30 mV at no load. A 33 R load does (26.6 mV).
- Fix: a 2N7002K plus 22 R from `VLDO` to GND, gated by the fold timer node (`VLDO` under 0.57 V for the
  blanking time). 22.1 mV (bench-fitted model), 23.9 mV (onsemi model), 25.0 mV at the high Vth corner.

## 2. Model and match to the bench

Deck: the lowtrip full-board deck (`full_gen.mjs`, copied; lowtrip folder untouched). Every fixed run includes
the S8 fix: R128 634 R, 20 k + 470 nF across R127, F1, F2. Additions in `extra.lib` and `full_gen.mjs`:

| Part | Model | Why |
|---|---|---|
| Q13 (fold on `CC_REF`) | onsemi/Fairchild 2N3904 `Q3904F` (BR 0.7371) | The fold level is set by BR. Diodes Inc `DI_MMBT3904` (BR 4) gives 26 mA, BR 0.5 gives 81.6 mA, BR 1.0 gives 55.7 mA. Q3904F matches |
| Q10/Q11 (min-load sinks) | `DI_MMBT3904` | 72 mV at `vout 0` (bench 70-75 mV). Q3904F gives 87.6 mV. Every item 3 fix is run in both |
| 2N7002K | Level 1, VTO 1.7 V (corners 1.0 and 2.5 V), KP 0.35, RD = RS = 0.6 R | BOM part, datasheet Vth 1.0-2.5 V |
| Short | switch + 0.1 R (hard) or 0.5 R (bench leads) at 20 ms, 5 V CV, HIGH range | 0.5 R is the bench short |

**Row 1 [V]** (5 V, 0.5 R short, HIGH, runs `r1_F_*`):

| Limit | Bench | Model | Error |
|---|---|---|---|
| 1 mA | 66.85 mA | 66.17 mA | -1.0 % |
| 10 mA | 66.91 mA | 66.26 mA | -1.0 % |
| 100 mA | 67.80 mA | 67.14 mA | -1.0 % |

Fold at 5.96-5.99 ms after the short (CURRENT-SPEC: 4.5-7 ms). `CC_REF - INA_REF` 26.4-26.8 mV when folded.
Item 3: 71.9 mV model vs 70.09 mV (RESULTS 4.6), 73.1/73.2 mV (3.2b), 75 mV with the LDO off (2.4a).

**Netlist [V]:** fresh Allegro export over the easyeda-pro CLI (`nl_fresh.tel`) is identical to
`Netlist_MainBoard_V1.0_2026-12-14.tel` (581 lines, sorted). The deck matches: fold node `$5N24142` (C45.1, D15.1,
Q12.3, Q13.1, R71.1); `CC_REF` (Q13.3, R65.2, R66.1, R67.2); fold emitter node `$5N24144` (Q13.2, R72.2);
`INA_REF` (R72.1); sink base `$5N24124` (D10.1, Q10.1, Q11.1, R37.2); `VLDO` (Q10.3, Q11.3, R70.2, R58.2);
`CV_OUT` (D12.2, U15.1).

![Row 1: model vs bench](S-overnight2-figures/01-row1-short-as-built.png)

## 3. Item 4: cause

`CC_REF` comes from ISET through R66 82 k / R67 100 k (Thevenin 45.05 k); the CC loop sets
`CC_REF - INA_REF = 0.4 V/A x I`. After the blanking cap on the fold node charges (`VLDO` under ~0.57 V for
~6 ms), Q13 saturates from `CC_REF` to `INA_REF` through 100 R.

A saturated BJT with near-zero collector current keeps Vce = Vt x ln(1 + 1/BR_inverse): ~22 mV for the
MMBT3904 (BR ~0.74). The ~43 uA base current in 100 R adds ~4 mV. So `CC_REF` sits 26 mV above `INA_REF`, 66 mA.
When ISET asks for less, the B-C junction conducts and the base current flows out of the collector into
`CC_REF`, raising it to the same level. The fold level is fixed, not a fraction of the limit. [V] `r1_F_*`,
`a1_*`, BR sweep.

The detector only looks at `VLDO`. It cannot tell a short from a real load under 0.57 V, so as built a CV
setpoint under ~0.57 V with more than ~67 mA of load also folds (row 9 table).

## 4. Item 4: tiers, in order

### 4.1 Firmware only (F21 as built) [V]

F21 trips at limit + 15 mA for 1 ms, sampled every 250 us. Applied to the as-built short runs (`f21.py`,
0.1 R, samples from 0.5 ms after the short):

| Limit | Before the fold | After the fold | F21 trip after the short | Over limit | Peak in that time | Charge over limit |
|---|---|---|---|---|---|---|
| 1 mA | 1.27 mA | 66 mA | 6.50 ms | 1.30 ms | 116 mA | 65 uC |
| 10 mA | 8.9 mA | 66 mA | 6.00 ms | 1.30 ms | 56 mA | 42 uC |
| 30 mA | 29 mA | 66 mA | 6.25 ms | 1.30 ms | 59 mA | 28 uC |
| 55 mA | 54 mA | 66.7 mA | none | for good | 66.7 mA | 21 % over, steady |
| 100 mA | 99 mA | 67 mA | none | 0 | | under the limit |

`a1f21_1` and `a1f21_30` (EN_COS off at the trip time) confirm the current ends at the trip. F21 also cannot fix
the CV sag at low setpoints. Fails.

### 4.2 Value swaps [V]

| Option | Result | Runs |
|---|---|---|
| Higher-BR BJT for Q13 | DI model (BR 4): 26 mA. Lower, still fixed, still over a 1-25 mA limit | BR sweep |
| R72 alone, BJT kept | The ~22 mV Vce offset stays: floor ~55-66 mA | `fx` sweep |
| Q13 to 2N7002K, R72 1 k, C45 220 nF | Fold = 1 k / 46.05 k = 2.17 % of the limit, never above it. Short rows pass (`all1_*`, `all5_*`) | |
| same, CV row | Fails: `vout 0.3` into 10 R at 1 A sags to 0.22 V (22 mA); at a 100 mA limit to 0.02 V (`lv_fx*`) | `lv_*` |
| Any R72, threshold or proportion | Fails by principle: a 0.1 V CV load at the limit (33 mR at 3 A) and a 0.1 R short look the same to a `VLDO` detector. A fold under the limit breaks the CV row; a fold at the limit is no fold | |

The value-swap tier fails the CV row. Next tier.

### 4.3 Stacked parts: CC-gated fold [V]

The CV amp output `CV_OUT` (TLV9062, into the BAT54C OR) is high, ~4.5 V, whenever CV is in control at a low
setpoint, and at the 0 V rail when CC has taken over. So the fold is gated by it:

- Q13 becomes a 2N7002K with its gate fed from the fold node through 1 M (gate leg not on its pad).
- A second 2N7002K pulls that gate to GND while `CV_OUT` is high.
- R72 1.00 k, C45 220 nF as in 4.2.

The fold then needs CC mode and `VLDO` under 0.57 V for the blanking time: a real short. The fold node itself is
unchanged, so it still drives the item 3 pull-down at `vout 0`.

### 4.4 Result: hard short (row 3) [V]

5 V CV, HIGH range, short at t = 0. Current into the short (`i(vshi)`), runs `b1_*` (0.1 R), `b5_*` (0.5 R),
`b1LO_*`/`b1HI_*` (all three 2N7002K at Vth 1.0 / 2.5 V), and `all1_55` for 55 mA (same fold, no gate):

| Limit | Short | Before the fold | Fold at | After the fold | Over limit + 15 mA | F21 |
|---|---|---|---|---|---|---|
| 1 mA | 0.1 R | 1.27 mA | 9.4 ms | 1.27 mA | 0.10 ms (cap dump) | no trip |
| 10 mA | 0.1 R | 8.9 mA | 9.4 ms | 1.27 mA | 0.12 ms | no trip |
| 30 mA | 0.1 R | 29.0 mA | 9.4 ms | 1.27 mA | 0.15 ms | no trip |
| 55 mA | 0.1 R | 54.0 mA | 9.4 ms | 1.26 mA | 0.17 ms | no trip |
| 100 mA | 0.1 R | 99.0 mA | 9.4 ms | 2.1 mA | 0.17 ms | no trip |
| 1 A | 0.1 R | 999 mA | 9.4 ms | 22.0 mA | 0.16 ms | no trip |
| 3 A | 0.1 R | 2998 mA | 9.4 ms | 65.5 mA | 0.11 ms | no trip |
| 10 mA, 1 A | 0.5 R | 8.9 / 999 mA | 9.4 / 10.6 ms | 1.24 / 22.0 mA | 0.33 / 0.17 ms | no trip |
| 10 mA, 1 A, Vth 1.0 V | 0.1 R | 8.9 / 999 mA | 4.9 ms | 1.26 / 21.9 mA | 0.12 / 0.16 ms | no trip |
| 10 mA, 1 A, Vth 2.5 V | 0.1 R | 8.9 / 999 mA | 15.2 ms | 1.27 / 22.0 mA | 0.12 / 0.17 ms | no trip |
| 3 A | 0.5 R | 2999 mA | no fold (1.5 V out) | held 2999 mA | 0.17 ms | no trip |

- Over the limit only in the first 0.1-0.33 ms: the 47 uF on `OUT+` and 47 uF on `VLDO` dumping into the short,
  peak 37 A into 0.1 R (9.5 A into 0.5 R), 0.5-1.6 mC. Same as built, same at any limit; no source can stop it.
- 1.27 mA floor at limits under ~1.3 mA: the min-load sinks' base drive leaves through their collectors into
  `VLDO` at 0 V, plus 0.14 mA from the ADJ divider. Same as built (`a1_1`), inside the measured +2.3-2.9 mA CC
  offset at low limits (item 8, S14 calibration).
- LDO heat in a 3 A short: 65 mA x ~4.8 V = 0.31 W, inside CURRENT-SPEC 2a (0.33-0.46 W).
- At 0.02 R the CC loop rings (peaks to 4.2 A at 3 A) as built and fixed: loop gain through the LDO rises as
  1/R_short. Steady at 0.1 R and 0.5 R. The real path (relay, `PWR_OUT`, connector, posts) is above 0.1 R [I].
  Bench check 2.

![Row 3: hard short, as built vs fixed](S-overnight2-figures/02-row3-short-as-built-vs-fixed.png)

### 4.5 Row 9: CV at low setpoints, as built vs fixed [V]

`vout` held from enable, HIGH range, resistive load at 90 % of the limit (80 % at 10 mA, where the model CC level
is 8.9 mA: 9 mA is over the real limit there and folds, as it should). `OUT+` read at 79 ms, after the blanking
time. Runs `cva_*`/`cva8_*` (as built) and `cvb_*`/`cvb8_*` (fixed):

| Set | Limit | Load | As built | Fixed |
|---|---|---|---|---|
| 0.1 V | 10 mA | 8 mA | 0.100 V | 0.100 V |
| 0.1 V | 100 mA | 90 mA | 0.075 V, 67 mA | 0.100 V |
| 0.1 V | 1 A | 0.9 A | 0.008 V, 76 mA | 0.100 V |
| 0.1 V | 3 A | 2.7 A | 0.001 V | 0.100 V, 2.69 A |
| 0.3 V | 10 mA | 9 mA | 0.300 V | 0.300 V |
| 0.3 V | 100 mA | 90 mA | 0.224 V, 67 mA | 0.300 V |
| 0.3 V | 1 A | 0.9 A | 0.025 V, 76 mA | 0.300 V |
| 0.3 V | 3 A | 2.7 A | 0.010 V, 93 mA | 0.300 V, 2.70 A |
| 0.5 V | 10 mA | 9 mA | 0.500 V | 0.500 V |
| 0.5 V | 100 mA | 90 mA | 0.374 V, 67 mA | 0.500 V |
| 0.5 V | 1 A | 0.9 A | 0.042 V, 76 mA | 0.500 V |
| 0.5 V | 3 A | 2.7 A | 0.017 V, 93 mA | 0.500 V, 2.70 A |
| 1 V | 10 mA, 100 mA, 1 A, 3 A | 90 % | 1.001 V | 1.001 V |

Fixed: 16 of 16 within 1 mV of the setpoint. As built: 9 of 16 sag. Below the limit the fold stays off because
`CV_OUT` is high (4.3-4.7 V); only a load over the limit (CC) with `OUT+` under 0.57 V folds.

### 4.6 Restart from `vout 0` [V]

`rsb_100`, `rsb_10`: output on at `vout 0` for 50 ms, then a 1 V/ms ramp to 5 V into 100 R at 100 mA and into
10 R at 1 A. Both reach 5.003 V (50 mA, 500 mA) by 79 ms. At `vout 0` with no load the CV amp is in control, so
the fold is off; no firmware re-arm is needed.

## 5. Item 3: decay or standing level [V]

| Run | Start | LDO | Q10/Q11 model | Settles to | Decay |
|---|---|---|---|---|---|
| `m_on_DI` | 5 V to `vout 0` | on | DI (bench fit) | 71.9 mV | 111 V/s, tail tau 12.8 ms |
| `m_off_DI` | 5 V to `vout 0` | off | DI | 71.9 mV | same |
| `m0_DI` | `vout 0` from enable | on | DI | 71.9 mV | |
| `mb_DI` | never enabled | off | DI | 72.0 mV, rising from below | |
| `m_on_F`, `mb_F` | as above | | onsemi | 87.5-87.6 mV | 104 V/s, tau 13.2 ms |

- Discharge path: the two min-load sinks (Q10/Q11 with 100 R emitters), 10.4-10.6 mA at 0.7-15 V (`l_asb_*`).
  94 uF at 10.4 mA is the 111 V/s slew. 5 V reaches 0.1 V in ~70 ms.
- The level is reached from above, from below and with the LDO off: standing. It cannot be waited out.
- Mechanism: at `vout 0` the CV amp drives the OR node to 4.4-4.7 V. R59 1.87 k into `COS_ADJ`, R62 787 R to
  GND and R58 9.09 k to `VLDO` push ~0.14 mA into `VLDO`. The sinks take it, but near 0 V they saturate and all
  of R37's 1.1 mA becomes base current: 63 mV on the emitter resistors (`ne10` 63.4 mV) plus Vce(sat). Any
  `VLDO` under 1.24 V needs a sink for the ADJ current, so it is inherent.

With a load, as built (`mld_*`, `vout 0`, HIGH range):

| Load | Settles to | Under 30 mV |
|---|---|---|
| none | 71.9 mV | never |
| 1 k | 68.1 mV | never |
| 100 R | 46.1 mV | never |
| 33 R | 26.6 mV | 21 ms after `vout 0` |
| 10 R | 10.9 mV | under 20 ms |

![Minimum output: standing level](S-overnight2-figures/03-min-output.png)

### 5.1 Tiers, in order [V]

| Tier | Change | Floor DI / onsemi | Min-load current | Verdict |
|---|---|---|---|---|
| 1a | R37 10 k to 47 k, R40/R41 100 R to 51 R | 19.8 / 40.4 mV | 13.9-14.1 mA; 11.85-12.29 mA at beta 100 | Fails in the onsemi model |
| 1b | ADJ divider x3 in value | 66.9 mV | | Fails |
| 1c | Sinks to 2N7002K, D10 to AZ23C5V6, R40/R41 470 R | 35.4 mV | 4.24 mA at 1 V | Fails |
| 1d | 1c + ADJ x3 | 13.8 mV | 4.24 mA at 1 V | Min load collapses under 3 V: rejected |
| 2 | 2N7002K + 47 R or 100 R, `VLDO` to GND, gate on the fold node | 33.9 / 46.6 mV (DI) | unchanged | Fails |
| 2 | **2N7002K + 22 R, same** | **22.1 / 23.9 mV** | unchanged 10.6 mA | **Passes** |

Tier 1a passes only in the bench-fitted model; the onsemi Vce(sat) puts it at 40 mV, so it is not robust.

### 5.2 Result, all fixes in [V]

| Run | Case | Settles to | Under 30 mV |
|---|---|---|---|
| `mb2_DI` | 5 V to `vout 0` | 22.1 mV | 90 ms after `vout 0` |
| `mb2_F` | same, onsemi sinks | 23.9 mV | 96 ms |
| `mb2LO_F`, `mb2HI_F` | Vth 1.0 / 2.5 V | 23.6 / 25.0 mV | |
| `mb20_DI` | `vout 0` from enable | 22.1 mV | 70 ms after enable |
| `mall_DI_lb`, `mall_hi` | beta 100; HIGH range (gate-less fold variant, same pull-down) | 22.0 / 22.1 mV | |

The pull-down conducts only when the fold node is high (`VLDO` under 0.57 V for the blanking time), so it draws
nothing above 0.57 V. Then it takes `VLDO`/22 R from the LDO, upstream of the shunts: 4.5 mA at 0.1 V,
26 mA at 0.57 V (0.11 W in the LDO at most). Not in the current reading, and the CV row above includes it.

## 6. Row 4: CV/CC stability and the S8 fix [V]

`k6one.sh`, as S8 row 6: VSET kick, load step, output off, steady comparator edges. 16 cases each, LOW / MID /
HIGH / AUTO at 1, 5, 10, 15 V: `kb_*` (all fixes) vs `ks8_*` (S8 fix only).

| Range | 1 V | 5 V | 10 V | 15 V |
|---|---|---|---|---|
| LOW | OK, dip 46 mV | OK, 46 mV | OK, 46 mV | OK, 279 mV (pre-existing, S8) |
| MID | OK, 3 mV | OK, 3 mV | OK, 3 mV | OK, 3 mV |
| HIGH | OK, 5 mV | OK, 5 mV | OK, 5 mV | OK, 5 mV |
| AUTO | OK, 54 mV | OK, 54 mV | OK, 54 mV | OK, 44 mV |

All 16 `kb_*` equal to `ks8_*` in every number (ripple 0.2 mV, ramp, kick and load-step settle, overshoot at off),
0 steady comparator edges. AUTO dips match S8 (54/54/54/44 mV).

## 7. Firmware

No change. A fold re-arm (`EN_COS` low one tick on a ramp up from under 0.6 V) was written for the ungated
fold and then reverted: with the CC gate the fold is off at `vout 0`. Rebuild after the revert: `pio run -e
main_v3f` both cores SUCCESS, `fw_rules: clean`. F21 stays; with the fix it does not trip in a short. F21 bench
check 2 (`F21-F22-supply-report.md`, expects FOLD TRIP at ~67 mA) now expects no trip, current at the limit.

## 8. Chosen fix: change list

SOT-23 pin map, from the netlist footprints: Q13 and Q12 (MMBT3904, `SOT-23-3_L2.9-W1.6-P1.90`) are pin 1 base,
2 emitter, 3 collector (Q12.2 on GND, Q12.3 on the fold node). Q14/Q15 (2N7002K, `SOT-23-3_L2.9-W1.3-P1.90`)
are pin 1 gate (`RELAY_CTRL*`), 2 source (GND), 3 drain (relay). Same 1.90 mm pitch, so G/S/D lands on B/E/C.

| # | Where (net, function) | Old | New | Part, LCSC | Type |
|---|---|---|---|---|---|
| 1 | Fold switch Q13: pad 3 `CC_REF`, pad 2 to the 1 k node `$5N24144`, pad 1 fold node `$5N24142` | MMBT3904 | 2N7002K on pads 2 (S) and 3 (D); gate leg (pin 1) bent up, not on pad 1 | MSKSEMI 2N7002K, C3008053 (BOM, as Q14/Q15) | stacked (swap, one leg up) |
| 2 | Fold gate resistor: Q13 gate leg to its pad 1 (fold node) | none | 1 M | RC0402FR-071ML, C138033 (BOM, as R6) | stacked |
| 3 | CV hold-off: drain on the Q13 gate leg, source on GND (Q12 pad 2), gate wired to `CV_OUT` (D12 pad 2, ~15 mm) | none | 2N7002K | C3008053 | stacked + 1 wire |
| 4 | Fold resistor to `INA_REF` (R72) | 100 R | 1.00 k | RC0402FR-071KL, C106235 (BOM) | value swap |
| 5 | Blanking cap, fold node to GND (C45) | 470 nF | 220 nF | TCC0402X5R224K500AT, C50767368 (BOM, as C2) | value swap |
| 6 | Item 3 pull-down: gate on the fold node (Q12 pad 3), source on GND (Q12 pad 2), drain via 22 R to `VLDO` (R70 pad 2, ~2.5 mm) | none | 2N7002K + 22 R | C3008053; FRC0402F22R0TS, C2929994 (BOM, as R21) | stacked + 1 short link |

Placement [I] from the PCB (read only, top layer): Q13, Q12, C45, R70, R72 sit within ~8 mm of each other;
`CV_OUT` is nearest at D12 pad 2, ~15 mm from Q13. No trace cuts. New unique parts: none (2N7002K, 1 M, 1 k,
220 nF, 22 R are all on the BOM).

## 9. Bench check for the owner [HW]

Fit changes 1-6. No flash needed. Output idle first: `vout 0`, `k1 0`. DC on the Keithley. Output off
(`vout 0`, `k1 0`) after each check and before rewiring.

1. Low setpoint CV. 1 R power resistor on the posts, limit 1 A. `k1 1`, `vout 0.3`. Expect 0.300 V and
   300 mA after 1 s (as built folds to ~70 mA). Then `vout 0`.
2. Short held at the limit. Keithley in series with a short across the posts. `vout 5`, `k1 1`, limit 10 mA:
   expect ~9 mA, then ~1.3 mA after ~10 ms, no F21 trip. Limit 100 mA: 99 then ~2 mA. Limit 1 A: 999 then
   ~22 mA. Was 67 mA at all three.
3. Hard short at 3 A, thick wire straight at the posts. Expect 3 A, then ~65 mA, steady.
4. Minimum output. No load, `k1 0`, `vout 5` then `vout 0`. Read `OUT+` after 1 s: expect 22-25 mV
   (was 70 mV).

## 10. Figures

- `S-overnight2-figures/01-row1-short-as-built.png`: row 1, model vs bench.
- `S-overnight2-figures/02-row3-short-as-built-vs-fixed.png`: row 3, as built vs fixed.
- `S-overnight2-figures/03-min-output.png`: rows 5-6 (fixed curve: same pull-down, ungated-fold run `mall_*`;
  the gated runs `mb2_*` give the same 22.1 mV).

## ACCEPTANCE

| # | Row | Result | Evidence |
|---|---|---|---|
| 1 | Model reproduces 66.9-67.8 mA within 10 % | PASS | `r1_F_*`: 66.17 / 66.26 / 67.14 mA vs bench 66.85 / 66.91 / 67.80 mA, -1.0 % each; fold 5.96-5.99 ms. Item 3 model 71.9 mV vs bench 70-75 mV |
| 2 | Cause shown | PASS | Section 3: saturated MMBT3904 inverse offset ~22 mV + Ib x 100 R ~4 mV = 26.4-26.8 mV on `CC_REF - INA_REF` (simulated); BR sweep 26 / 55.7 / 66.2 / 81.6 mA for BR 4 / 1.0 / 0.74 / 0.5. VLDO-only detector also folds CV loads (row 9) |
| 3 | Hard short at 1, 10, 30, 100, 1000 mA and 3 A held at the limit or off, peak and duration stated, with F21 | PASS | Section 4.4, `b1_*`, `b5_*`, corners: held at 1.27 / 8.9 / 29.0 / 99.0 / 999 / 2998 mA, then 1.27 / 1.27 / 1.27 / 2.1 / 22.0 / 65.5 mA after 9.4 ms (4.9-15.2 ms over Vth). Over the limit only the cap dump: peak 37 A for 0.10-0.17 ms (0.5 R: 9.5 A, 0.17-0.33 ms), 0.5-1.6 mC, as built. F21 never trips. As built + F21: 28-65 uC over the limit at 1-30 mA, none at 52-66 mA (section 4.1) |
| 4 | Fix keeps CV/CC stability and the S8 fix (kick test 1/5/10/15 V, LOW/MID/HIGH/AUTO) | PASS | Section 6: `kb_*` 16/16 OK and equal to `ks8_*` in every number, 0 steady edges, AUTO dips 54/54/54/44 mV as S8 |
| 5 | Minimum output: decay vs standing proven, time constant and discharge path | PASS | Section 5: standing 71.9 mV reached from 5 V, from 0 V and with the LDO off; decay through the min-load sinks Q10/Q11 at 10.4 mA, 111 V/s, tail tau 12.8 ms (onsemi 104 V/s, 13.2 ms); mechanism: sink saturation 63.4 mV on the emitter resistors |
| 6 | Minimum output 30 mV or less at a stated load and time, or with the fix | PASS | As built: 26.6 mV with 33 R, 21 ms after `vout 0`; 10.9 mV with 10 R. Fixed, no load: 22.1 mV (DI), 23.9 mV (onsemi), 23.6 / 25.0 mV at Vth 1.0 / 2.5 V, under 30 mV 90-96 ms after `vout 0` |
| 7 | Exact change list | PASS | Section 8: 6 changes with net, old, new, part, LCSC, type; SOT-23 pin map checked against the netlist footprints (B/E/C = G/S/D); all parts on the BOM |
| 8 | Bench checks written | PASS | Section 9: 4 checks, setup first, output off after each |
| 9 | CV holds at 0.1, 0.3, 0.5, 1 V into loads up to the limit, at 10 mA, 100 mA, 1 A, 3 A, vs as built | PASS | Section 4.5: fixed 16/16 within 1 mV of the setpoint at 90 % of the limit (80 % at 10 mA, model CC level 8.9 mA); as built 9/16 sag to 67-93 mA |

STATUS: SOLVED
