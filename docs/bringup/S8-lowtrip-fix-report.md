# S8: low/mid trip moves with OUT+ (INA240 input bias): fix report

The LOW to MID auto-range trip (`HIGH_CMP`) falls from 0.46 mA at 1.4 V to 0.175 mA at 14 V, and the zero-load reading of both low ranges steps near 3.1-3.5 V. This report reproduces both in ngspice, finds the cause, tries every fix tier in the owner's order and gives the fix that passes all 13 rows (12 from the brief plus the VS +5V option).

Tags: [V] simulated in this work, [I] inferred, [HW] needs a bench check. Nets are cited; designators in brackets are from today's netlist.

## 1. Verdict

| Item | Result |
|---|---|
| Cause | Each INA240 input draws its bias from the shunt chain. The bias steps by ~65 uA per pin when the pin crosses ~3.1 V (VS = `+3.3V`). Three pins sit downstream of the 2 R shunt, one downstream of the 200 R shunt. `HIGH_CMP` watches the 2 R amplifier, so the trip drops by ~0.2 mA above 3.1 V [V] |
| Fix | 1 value swap, 1 stacked RC, 2 lifted pins (bodges). Section 8 |
| Trip after the fix | Up-trip 0.407-0.414 mA from 0.5 V to 15.5 V (was 0.159-0.442) [V] |
| Offsets after the fix | Zero-load reading flat over 0.5-15.5 V: low range 96 uA -> 0.1 uA, mid range 280 uA step -> none [V] |
| Chatter | None in the model, DUT 0 to 1000 uF, from a 20 k + 470 nF RC stacked across the hysteresis resistor [V] |
| Cost | Low-range noise +27 % (the `OUT+_BUF` buffer noise now enters the 200 R amp). <=100 nA still met at best-accuracy rates (section 10). AUTO load-step dip 54 mV, set by the correct 0.41 mA trip (section 5.1) |
| Netlist | Fresh export 2026-12-14 (easyeda-pro CLI) is identical to the 12-13 netlist used here: same nets, same values [V] |

## 2. Model

Deck: `D:/BetterSPICE-temp/agents/lowtrip/full_gen.mjs`, a copy of the cv-range as-built transient deck (TRK VPRE model, COS29752R LDO, vendor TLV9062, Q18 gate drive, charge pump) with the board as fitted: VPRE 91 uF 0.35 R + 2x 22 uF, C39 1 nF, 3.3 nF across R45, `C99`/`C101` 47 nF. DC trip deck: `gen_dc.py` (ideal Kelvin regulation, same shunts, amps and comparator networks). Solver: ngspice through `bspice1.py`.

INA240 model: TI SBOMBE4 INA240A1 with its hard 5 V bias step replaced by a calibrated one (`ina240cal.lib`, subckt `INA240C`). Only the bias-step parameters were fitted. Nothing else is tuned [V]:

| Parameter | TI model | Fitted to S8 | Basis |
|---|---|---|---|
| Step per input pin | 65 uA | 65 uA | No-load steps of the 2 R amp (+8.0-9.7 mV) and 200 R amp (+267-321 mV) |
| Knee (logistic centre) | 5.0 V, hard | 3.13 V | 3 V bench point 0.33-0.36 mA. The step is complete by ~3.5 V |
| Knee width | 0 | 0.0925 V | 3.0-3.5 V bench readings |
| Slope above the knee | 500 k per pin | kept | 8 V to 14 V trend |

## 3. Row 1: reproduction

![Row 1: as-built model vs the S8 bench](S8-lowtrip-fix-figures/01-row1-as-built-vs-bench.png)

The bench stepped VSET one code at a time (0.2387 mV per 1-4 ms). U18 (47 uF on `OUT+`) then draws C dV/dt = 3-11 uA through the shunts. The model includes it [V].

| Point | Bench up | Model up | Error | Bench down | Model down | Error |
|---|---|---|---|---|---|---|
| 1.4 V | 0.460 mA | 0.431 mA | -29 uA, -6.3 % | 0.424 mA | 0.382 mA | -42 uA, -9.9 % |
| 3 V | 0.33-0.36 mA | 0.337 mA | in band | not measured | | |
| 8 V | 0.208 mA | 0.194 mA | -14 uA, -6.8 % | 0.194 mA | 0.166-0.173 mA | -21 to -28 uA |
| 14 V | 0.175 mA | 0.166 mA | -9 uA, -5.1 % | 0.160 mA | 0.134-0.140 mA | -20 to -26 uA |

8 V and 14 V down values are from transient runs with the bench code steps (`lev.sh`). The bench down points sit inside a chatter band sampled every 0.1-0.2 s, so they read high [I].

No-load, K1 off, LOW, change from 1 V:

| OUT+ | 2 R amp model | bench | 200 R amp model | bench |
|---|---|---|---|---|
| 3 V | +1.98 mV | +1.88 mV | +68 mV | +61 mV |
| 4 V | +8.37 mV | +8.02 mV | +284 mV | +267 mV |
| 5 V | +8.60 mV | +9.01 mV | +292 mV | +290 mV |
| 9 V | +9.54 mV | +9.73 mV | +324 mV | +321 mV |

The transient model also chatters like the bench: at 1.4 V the as-built deck gives 3 up and 25 down `HIGH_CMP` edges in one sweep (`AB_p14`) [V].

## 4. Cause

1. Bias [V]. `HIGH_CMP` compares the filtered 2 R amp output (`INA_2R_OUT` -> 4.7 k -> 47 nF -> TPI3A412 -> comparator) with a fixed threshold. The 2 R shunt carries the DUT current plus the bias of three pins: the 2 R amp IN- and 200 R amp IN+ on `2R_OUT`, and the 200 R amp IN- on `OUT+`. Above the knee that adds ~200 uA, so the trip in DUT current falls by ~200 uA. The 200 R amp reads its own IN- bias (2 uA at 0.5 V, 96 uA at 15.5 V) as DUT current.
2. Chatter [V]. Two transients cross the 61 uA hysteresis:
   - Release (MID to LOW): Q18 turns off slowly (gate through 470 k, ~3.5 ms). Inserting 200 R dips the 2 R current, then the CV loop overshoots it by +60 to +90 uA and it trips again.
   - Trip (LOW to MID): Q18 shorts the ~80 mV across 200 R at once. U18 takes a fast charge pulse, the loop pulls VLDO down and the 2 R current reverses for ~0.5 ms. The filtered reading dips below the release level and `HIGH_CMP` glitches.
   - Near 3.1-3.3 V the knee adds positive feedback: a range change moves `2R_OUT` by ~80 mV across the knee.

## 5. Fixes tried, in the owner's order

Row-2 span = max minus min up-trip over the 12 row-2 voltages. The window 0.30-0.50 mA allows 0.200 mA, less tolerance (~70 uA at 3 sigma, row 5).

### Tier 1: value changes

| Try | Result | Run |
|---|---|---|
| R128 649 R -> 600 R / 580 R (threshold) | Moves the curve, span stays 0.188-0.215 mA. Fails row 2 | `tier2.out`, `tier3.out` RT 0 [V] |
| R127 845 k -> 470 k / 330 k, R128 619 R / 604 R (hysteresis 105 / 147 uA) | Release side clean, trip-side glitch stays (4 edges at 1.4 V). Fails row 3, no effect on row 2 | `fh_1.4_0`, `fm_1.4_0` [V] |
| `C99`/`C101`, R114/R124 | `C99`/`C101` stay 47 nF (row 3). R124 cannot go lower (CURRENT-SPEC chatter rule). Higher adds switch-leakage error and delays the trip, and the reverse pulse still crosses | [I] |
| Any value | No value takes the bias out of the shunts, so rows 10-11 cannot pass | [V] |

### Tier 2: parts stacked on existing pads or nets

| Try | Result | Run |
|---|---|---|
| Threshold pedestal tracking `OUT+`: resistor from `OUT+_BUF` (R42 pad) to the threshold node (R127.2 pad), 600 k / 1 M, R128 re-centred | A linear pedestal cannot follow a 0.09 V wide step. Best span 0.172 mA (1 M): 0.285-0.457 mA nominal, nothing left for tolerance. Over-compensates at 600 k (span 0.219-0.243 mA). Offsets untouched. Fails rows 2, 5, 10 | `tier2.out` [V] |
| Dynamic hysteresis: 20 k + C in series across R127 (`HIGH_CMP` to the threshold node) | Pushes the threshold 101 mV away from the new state after each change, decaying with 20.6 k x C. Removes both chatter mechanisms. C chosen by the sweep in section 5.1: 470 nF. Kept | `fs_*`, `ks*` [V] |
| Comparator filter values (`C99`/`C101`) | Fixed at 47 nF by row 3 | |
| Bias cancel from a stacked part | Needs a current that follows the knee into the shunt nodes. No pad pair gives one without lifting a pin | [I] |

### Tier 3: bodges, fewest cuts

| Try | Result | Run |
|---|---|---|
| F1 alone: 200 R amp IN- from `OUT+` to `OUT+_BUF` (1 lifted pin) | Low-range offset gone. Span still 0.188 mA (two pins left on `2R_OUT`). Fails rows 2, 10 | `tier3.out` RT 0 [V] |
| F1 + stacked `OUT+_BUF` resistor 1.5 M / 3 M | Span 0.115 / 0.126 mA, 0.339-0.453 mA nominal at 1.5 M. Tolerance spread crosses 0.30 mA, mid-range zero step stays. Fails rows 5, 10 | `tier3.out` [V] |
| F1 + F2: 4.02 R in series with the 2 R amp IN+ (1 lifted pin) | Its drop cancels the two `2R_OUT` pins (2 R x 2 pins). Trip 0.407-0.414 mA, both zeros flat | `fixfinal` [V] |
| F1 + F2 + R128 634 R + kick RC | All rows pass. Chosen | sections 7-8 |

Two lifted pins is the minimum: one takes the 200 R amp IN- bias off `OUT+`, one cancels the 2 R-path bias.

### 5.1 Kick capacitor sweep (20 k in series, across R127)

Chatter: slow load sweep through both trips at 1.4 V with 1000 uF on the output (the hardest case). Dip: AUTO, 10 mA load step at 160 ms, 40 ms after the range release that follows the VSET kick (`k6one.sh`) [V].

| Kick C | Tau | 1.4 V, 1000 uF: `HIGH_CMP` edges | AUTO dip 1 V | AUTO dip 5 V | Run |
|---|---|---|---|---|---|
| none (static hysteresis only) | | chatters (section 5) | | 57 mV | `kn_auto_5` |
| 100 nF | 2.1 ms | 18 | 54 mV | 54 mV | `fc2_1.4_1e-3`, `kc*_auto` |
| 220 nF | 4.5 ms | 4 | 54 mV | 54 mV | `ks220n_*` |
| 330 nF | 6.8 ms | 2 (clean) | 54 mV | 54 mV | `ks330n_*` |
| **470 nF** | **9.7 ms** | **2 (clean)** | **54 mV** | **54 mV** | `ks470n_*` |
| 1 uF | 21 ms | 2 (clean) | 54 mV | 75 mV | `fk2_1.4_1e-3`, `k6fix_auto` |
| As built (no fix) | | 28 edges at 0 uF | 59 mV | 41 mV | `k6asb_auto` |
| As built, R128 723 R (trip raised to 0.409 mA at 5 V) | | | | 60 mV | `kar_auto_5`, DC `asb723` |

- The AUTO dip is set by the trip level. In a load step the 10 mA first comes from U18, and the shunt current rises at the loop's slew rate, so a higher trip level trips later. As built at 5 V trips at 0.22 mA (the fault), so its dip is small. Given the same 0.41 mA trip, as built dips 60 mV and the fix 54 mV. At 1 V, where both trip near 0.41-0.44 mA, the fix is 54 mV vs 59 mV.
- 1 uF leaves 14 mV of kick 40 ms after a release, which delays the next trip (75 mV dip). 470 nF leaves 1.6 mV.
- Chosen: 470 nF. 330 nF also passes. 470 nF keeps margin for X5R DC-bias loss.

## 6. Option: INA240 VS from `+3.3V` to `+5V` (owner request)

Model: knee tied to VS (3.13 V + 1.7 V = 4.83 V), same step size [I: the knee is assumed to track VS, as the TI model's VCMBRK does].

| Check | Result |
|---|---|
| As built, VS 5 V | Knee moves to ~4.8 V `OUT+`. Up-trip 0.421-0.442 mA to 4 V, 0.239 mA at 5 V, 0.159 mA at 15.5 V. Span unchanged (0.283 mA). 200 R zero step the same size, only higher [V] `vs5asb` |
| Rows 1-3 | Rows 2-3 still fail as built. Row 1 is a 3.3 V fit and would need a new bench run |
| Offset 0-15 V | Same 96 uA low-range and 280 uA mid-range steps, moved to 4.8 V [V] |
| With the chosen fix | Trip 0.407-0.410 mA, zeros flat [V] `vs5fix`. The move adds nothing |
| `HIGH_CMP` path | An overloaded 2 R amp rails at ~4.97 V into R124 4.7 k and the TPI3A412 (VCC `+3.3V`, signal range 0 to VCC): ~0.25 mA through its input clamp. The TPI3A412 sheet gives no clamp current limit [I]. Would need a stacked BAT54 to `+3.3V` |
| `INA_20MR_OUT` path | Max ~1.25 V at 3 A, no change |
| Verdict | Not recommended: three more pad lifts, does not drop or simplify F1/F2, and adds an over-range path into a `+3.3V` switch |

## 7. Netlist check

Fresh main-board netlist exported 2026-12-14 07:26 through the `easyeda-pro` CLI (session of the open project, schematic page active, read-only). Saved as `netlists/live/Netlist_MainBoard_V1.0_2026-12-14.tel`. Diffed against `Netlist_MainBoard_V1.0_2026-12-13.tel` (the deck source): all 440 net and package lines are identical. The only difference is the Ohm sign encoding. Nothing that matters to the fix changed [V].

## 8. Chosen fix: change list (row 9)

| # | Where (net) | Old | New | Part, package, LCSC | Type |
|---|---|---|---|---|---|
| 1 | Threshold node of `HIGH_CMP` to GND (R128) | 649 R | 634 R | YAGEO RT0402CRE07634RL, 0402 0.25 %, C853505 | value swap |
| 2 | Across the hysteresis resistor, `HIGH_CMP` pad (R127.1) to threshold-node pad (R127.2) | none | 20 k + 470 nF in series | 20 k RT0402BRD0720KL 0402, C705630 (BOM, as R60). 470 nF TCC0402X5R474K250AT 0402, C5448876 (BOM, as C45) | stacked |
| 3 | F1: 200 R amp IN- (U30 pin 1) | on `OUT+` | lift the pin, wire to `OUT+_BUF` (R42 pad 1, buffer side) | 30 AWG wire | bodge |
| 4 | F2: 2 R amp IN+ (U29 pin 8) | on `20mR_OUT` | lift the pin, 4.02 R from the pin to its pad | KOA RK73H1ETTP4R02F 0402 1 %, C830255 | bodge |

Nothing else changes. `C99`/`C101` stay 47 nF. R124 stays 4.7 k. INA240 VS stays `+3.3V`. Two lifted pins, no track cuts.

Transient and MC runs used 4.00 R for item 4. The DC runs with 4.02 R (`fixfinal`) and 4.00 R (`f1f2r634`) differ by under 1 uA in trip and 0.3 uA in zero [V].

## 9. Row 10: zero-load reading vs `OUT+`

![Row 10: zero-load reading, as built and fixed](S8-lowtrip-fix-figures/03-row10-offset-as-built-vs-fixed.png)

K1 off, no load, DC model, nominal parts, 25 C. Reading in DUT-current units, pedestal removed (`asb` vs `fixfinal`) [V]:

| OUT+ | Low range (200 R amp), as built | fixed | Mid range (2 R amp), as built | fixed |
|---|---|---|---|---|
| 0.5 V | 1.1 uA | 0.13 uA | 15.8 uA | 12.9 uA |
| 1.0 V | 2.1 uA | 0.13 uA | 18.7 uA | 12.9 uA |
| 1.4 V | 2.9 uA | 0.13 uA | 20.9 uA | 12.8 uA |
| 3.0 V | 19.1 uA | 0.13 uA | 68.1 uA | 12.5 uA |
| 3.3 V | 63.3 uA | 0.13 uA | 199.2 uA | 12.0 uA |
| 3.5 V | 71.0 uA | 0.13 uA | 221.8 uA | 11.9 uA |
| 4.0 V | 73.1 uA | 0.13 uA | 227.9 uA | 11.8 uA |
| 5.0 V | 75.1 uA | 0.12 uA | 233.7 uA | 11.7 uA |
| 8.0 V | 81.1 uA | 0.12 uA | 251.3 uA | 11.3 uA |
| 10.0 V | 85.1 uA | 0.12 uA | 263.0 uA | 11.0 uA |
| 14.0 V | 93.1 uA | 0.11 uA | 286.4 uA | 10.4 uA |
| 15.5 V | 96.1 uA | 0.11 uA | 295.2 uA | 10.2 uA |

The fixed mid-range zero is a constant 10-13 uA (the 2 R amp IN- bias), 0.004 % of the 300 mA mid range, removed by the zero table.

## 10. Noise and calibration cost

- Noise: `OUT+_BUF` (OPA990 plus the 10 k input resistor, ~31 nV/rtHz) now adds to the 200 R amp input (40 nV/rtHz): +27 % low-range noise [I, datasheet densities]. ~22 nA rms at 10 kSPS (was 17.6 nA). The <=100 nA spec is a best-accuracy spec (CURRENT-SPEC), met at averaged rates.
- Offset drift: OPA990 drift is typ 0.6 uV/C, with a tail past 2 uV/C (datasheet Fig 6-2). 1 uV of buffer offset reads as 5 nA (200 R shunt), so 2 uV/C over 25 C is 250 nA. A single 25 C table is not enough (MC: max 229 nA). Two tables are needed (MC: max 23 nA).
- Zero-vs-VOUT calibration (S14): K1 off, LOW, no load, `OUT+` 0.5 to 15.5 V every 0.5 V (31 points), taken at 20 C and 40 C board temperature (MCU sensor). Use linear in temperature between and beyond them.
- Gain: F2 adds +0.064 % mid-range gain error (INA240 input conductance, datasheet Fig 9-2), removed by the gain calibration [I].

## 11. Bench check for the owner [HW]

Fit the four changes. Output idle first (vout 0, K1 off). Keithley on the readings, a few points only.

1. K1 off, LOW forced, no load. Read the 200 R amp zero (`INA_200R_OUT`) at `OUT+` 1, 5, 10, 15 V. Expect all four within 2 mV of each other (was +290 mV step). This is rows 10-11.
2. K1 on, AUTO, pot load. Slow sweep at 1.4, 8 and 14 V. Expect the LOW to MID trip at 0.38-0.44 mA and the release at 0.32-0.38 mA at each voltage, with no `HIGH_CMP` toggling in between. This is rows 2-3.
3. At 5 V in AUTO, raise the load slowly from 20 mA to 40 mA. Expect the MID to HIGH change at 25-35 mA (model 27.6 mA), unchanged. This is row 4.

## 12. Figures

- `S8-lowtrip-fix-figures/01-row1-as-built-vs-bench.png`: row 1.
- `S8-lowtrip-fix-figures/02-row2-trip-as-built-vs-fixed.png`: row 2.
- `S8-lowtrip-fix-figures/03-row10-offset-as-built-vs-fixed.png`: row 10.
- `S8-lowtrip-fix-figures/04-row3-chatter-as-built-vs-fixed.png`: row 3.

![Row 3: chatter as built vs fixed](S8-lowtrip-fix-figures/04-row3-chatter-as-built-vs-fixed.png)

Work folder: `D:/BetterSPICE-temp/agents/lowtrip/` (decks, `r/` run outputs, `dc/` DC and MC data, `PROGRESS.md`).

## ACCEPTANCE

| # | Row | Result | Evidence |
|---|---|---|---|
| 1 | Model reproduces S8 within 10 % or 30 uA, step calibrated | PASS | `calib.py` + `lev.sh`: up errors -29/-8/-14/-9 uA at 1.4/3/8/14 V; down -42 uA (-9.9 %) at 1.4 V, -21 to -28 uA at 8 V, -20 to -26 uA at 14 V. Step 65 uA, knee 3.13 V, width 0.0925 V; no-load steps within 0.4 mV (2 R amp) and 17 mV (200 R amp). Section 3 |
| 2 | Fixed up-trip 0.30-0.50 mA at 0.5, 1, 1.4, 3, 3.3, 3.5, 4, 5, 8, 10, 14, 15.5 V | PASS | DC `fixfinal`: 406.6 / 406.7 / 406.8 / 413.6 / 409.7 / 408.0 / 407.8 / 407.9 / 408.4 / 408.7 / 409.2 / 409.4 uA. Transient `fs_*_0`: 407.5-427.6 uA. Fig 02 |
| 3 | Hysteresis >= 20 uA, no chatter in slow sweeps both ways, `C99`/`C101` 47 nF, DUT 0/10/100/1000 uF | PASS | DC hysteresis 60.1 uA (66.5 at 3.0 V). 24 slow sweeps `fs_*` (kick 20 k + 470 nF, 1.5 uA/ms, up through the trip and back): 12 voltages at 0 uF and 1.4/3.3/8/15.5 V at 10/100/1000 uF, 23 of them exactly 1 up and 1 down `HIGH_CMP` edge, 0 `MID_CMP` edges; up 407.5-446.7 uA, release 350-352 uA (307 uA at 0.5 V, foldback offset). At 15.5 V with 1000 uF the LOW range is in dropout (CV loop at its rail, same as built), so the cap carries the 93 ms ramp and the reading never reached the trip in that window (0 edges); with a 1 s hold (`fsh_15.5_1e-3`): 1 up at 446.7 uA, 1 down at 352.2 uA. As built: 28 edges (`AB_p14`). Fig 04 |
| 4 | Mid to high trip 25-35 mA at 1/5/10/15 V | PASS | `row4.py`: fixed 27.79 / 27.55 / 27.57 / 27.60 mA (as built 27.79 / 27.48 / 27.49 / 27.50) |
| 5 | MC >= 100 runs (R 1 %, C 10 %, INA240 offset and bias spread, 0 and 50 C), row 2 holds | PASS | `mc.py mcfix`: 100 boards x 0/25/50 C x 12 row-2 voltages: up-trip 320.7-482.2 uA (0 C 326.4-482.2, 25 C 323.8-480.0, 50 C 320.7-478.9). Draws: R 1 % and tempco, `+2.5_VREF`, TLV9062 Vos and drift, switch leakage, OPA990 Vos and drift (Fig 6-2), INA240 Vos, drift, step size per pin 5 %, knee 20 mV |
| 6 | CV stability unchanged in LOW/MID/HIGH/AUTO at 1/5/10/15 V (kick test) | PASS | `k6fix` vs `k6asb`, 16 + 16 runs: all OK, no oscillation, 0 steady comparator edges. LOW/MID/HIGH: ripple, VSET-kick settle and load-step numbers equal to as built within 2 mV and 0.2 ms. AUTO with the 470 nF kick (`ks470n_auto_*`): OK, kick settle equal to as built; load-step dip 54/54/54/44 mV vs 59/41/37/33 as built, explained by the trip level: as built with the same 0.41 mA trip dips 60 mV (`kar_auto_5`). Forced 15 V with 470 nF: LOW 279 mV dip (as built 279-280, pre-existing), MID 3 mV, HIGH 5 mV, all OK, 0 steady edges (`ks470n_lowB_15`, `ks470n_midB_15`, `ks470n_high_15`) |
| 7 | No error the S14 zero-vs-VOUT calibration cannot remove; residual stated | PASS | Low-range zero flat 0.11-0.13 uA (`fixfinal`); mid-range zero constant 10.2-12.9 uA, both removed by the table. F2 gain +0.064 % removed by the gain calibration [I]. Residual after the table: 23 nA max (row 11). Noise +27 % in the low range is noise, not offset (section 10) |
| 8 | No new DUT current > 5 uA at 0 V, none with K1 off; 30 mA step and foldback unchanged | PASS | Netlist: the fix adds nothing to `OUT+` (it removes the 200 R amp IN- pin from `OUT+`); `OUT+_BUF` is fed by the OPA990 buffer, not the DUT; no part on the DUT side of K1 changes. Foldback nets (Q12, Q13, R72) untouched. Mid to high step 27.55-27.79 mA (row 4). HIGH-range kick runs equal to as built (row 6) |
| 9 | Exact change list | PASS | Section 8: R128 649 R to 634 R (value swap, C853505); 20 k + 470 nF across R127 (stacked, C705630 + C5448876, both BOM); 200 R amp IN- to `OUT+_BUF` (bodge); 4.02 R in series with the 2 R amp IN+ (bodge, C830255) |
| 10 | Zero-load reading of low and mid range vs `OUT+` 0.5-15.5 V, as built and fixed, table and figure | PASS | Section 9 table (12 voltages) and Fig 03 (`asb`, `fixfinal`) |
| 11 | After the zero-vs-VOUT calibration, low-range residual over 0.5-15.5 V, 0-50 C and tolerance meets CURRENT-SPEC (<=100 nA best-accuracy, zero-load table required) | PASS | Table: K1 off, LOW, `OUT+` 0.5-15.5 V every 0.5 V (31 points), at 20 C and 40 C, linear in board temperature. `mcana.py mcfix`, 100 boards at 0/25/50 C, with 1 C sensor error and 2 uV curvature allowance: residual median 12 nA, p95 17 nA, max 23 nA. A single 25 C table gives max 229 nA, so both temperatures are needed |
| 12 | The offset fix does not break rows 1-9 | PASS | Every row 2-9 run above includes F1 and F2. Row 1 is the as-built model. |
| 13 | Option: INA240 VS moved to `+5V` (owner request) | PASS | Modelled (`vs5asb`, `vs5fix`, knee tied to VS at 4.83 V): as built the trip still spans 0.159-0.442 mA, with the step at ~4.8 V; with the fix 0.407-0.410 mA, same as at 3.3 V. Gives nothing and adds 3 pad lifts plus a ~0.25 mA over-range path into the TPI3A412. Not recommended. Section 6 |

STATUS: SOLVED
