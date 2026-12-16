# PowerAnalyzer test plan: analog output first

Step-by-step bring-up from first MCU contact to a calibrated instrument. Written 2026-12-13.

Starts where the bring-up manual stage 3 ends (`docs/bringup/PowerAnalyzer-SMU-Master-and-Bringup.md` §8): rails proven, both cores run, UART7 console and `pins` / `check` pass.

Sources, short names used below:

| Short | Path (SMU folder unless noted) |
|---|---|
| CS | `CURRENT-SPEC.md` (wins over every other note) |
| BP | `BRINGUP-PLAN.md` |
| MAN | `PowerAnalyzer/docs/bringup/PowerAnalyzer-SMU-Master-and-Bringup.md` |
| RA | `bringup/research/A-main-board.md` |
| RC | `bringup/research/C-sims-firmware-history.md` |
| NL | `netlists/live/Netlist_MainBoard_V1.0_2026-12-13.tel` (same file in `firmware/main-h417/DATA/`) |
| BOM | `Order/mainboard/BOM_MainBoard V1.0_MainBoard V1.0_2026-11-26.xlsx` (ordered BOM, part numbers only) |
| FW | `PowerAnalyzer/firmware/main-h417/` |
| notes | `notes/*.md` |

Marks: **[V]** read from netlist, datasheet or doc. **[I]** inferred or calculated. **[HW]** needs a board measurement.

Circuits are named by net, value and function. Designators renumber.

Live schematic check, 2026-12-13, read only: EasyEDA page "Output Power Regulation" shows the same source-stage parts as NL (1.87 kΩ, 787 Ω, 9.09 kΩ, 4.02 kΩ, COS29752WU, LMR51450, TLV9062) [V].

---

## 0. Rules for every stage

- Never flash without the owner's OK. Build only, then ask.
- Bench supply into the 24 V terminal only. USB-C stays unplugged until S15.
- Input-block ground is `PGND`, signal ground is `GND`. Scope ground on `GND` for every analog probe.
- K1 open unless the stage says otherwise. Check with `RELAY_CTRL` low on the console.
- Shut down in reverse: VSET to 0, wait for OUT+ < 0.1 V, `EN_COS` low, `EN_LMR` low.
- Read OUT+ only after it settles. No-load fall rate is about 72.5 V/s (MAN 4.10) [V].
- Record every measured number in a run log next to the expected value.

### Hazards found while writing this plan

1. **Range FETs stay off until the charge pump runs** [V NL, notes/smu-autorange-comparators.md]. All three shunts are then in series (20 mΩ + 2 Ω + 200 Ω). The 200 Ω is an 0805 [V BOM]. 20 mA puts 80 mW in it; 100 mA puts 2 W in it and burns it [I]. Keep the CC limit at 20 mA and loads at 10 mA or less until S7 passes. MAN step 5.3 (100 mA) comes before any pump step: do not run it in that order.
2. **ISET = 0 holds the output at 0 V** [V CS §2]. CC wins the MAX-select. Set ISET before `EN_COS`. MAN step 4.3/4.4 never sets ISET: the VSET ramp would read 0 V.
3. **Fail-high:** if both CV and CC amps stop driving the OR node, COS_ADJ falls and the LDO goes to its 15.56 V ceiling [V CS §2, notes/smu-cv-cc-crossover-spec.md]. `EN_COS` is the only guard. A dead OUT+ buffer does the same through the CV loop. S5 tests it.
4. **No hardware over-voltage trip** [V CS §3g]. Firmware window and K1 only.
5. **`CHRG_PWM` has no pull resistor** [V NL: only the 10 Ω gate resistor and MCU pin 111]. Static high keeps the pump FET on: 12 V across the 470 Ω 1206 is 0.31 W [I], above a 1206 rating. Drive it low in the `pins safe` rung, and never leave it high.
6. **Discharge path is 94 Ω to `GND`** (two 47 Ω 2512 in series) [V NL]. 15 V gives 160 mA and 2.4 W. Pulse only, never with `EN_COS` high.

---

## 1. Stage list

Order: S1 to S11 the analog output, S12 to S14 measurement and calibration, S15 to S19 the rest.

| Stage | What | Input | Supply limit | Load on posts |
|---|---|---|---|---|
| S1 | Reference, VSET DAC, ISET DAC | 24 V | 0.3 A | none, K1 open |
| S2 | Output buck (`VPRE`) | 24 V | 0.3 A | none, K1 open |
| S3 | LDO on at zero, ISET first | 24 V | 0.3 A | none, K1 open |
| S4 | CV sweep, no load | 24 V | 0.5 A | none, K1 open |
| S5 | OUT+ buffer self-test, firmware OVP window | 24 V | 0.5 A | none, K1 open |
| S6 | K1 closed, light loads, pump off | 24 V | 0.5 A | ≤ 10 mA |
| S7 | Charge pump and forced ranges | 24 V | 0.5 A | ≤ 10 mA, then 100 mA |
| S8 | Hardware auto-range | 24 V | 0.5 A | 10 µA to 50 mA |
| S9 | CC limit, CV/CC crossover, 20 mΩ shunt | 24 V | 3.5 A | up to 3 A |
| S10 | Transients, short, foldback, heat, ceiling | 24 V | 3.5 A | up to 3 A |
| S11 | Discharge path | 24 V | 0.5 A | 10 µF to 1000 µF cap |
| S12 | TPC51701 acquisition | 24 V | 0.5 A | resistors |
| S13 | ADS1115, remote sense | 24 V | 1 A | resistors, 1 m leads |
| S14 | Calibration and verification | 24 V | 3.5 A | resistors |
| S15 | Rail monitors, USB-C PD 21 V | 24 V, then USB-C | 0.3 A | none |
| S16 | USB 3.0 link and streaming | 24 V | 0.5 A | none |
| S17 | Front-panel link and display | 24 V via panel | 1 A | none |
| S18 | Logic port and trigger | 24 V | 0.5 A | signal generator |
| S19 | EEPROM, SD, Ethernet | 24 V | 0.5 A | none |

Supply limits are for steady state. The rails need about 4.4 A inrush for 55-65 ms at 24 V (RC §6) [V]. Use the MAN stage 2 procedure to start, then set the stage limit.

---

### S1. Reference, VSET DAC, ISET DAC

**Goal:** both setpoint sources give the right volts before anything can drive the output.

**Preconditions:** MAN stage 3 passed. `EN_LMR`, `EN_COS`, `RELAY_CTRL` low (10 k / 100 k pull-downs, `pins` shows low) [V NL].

**Safety:** output side off. Nothing here can raise `VLDO`.

| Step | Do | Probe | Expect | Source |
|---|---|---|---|---|
| 1.1 | `EN_VREF` high (default by 10 k pull-up) | `+2.5_VREF` at the reference output | 2.5000 V ±1.25 mV | ADR3425 Tokmas md, initial accuracy ±0.05 % [V] |
| 1.2 | none | `INA_REF` | 50.08 mV ±0.3 mV | 2.5 × 1.02 k / (49.9 k + 1.02 k) [V NL]; tolerance [I] |
| 1.3 | `vset raw 0` | `VSET` | 0 to 12 mV | DAC8551 zero-code error ±12 mV max [V datasheet md] |
| 1.4 | `vset raw 32768` | `VSET` | 1.2500 V ±12.5 mV | full-scale error ±0.5 % FSR max [V] |
| 1.5 | `vset raw 63067` | `VSET` | 2.4059 V ±13 mV | code = VSET / 2.5 × 65536 [V CS §3] |
| 1.6 | `vset raw 65535` | `VSET` | 2.49996 V ±12.5 mV | [V] |
| 1.7 | `vset raw` 0 → 65535 in 4096 steps, read each | `VSET` on the DMM, logged | monotonic, step 38.1 µV per code | [I] |
| 1.8 | `iset raw 173` | `ISET` and `CC_REF` | `ISET` 0.1057 V, `CC_REF` = 0.5495 × `ISET` = 58.1 mV | MCU VREF+ (pin 32) is `+2.5_VREF` [V NL]; 82 k / 100 k [V NL, CS §2] |
| 1.9 | `iset raw 0`, 2048, 4095 | same | `ISET` 0, 1.2494, 2.4989 V ±1 %. `CC_REF` reads below 0.5495 × `ISET` with the output off (R65 loads it into the CC amp input, held by D13): exact ratio checked in S3 | [V] 2026-12-13 |

**Firmware:** `Vref`, `Dac8551`, `IsetDac` modules, commands `vref`, `vset raw`, `iset raw`. New.

**Pass:** every row in window. **Fail:** `+2.5_VREF` off: check `EN_VREF`, the reference input. `VSET` stuck: scope `SCK` / `MOSI` / `DAC_SYNCH`, check SPI mode 1 (data on falling edge [V DAC8551 md]). `CC_REF` wrong ratio: check the 82 k / 100 k and the ISET buffer on +5V.

---

### S2. Output buck (`VPRE`)

**Goal:** the pre-regulator starts, sits at its floor and reports power good.

**Preconditions:** S1. `vset raw 0`, `iset raw 0`. `EN_COS` low.

**Safety:** limit 0.3 A. Stop if `VPRE` passes 5.5 V.

| Step | Do | Probe | Expect | Source |
|---|---|---|---|---|
| 2.1 | `en lmr 1` | `VPRE` at its 10 µF caps | 4.80 V (4.75-4.85 V); sim 4.779 V | VFB 0.8 V, 100 k / 20 k on `FB_LM` [V NL, LMR51450 md]; CS §2 |
| 2.2 | none | `PG_LMR` (pin 109, 10 k pull-up to +3.3V) | high | [V NL] |
| 2.3 | scope, 20 MHz BW, spring ground | switch node and `VPRE` ripple | 1.1 MHz ±10 % | 13 kΩ on RT [V BOM, memory smu-switching-frequencies] |
| 2.4 | none | input current | rise of a few mA | [I] |
| 2.5 | `en lmr 0` | `VPRE`, `PG_LMR` | decays, `PG_LMR` low | [I] |

**Firmware:** `SourceEnable` module, command `en lmr 0|1`, `PG_LMR` read. New.

**Pass:** 2.1 to 2.3 in window. **Fail:** `VPRE` high: tracking path (4.02 k + BAT54 into `FB_LM`) pulling FB low [I]. No switching: `EN_LMR` level (EN rising threshold 1.25 V [V LMR51450 md]). Wrong frequency: record it, CS §7 item 34 is still open.

---

### S3. LDO on at zero, ISET first

**Goal:** the LDO enables without a spike and holds 0 V. The CC loop and foldback respond.

**Preconditions:** S2 passing, `VPRE` at its floor.

**Safety:** limit 0.3 A. If `VLDO` passes 1 V at any time, `en cos 0` at once.

| Step | Do | Probe | Expect | Source |
|---|---|---|---|---|
| 3.1 | `en lmr 1`, `iset raw 173`, `vset raw 0` | `CC_REF` | 58 mV | S1 |
| 3.2 | scope `VLDO` and `EN_COS`, single trigger; `en cos 1` | `VLDO` | stays below 60 mV, no spike | CS §2 sequence; MAN 4.3 [V] |
| 3.3 | none | OR node (BAT54C common cathode into 1.87 kΩ and 100 pF) | about 4.4-4.8 V | 0 V out needs the control node near 4.44 V with 787 Ω [I, NL values] |
| 3.4 | wait 10 ms | foldback cap (470 nF, charged from +5V through 100 k) | charges and trips about 6 ms after `EN_COS` | VLDO below 0.65 V holds nothing off [I]; CS §2a |
| 3.5 | none | `CC_REF` after the trip | pulled toward `INA_REF` + Vce | CS §2a [V]; [HW] |
| 3.6 | `en cos 0`, then `en cos 1` | foldback cap | reset by the diode from `EN_COS` | [V NL] |

**Firmware (done 2026-12-13):** `en cos 0|1` refuses unless the buck is on, `PG_LMR` is high, ISET was set from the console since power-up, and VSET is at 0. `en lmr 0` turns `EN_COS` off first, (CS req #22 order). A `PG_LMR` dip with `EN_COS` on is logged only: VPRE tracking dips it for ~9 ms on an output step (S4). Every VSET change ramps at 1 V/ms at OUT+: 418 codes every 100 µs (CS req #22: a step spikes 5.3 V). Full scale takes 15.6 ms. Only the safe state jumps VSET to 0, after `EN_COS` is off.

**Pass:** 3.2 to 3.6. **Fail:** `VLDO` jumps: enable order or ISET not set. `VLDO` sits above 60 mV: the CV amp cannot reach the high end on +5V (TLV9062 V_OH) [I]. Record the OR-node level.

The foldback trip at VSET = 0 is expected [I]. It resets when `EN_COS` cycles.

---

### S4. CV sweep, no load, K1 open

**Goal:** the setpoint law, linearity, tracking buck and ceiling.

**Preconditions:** S3 passing. Firmware ramp limited to 1 V/ms.

**Safety:** limit 0.5 A. Stop if OUT+ passes 15.8 V. K1 open; the posts stay dead.

Law [V CS §3, NL]: VSENSE = 0.159824 × OUT+ + 8.501 mV, so OUT+ = (VSET − 8.501 mV) / 0.159824. One code is 237.9 µV at the output.

| Step | Do | Probe | Expect | Source |
|---|---|---|---|---|
| 4.1 | `iset ma 20`, `en cos 1`, `vout 1.000` | OUT+ at the K1 contact pin or its 47 µF | 1.000 V ±0.15 V | uncalibrated window [I]: DAC ±12 mV and ±0.5 % FS ×6.26, sim error −52.8 mV at 0.5 V (RC §1) |
| 4.2 | `vout` 5, 10, 15 | OUT+ | ±0.15 V each; sim errors −37.4 mV at 5 V, −4.0 mV at 15 V | RC §1 [V sim] |
| 4.3 | same points | `VLDO`, `VPRE` | `VPRE` − `VLDO` ≈ 0.4 V above about 5 V; floor 4.80 V below | CS §2 tracking [V] |
| 4.4 | sweep 0 to 15 V in 0.5 V steps | OUT+ on the DMM | linear fit residual ≤ 5 mV | [I] |
| 4.5 | `vset raw 65535` | OUT+ | 15.31 to 15.71 V; nominal 15.566 V | COS29752 Vref 1.22-1.252 V [V datasheet md]; CS §2 |
| 4.6 | `vout 0` | OUT+ | ≤ 30 mV after it settles | [I] |
| 4.7 | scope, 20 MHz BW | `VPRE` ripple, OUT+ noise at 15 V | record | CS §7 open, no-AA decision (memory smu-no-antialiasing) |

No external load is needed: two MMBT3904 sinks on `VLDO` draw 12.12 mA [V NL, CS §2].

**Firmware:** `vout <V>` with ramp, OUT+ window check. Uses `CFG_CV_GAIN`, `CFG_CV_OFFSET_V`, `CFG_VSET_RAMP_V_PER_MS`.

**Pass:** 4.1 to 4.6. **Fail:** error grows with voltage: divider (1 M, 191 k, 47 M to +2.5_VREF on `VSENSE`), or OUT+ buffer gain. Output stuck near 15.5 V: buffer dead or CV amp saturated: power off, go to S5 checks by DMM. Ceiling below 15.0 V: see conflict C6.

---

### S5. OUT+ buffer self-test and firmware OVP window

**Goal:** prove the protection that must run before every enable.

**Preconditions:** S4. ADS1115 and a single-channel TPC51701 read work (S12 steps 12.1 to 12.3 and S13 step 13.1 can be pulled forward for this).

**Safety:** limit 0.5 A, K1 open.

| Step | Do | Probe | Expect | Source |
|---|---|---|---|---|
| 5.1 | `vout 5`, `cal 1` (`CAL_VOLT_MOS` high, 300 Ω to the photo-MOS LED) | `SENSE+` vs OUT+ | equal within 10 mV | GAQY221S across OUT+ and `SENSE+` [V NL] |
| 5.2 | `ads` | AIN0 `SENSE_DIV`, AIN1 `OUT_DIV` | both 0.625 V (×0.125), agree within 0.5 % after 46 ms | CS §3aa; 8 × 47 k chains, 100 nF [V NL] |
| 5.3 | `adc 3` | `LDO_VOLT` | OUT+ × 0.153976 = 0.770 V | 1 M / 182 k, buffer, 22 Ω [V NL] |
| 5.4 | `selftest` | console | PASS | CS §3aa mandatory self-test |
| 5.6 | `ovp 6`, then `vout 7` | K1 command, `EN_COS` | firmware refuses or trips: `EN_COS` low, K1 open, fault logged | CS §3g |
| 5.7 | `cal 0` | — | — | — |

**Firmware:** `Ads1115`, `Adc51701` (single channel), `SelfTest`, `Ovp`. The self-test runs inside the `en cos 1` path, not only on command.

**Pass:** 5.1 to 5.4 and 5.6. **Fail:** stop all output work. A failed self-test means the CV loop may run to 15.56 V.

---

### S6. K1 closed, light loads, pump off

**Goal:** first current out of the posts, on the 300 µA range with all shunts in series.

**Preconditions:** S5 passing. `CHRG_PWM` held low. CC limit 20 mA.

**Safety:** limit 0.5 A. Loads ≤ 10 mA. The 200 Ω 0805 sees ≤ 20 mW at 10 mA [I].

| Step | Do | Probe | Expect | Source |
|---|---|---|---|---|
| 6.1 | `k1 1` at `vout 0` | coil click; `RELAY_CTRL` (PD9, pin 70) high | `PWR_OUT` = OUT+ | K1 coil from +12V, low side by `RELAY_CTRL` [V NL] |
| 6.2 | `vout 5`, posts open | `PWR_OUT` at the red post | 5.00 V ±0.15 V | S4 |
| 6.3 | 1 MΩ load | `PWR_OUT` | 5 µA; same voltage within 5 mV | [I] |
| 6.4 | 10 kΩ, then 1 kΩ load | `PWR_OUT`, `VLDO` | 0.5 mA and 5 mA; `VLDO` rises by I × 202 Ω (0.1 V, 1.0 V) | three shunts in series [I] |
| 6.5 | 1 kΩ, `vout 10` | `PWR_OUT` | 10 mA, `VLDO` ≈ 12 V | [I] |
| 6.6 | `vout 0`, `k1 0` | `PWR_OUT` | falls; contacts open with no current | [I] |

**Firmware:** `Relay` module: `k1 0|1` refuses unless `EN_COS` is high, the self-test passed and OUT+ is within 0.5 V of the target.

**Pass:** 6.2 to 6.6. **Fail:** `PWR_OUT` sags with load: CV loop on `OUT+_BUF` not holding through 202 Ω; check `VLDO` headroom.

---

### S7. Charge pump and forced ranges

**Goal:** the gate supply for both range FETs, then each range by command.

**Preconditions:** S6. `MCU_OVERWRITE_MOS` low. `MOS_CTR1`, `MOS_CTR2` low.

**Safety:** limit 0.5 A. CC limit 20 mA until 7.4 passes. `CHRG_PWM` never static high.

Switch map [V NL + TPI3A412ZHEX datasheet p1-2]: control A1 is `MCU_OVERWRITE_MOS`. Low: the 2 Ω-bypass driver takes `MID_CMP`, the 200 Ω-bypass driver takes `HIGH_CMP`. High: they take `MOS_CTR1` and `MOS_CTR2`. Control A0 is `MID_CMP`: low forces the `HIGH_CMP` comparator input to +3.3V.

| Step | Do | Probe | Expect | Source |
|---|---|---|---|---|
| 7.1 | `vout 5`, `pump 1` (TIM on `CHRG_PWM` PE0, 250 kHz, 15 %) | `CHRG_PWM` on the scope | 250 kHz, 15 % duty, 0-3.3 V | notes/smu-autorange-comparators.md [V] |
| 7.2 | none | `CHR_PMP_VCC` (220 nF to `VLDO`) | `VLDO` + 8.6 to 10.7 V | notes/smu-gate-drive-locked.md [V] |
| 7.3 | `pump` | `CHR_PMP_VMON` (PC5, ×0.0909) on the MCU ADC | (`VLDO` + 8.6-10.7 V) × 0.0909 | 100 k / 10 k [V NL] |
| 7.4 | `vout 0`, `vout 15`, pump running | `CHR_PMP_VCC` − `VLDO` | stays 8.6-10.7 V at both ends | [HW] |
| 7.5 | `range force high` (`MCU_OVERWRITE_MOS` 1, `MOS_CTR1` 0, `MOS_CTR2` 0) | gate-source of both bypass FETs | 9.0-10.3 V | notes/smu-gate-drive-locked.md; LOW = bypass on [I] |
| 7.6 | 1 kΩ at 5 V | `VLDO` − `PWR_OUT` | ≈ 5 mA × 20 mΩ (0.1 mV) + FET Rds | [I] |
| 7.7 | `range force mid` (`MOS_CTR1` 1, `MOS_CTR2` 0) | `INA_IN_MID` amp output | 50.08 mV + 5 mA × 2 Ω × 20 = 0.250 V | INA240A1 gain 20 [V] |
| 7.8 | `range force low` (both 1), 100 kΩ at 5 V | `INA_IN_HIGH` amp output | 50.08 mV + 50 µA × 200 Ω × 20 = 0.250 V | [I] |
| 7.9 | `range force high`, 50 Ω at 5 V (100 mA), CC 200 mA | `INA_IN_LOW` amp output | 50.08 mV + 0.1 A × 20 mΩ × 20 = 90.1 mV | [I]; falls below pedestal: 20 mΩ reversed (MAN 5.3) |
| 7.10 | `pump 0` with a load attached | — | **never**: refuse in firmware when I > 20 mA | hazard 1 |

**Firmware:** `ChargePump` (timer on PE0, PWM mode, PC5 monitor), `Range` (`MCU_OVERWRITE_MOS`, `MOS_CTR1`, `MOS_CTR2`, reads `HIGH_CMP` PF2, `MID_CMP` PC6). `pump 0|1`, `range auto|force high|mid|low`.

**Pass:** 7.1 to 7.9. **Fail:** pump voltage low: 470 Ω / 33 Ω / 3.3 nF path, diode to `CHR_PMP_VCC`. FET not on: level shifter (33 k / 10 k, 220 k / 470 k) or 13 V gate clamp. Polarity reversed: swap the meaning of `MOS_CTR` in firmware and record it.

---

### S8. Hardware auto-range

**Goal:** the comparators pick the range with the pump on and `MCU_OVERWRITE_MOS` low.

**Preconditions:** S7. `range auto`.

**Safety:** limit 0.5 A, CC limit 100 mA. Resistive loads only, not an electronic load in CC mode (RC §4.1 #12).

| Step | Do | Probe | Expect | Source |
|---|---|---|---|---|
| 8.1 | 5 V, decade box from 1 MΩ down | `HIGH_CMP`, `MID_CMP` (console), ammeter in series | low → mid trip; record I_up and I_down | three conflicting figures, C4 |
| 8.2 | continue down to 100 Ω | same | mid → high trip; record | C4 |
| 8.3 | repeat at 1, 10, 15 V | same | trip shift with voltage | RC §1: 0.48 mA at 0.5 V to 0.17 mA at 15.2 V [V sim] |
| 8.4 | park in the chatter band (200-230 µA) | `HIGH_CMP` on the scope | no oscillation | memory smu-autorange-chatter: 47 nF fix [V NL: 4.7 k + 47 nF] |
| 8.5 | range-change step | `PWR_OUT` on the scope | +63.6 mV low → mid, +48.5 mV mid → high, recovers | RC §1 [V sim] |

**Firmware:** `range` prints both comparator levels and the active range. Log edges with time stamps.

**Pass:** trips monotonic, hysteresis present, no chatter, steps within ±50 % of sim. **Fail:** chatter: check the 47 nF; record the band. Trips far off: record and update CS §3c.

---

### S9. CC limit, crossover, 20 mΩ shunt

**Goal:** the current source and the CV/CC handover up to 3 A.

**Preconditions:** S8 passing, pump on, `range auto`.

**Safety:** supply limit 3.5 A at 24 V. Power resistors on a heat sink. Thermocouple or IR on the COS29752. Stop at 100 °C case.

CC law [V CS §2, NL]: ISET = (0.05008 + 0.4 × I) / 0.5495. 839 µA per ISET code. CC senses the 20 mΩ amp only (notes/smu-cc-sense-high-range-only.md).

| Step | Do | Load | Expect | Source |
|---|---|---|---|---|
| 9.1 | `vout 5`, `iset ma 1`, 10 , 100 | 0 Ω via ammeter (DMM 10 A input) | worst case 2.11, 10.07, 100.3 mA for 2, 10, 100 mA | RC §1 CC accuracy [V sim] |
| 9.2 | `iset a 1`, 2 Ω 25 W | 2 Ω | 1.000 A ±1 % | [I] |
| 9.3 | `iset a 3` | 2 Ω | 2.9986 A | RC §1 [V sim] |
| 9.4 | `vout 10`, `iset a 2`, sweep 10 Ω → 2 Ω | rheostat or resistor steps | CV flat to 2 A, then CC at 1.9988 A, no overshoot at handover | RC §1; notes/smu-cv-cc-crossover-spec.md |
| 9.5 | CC at 50 mA while the load crosses the 30 mA range edge | 100 Ω → 50 Ω | stays in CC, range moves cleanly | notes/smu-cc-sense-high-range-only.md bench check |
| 9.6 | 3 A, 5 min | 2 Ω | `VPRE` − `VLDO` ≈ 0.4 V, LDO warm, not tripping | CS §2 |

**Firmware:** `iset ma|a <x>` from `CFG_INA_GAIN`, `CFG_R_SHUNT_HIGH`, `CFG_ISET_DIV`. Status shows CV or CC (compare OUT+ with the target).

**Pass:** 9.1 to 9.6. **Fail:** CC 3 A far off: INA gain or ISET ratio; calibrate in S14. Overshoot at handover: scope the OR node.

---

### S10. Transients, short, foldback, heat, ceiling

**Goal:** the sim limits on the real board.

**Preconditions:** S9. Supply limit 3.5 A.

**Safety:** short only with the 3 A limit set. Electronic load in CR mode or a MOSFET switch for steps.

| Step | Do | Expect | Source |
|---|---|---|---|
| 10.1 | load step 0 → 2.92 A at 15 V | dip ≈ 141 mV, within 10 mV in 26 µs | RC §1 [V sim] |
| 10.2 | same at 5 V | dip ≈ 136 mV | RC §1 |
| 10.3 | 20 mΩ short at 5 V, 3 A limit | CC, then foldback to 70-92 mA after ≈ 6 ms | CS §2a; sim 92 mA at 5.98 ms |
| 10.4 | remove the short, cycle `EN_COS` | output returns | foldback reset by `EN_COS` diode [V NL] |
| 10.5 | Done in S9.6: 3 A at 3 V, 5 min, heatsink | 83 °C settled, no shutdown [V]. Below ~3 V F22 caps the LDO at 5 W | S9.6 |
| 10.6 | full code at 2.7 A and 3 A | ≥ 15.000 V wanted; worst case 14.965 V at 2.7 A | RC §7.3; C6 |
| 10.7 | loop gain: inject 10 mV via 10 Ω in the `VSENSE` path, or a load step ring-down | crossover ≈ 18.7 kHz, PM ≈ 129° | RC §1 (sim only) [HW] |

**Firmware:** nothing new. Optional `log` of OUT+ and current at 400 kSPS once S12 works.

**Pass:** 10.1 to 10.4 and 10.6 (10.5 done in S9.6). **Fail:** ringing on steps: check the 100 pF on the OR node, the 220 pF on CC. Foldback missing: S3 steps.

---

### S11. Discharge path

**Goal:** empty a DUT capacitor after the output turns off.

**Preconditions:** S10. `EN_COS` low, VSET 0.

**Safety:** 94 Ω at 15 V is 160 mA, 2.4 W in total, 1.2 W in each 47 Ω 2 W resistor (1.3 W at 15.6 V): within rating, may run continuously (owner 12-14). Never with `EN_COS` high. Guard time-out 10 s [I].

| Step | Do | Expect | Source |
|---|---|---|---|
| 11.1 | charge a 1000 µF cap to 15 V on the posts; `vout 0`, `en cos 0` | `PWR_OUT` holds | [I] |
| 11.2 | `dis 1`: `RELAY_CTRL_FET` (PA8) high, then `RLY_FET` (PD11) high | `PWR_OUT` falls with τ = 94 ms | RLY1 contact + 47 Ω + 47 Ω + power FET [V NL] |
| 11.3 | `dis 0` after `PWR_OUT` < 0.5 V | both low | [I] |

**Firmware:** `Relay` adds `dis`. Refuse while `EN_COS` is high. Runs at least `CFG_DISCHARGE_MIN_MS` 1 s, then stops below 0.5 V on SENSE+ (needs the sense lead on the cap; without it the fixed 1 s); guard time-out `CFG_DISCHARGE_MAX_MS` 10 s (fault `discharge_timeout`). Option `dis auto 1|0` (default off, `Relay::setAutoDischarge`): discharge starts on every EN_COS fall.

**Pass:** τ within ±20 %. **Fail:** no discharge: check both commands, RLY1 coil from +12V.

---

### S12. TPC51701 acquisition

**Goal:** deterministic sampling of the active current range and the output voltage.

**Preconditions:** S4 for single readings; S8 for range-following scans.

| Step | Do | Expect | Source |
|---|---|---|---|
| 12.1 | single conversion of each channel, output off | IN0-IN2 at the pedestal, code ≈ 1313 (50.08 mV / 38.147 µV) | CS §3a; CFG 0x3C59 \| ch << 7 [V TPC51701 md] |
| 12.2 | `adc 3` at 15 V | 15 × 0.153976 = 2.3096 V | [V NL] |
| 12.3 | `adc 4` at 24 V in | 2.000 V (×0.0833) | 9.09 k / 109.09 k [V NL] |
| 12.4 | CNV from TIM9_CH3 on PB12, 800 kSPS aggregate | jitter < 10 ns on the scope | CS §3d, §3f |
| 12.5 | scan I_active, V at 800 kSPS, DMA | 400 kSPS per channel, uniform | memory smu-sample-rate-400ksps |
| 12.6 | noise at 0 A, each range | ≈ 158 / 111 / 91 nA rms low range at 800 / 400 / 267 kSPS | RC §1 [V sim] |
| 12.7 | `VPRE` ripple alias | 1.1 MHz folds to 300 kHz at 800 kSPS | memory smu-switching-frequencies |

Data lag: the read during conversion N returns N−1; a CFG write applies to N+1 [V TPC51701 md]. SPI mode 0 for the ADC, mode 1 for the DAC on the same `SCK` / `MOSI` [V].

**Pass:** 12.1 to 12.5. **Fail:** codes shifted by one channel: lag handling.

---

### S13. ADS1115 and remote sense

| Step | Do | Expect | Source |
|---|---|---|---|
| 13.1 | read config at 0x48, EEPROM at 0x50 | ACK | [V NL] |
| 13.2 | AIN3 | `+2.5_VREF` 2.500 V (ADS1115 PGA ±4.096 V) | [V NL] |
| 13.3 | 1 m leads, 1 A, sense leads at the load on the 4-pin sense connector | AIN0 `SENSE_DIV` lower than AIN1 `OUT_DIV` by the lead drop × 0.125 | notes/smu-remote-sense.md |
| 13.4 | firmware sense correction | load voltage within 2 mV of target after settling | CS §3b; slow loop (46 ms) |
| 13.5 | AIN2 `SENSE−` with the lead in | lead drop on the return | 4.7 k + clamp [V NL] |

**Firmware:** `Ads1115` continuous mode, `RDY_AD` (PA9) interrupt; sense correction loop on V3F or V5F.

---

### S14. Calibration and verification

**Goal:** published specs are calibrated specs (RC §5 item 4). Relay open first, then full sweep (RC §5 item 15).

| Step | Do | Expect |
|---|---|---|
| 14.1 | 6.5-digit DMM on OUT+, K1 open: VSET gain and offset, 2 points, then 16-point check | residual ≤ 1 mV [I] |
| 14.2 | `LDO_VOLT` and ADS1115 gain/offset against the same DMM | [I] |
| 14.3 | each current range against a reference resistor and DMM: zero, 50 %, 90 % FS | [I] |
| 14.4 | zero-load current curve 0-15 V (≈ 97.6 µA at 15 V) stored as a correction | RC §1, MAN 4.8 |
| 14.5 | ISET gain/offset at 1 mA, 10 mA, 100 mA, 1 A, 3 A | notes/smu-cc-sense-high-range-only.md |
| 14.6 | store to EEPROM (BL24C32, 0x50) with a CRC; reload after power cycle | [I] |
| 14.7 | INA240 bias step (found S8.3, 2026-12-14): the 3 amps run on +3.3V, so above ~3.5 V OUT+ each input pin on `20mR_OUT`, `2R_OUT` and `OUT+` draws ~75 µA instead of ~15 µA (datasheet Fig 7-14). K1 open: zero-load current per range (low, mid, high) at 0-15 V, 20-50 mV steps over 3-4.5 V, 0.5 V elsewhere. Table per range, firmware subtracts the value interpolated at measured OUT+. Run the table twice; the difference is the residual. Then check with a pot at 1, 5, 9 V | before: IN1 +8 mV (≈ 200 µA) step between 3 and 4 V, no load [V]. After: residual within 100 nA in the low range [I] |

**Firmware:** `Cal` module and format (not defined anywhere yet, RC §7 gaps).

---

### S15. Rail monitors and USB-C PD 21 V

| Step | Do | Expect | Source |
|---|---|---|---|
| 15.1 | `PSU_VMON` on PA6 (MCU ADC, VREF+ 2.5 V) at 21, 24, 26 V | × 0.0833 | [V NL] |
| 15.2 | `USB_DET` (PE2, 75 k / 100 k), `PSU_OK` (PE1), `PD_OK` (PF14) | follow the inputs | [V NL] |
| 15.3 | USB-C from a PD source, terminal off | board boots on 5 V, MCU runs PD on `USB_CC1` / `USB_CC2` (PB3 / PB4) | memory smu-usb-pd-21v-only |
| 15.4 | request 21 V 3 A | contract or output stays off; any other offer refused | CS §6; locked |

Ask the owner which charger: 21 V is usually only a PPS range (RC §6) [I].

### S16. USB 3.0

Enumerate as a SuperSpeed device (EVT CH372Device first), then the own descriptor; measure MB/s. USB 2.0 pair is not joined to the MCU (C1).

### S17. Front-panel link

UART2 `TX_TO_DISPLAY` (PA2) / `RX_FROM_DISPLAY` (PA3), 1 Mbaud hello, then key events and RTC sync (CS §5a). Panel stages are in MAN §6 and §12.

### S18. Logic port and trigger

`OE_LL` (PC0), `OE_BUF` (PF12), `TRIG_MCU` (PF7), `TRIG_DIR` (PC2). Trigger connector is a 2-pin terminal with 220 Ω and TVS [V NL], see C9. Check level translation at 1.8, 3.3 and 5 V with the signal generator.

### S19. EEPROM, SD, Ethernet

EEPROM: IDs and a write/read pattern. Ethernet and SD clips: the 6 checks in `firmware/main-h417/reports/S19-ethernet-sd-report.md`. No analog risk before check 5.

---

## 2. Firmware work list, in order

Done 2026-12-13 [V on the board]: F0 (`CHRG_PWM` low in `pins safe`), F1 (`vref`), F2 (`Spi2`: SPI2 + DMA1 ch3/ch4, rung `spi2`, command `spi`), F3 (`vset raw`, DAC8551 over SPI2 DMA), F4 (`iset raw`, MCU DAC1). All drivers follow the MAIN RULE in `PowerAnalyzer/AGENTS.md`: no waits, no bit-banging, DMA. Console on USART7 DMA. The rest below does not exist yet.

Nothing below F4 exists yet. Present: rungs Clock, Vio, DebugUart, Pins, Cores; console `?`, `boot`, `check`, `faults`, `clear`, `retain`, `sleep`, `stay`, `reboot`, `ver`, `pins`, `cores` [V FW]. `Arduino_h417` has `pinMode` / `digitalWrite` only [V].

Each module: `begin()`, `verify()` that reads back, console commands; rung appended in `src/v3f/Ladder.cpp`; constants in `include/board_config.h`; pins from `board_pins.h` [V AGENTS.md].

| # | Module / rung | Pins (board_pins.h) | Commands | board_config.h constants | Stage |
|---|---|---|---|---|---|
| F0 | `Pins` safe list: add `CHRG_PWM` low, keep `MOS_CTR1/2` low | `PIN_CHRG_PWM` (PE0) | `pins` | — | before S1 |
| F1 | `Vref` | `PIN_EN_VREF` (PD10) | `vref 0\|1` | `CFG_VREF_V` 2.500 | S1 |
| F2 | `Spi2` shared bus, mode switch per device | `PIN_SCK` PB13, `PIN_MISO` PB14, `PIN_MOSI` PB15 | — | `CFG_SPI2_HZ_DAC` ≤ 20 MHz, `CFG_SPI2_HZ_ADC` | S1 |
| F3 | `Dac8551` (mode 1, 24-bit frame, PD = 00) | `PIN_DAC_SYNCH` (PB11) | `vset raw <code>` | `CFG_DAC_FS_V` 2.5, `CFG_DAC_BITS` 16 | S1 |
| F4 | `IsetDac` (MCU DAC1 on PA4, VREF+ = 2.5 V) | `PIN_ISET` (PA4) | `iset raw <code>`, `iset ma`, `iset a` | `CFG_ISET_DIV` 0.5495, `CFG_INA_GAIN` 20, `CFG_R_SHUNT_HIGH` 0.020, `CFG_INA_REF_V` 0.05008, `CFG_ISET_BOOT_MA` 20 | S1 |
| F5 | `SourceEnable` with interlocks | `PIN_EN_LMR` PF5, `PIN_PG_LMR` PF4, `PIN_EN_COS` PF3 | `en lmr`, `en cos`, `src` status | `CFG_PG_TIMEOUT_MS`, `CFG_VPRE_FLOOR_V` 4.80 | S2-S3 |
| F6 | `Vout` setpoint with ramp | (DAC) | `vout <V>` | `CFG_CV_GAIN` 0.159824, `CFG_CV_OFFSET_V` 0.008501, `CFG_VSET_RAMP_V_PER_MS` 1.0, `CFG_VOUT_MAX_V` 15.0 | S4 |
| F7 | `Ads1115` (I2C on PD12/PD13, 0x48) | `PIN_SCL`, `PIN_SDA`, `PIN_RDY_AD` (PA9) | `ads` | `CFG_ADS_ADDR` 0x48, `CFG_DIV_OUT` 0.125, `CFG_ADS_SETTLE_MS` 46 | S5 |
| F8 | `Adc51701` single reads (mode 0, CFG word, N−1 lag) | `PIN_ADC_CONVERSION` (PB12), SPI2 | `adc <ch>` | `CFG_ADC_CFG_BASE` 0x3C59, `CFG_ADC_LSB_V` 38.147e-6, `CFG_DIV_LDO_VOLT` 0.153976, `CFG_DIV_PSU` 0.08333 | S5 |
| F9 | `SelfTest` (cal switch, compare `SENSE_DIV` / `OUT_DIV`) | `PIN_CAL_VOLT_MOS` (PD3) | `cal 0\|1`, `selftest` | `CFG_SELFTEST_TOL` | S5 |
| F10 | `Ovp` window, opens K1 and drops `EN_COS` | — | `ovp <V>` | `CFG_OVP_MARGIN_V` | S5 |
| F11 | `Relay` K1 + discharge | `PIN_RELAY_CTRL` PD9, `PIN_RELAY_CTRL_FET` PA8, `PIN_RLY_FET` PD11 | `k1`, `dis` | `CFG_K1_SETTLE_MS`, `CFG_DISCHARGE_MAX_MS` 10 s guard | S6, S11 |
| F12 | `ChargePump` (timer PWM on PE0, ADC on PC5) | `PIN_CHRG_PWM`, `PIN_CHR_PMP_VMON` | `pump` | `CFG_PUMP_HZ` 250000, `CFG_PUMP_DUTY_PCT` 15, `CFG_PUMP_VMON_DIV` 0.0909, `CFG_PUMP_MIN_V` 8.6 | S7 |
| F13 | `Range` force and monitor | `PIN_MCU_OVERWRITE_MOS` PA11, `PIN_MOS_CTR1` PA12, `PIN_MOS_CTR2` PA10, `PIN_HIGH_CMP` PF2, `PIN_MID_CMP` PC6 | `range auto\|force ...` | `CFG_R_SHUNT_MID` 2.0, `CFG_R_SHUNT_LOW` 200 | S7-S8 |
| F14 | `Acq` TIM9_CH3 CNV + DMA scan, range-following | PB12 AF8 | `acq start\|stop`, `log` | `CFG_ACQ_SPS` 800000 | S12 |
| F15 | `Sense` remote-sense correction | (ADS1115) | `sense 0\|1` | `CFG_SENSE_MAX_DROP_V` | S13 |
| F16 | `Cal` store/load (EEPROM 0x50, CRC) | I2C | `cal save\|load\|show` | `CFG_EEPROM_ADDR` 0x50 | S14 |
| F17 | `RailMon` (MCU ADC PA6, PE1, PE2, PF14) | `PIN_PSU_VMON`, `PIN_PSU_OK`, `PIN_USB_DET`, `PIN_PD_OK` | `rails` | `CFG_PSU_MIN_V`, `CFG_PSU_MAX_V` | S15 (can go first, MAN 3.5) |
| F18 | `UsbPd` sink, 21 V 3 A only | `PIN_USB_CC1` PB3, `PIN_USB_CC2` PB4 | `pd` | `CFG_PD_MV` 21000, `CFG_PD_MA` 3000 | S15 |
| F19 | USB 3.0 device, then panel UART, logic, trigger, SD, Ethernet | — | — | — | S16-S19 |
| F20 | **Done in code 12-16, not flashed** ([report](../firmware/main-h417/reports/F20-low-hold-report.md)). `Range` low-range extend: hold LOW while the corrected low-range reading (`INA_IN_HIGH` minus the 14.7 bias table at OUT+) is under ~0.4 mA. The INA240 bias step makes the hardware leave LOW at 0.175 mA at 14 V instead of ~0.45 mA (S8.3), costing ~100x resolution between 0.17 and 0.45 mA above ~3.5 V. Hardware up-range on a fast rise (`MID_CMP`, `HIGH_CMP` falling ISR) stays; release at once when the reading passes the limit. Check transient burden in low up to 0.45 mA (≤ 90 mV) in S10 | `PIN_MCU_OVERWRITE_MOS`, `PIN_MOS_CTR1/2` | `range extend 0\|1` | `CFG_LOW_EXTEND_MA` 0.40 | after S14 (needs 14.7) |
| F21 | `Fold` short guard: a short folds the current to ~67 mA whatever the limit (S9.1). The foldback holds the current down while K1 opens. Trip: measured current over the limit by a margin for ~1 ms, in any range. Action: open K1, `EN_COS` low, fault code. Bench: 1 mA limit, short, K1 opens, no current after it | `PIN_RELAY_CTRL`, `PIN_EN_COS` | `fold 0\|1`, `faults` | `CFG_ILIM_TRIP_MARGIN_MA`, `CFG_ILIM_TRIP_MS` 1 | S9 |
| F22 | `Pldo` LDO power limit: below ~4.4 V out the buck stays at its 4.8 V floor and the LDO burns the gap (S9.6: 5.3 W, 96 °C in 40 s bare, 83 °C settled with heatsink). Limit the current to I_max = 5 W / (VPRE − VLDO), capped at the set limit: 3 A above ~3.1 V, 1.8 A at 2 V, 1.3 A at 1 V, 1.04 A at 0 V. Recompute every control tick, lower the CC setpoint, flag `PLIM` in status. Bench: 0 V, 3 A, KP CV, current held at ~1.04 A, LDO ≤ ~80 °C. Later: try a lower buck floor (datasheet unclear below 4.8 V); if it holds, raise the allowed current | `VPRE`, `VLDO` ADC, `ISET` DAC | `plim 0\|1`, `status` | `CFG_LDO_PMAX_W` 5.0, `CFG_BUCK_FLOOR_V` 4.8 | S9 |
| F23 | `LcdSim` PC display model: the UI and ILI9488 driver build for the PC (env `native_ui`). The two FSMC writes (command at `0x60000000`, data at `0x60080000`) go to a software ILI9488: CASET/PASET window, MADCTL rotation, COLMOD RGB666, RAMWR, sleep/display on. GPHA has a small model or a software path in this build. Output: a 320x480 PNG per screen, shown on the ui-mockup screen board. Check: the same command bytes render the same image the panel shows | none (PC build) | `pio run -e native_ui` | `CFG_LCD_W` 320, `CFG_LCD_H` 480 | S17 |
| F24 | `Shot` screenshot from the board: the H417 keeps the frame in SRAM (320x480, RGB565 307 KB or RGB666 460 KB) and sends it over USB on command, DMA, never blocking the UI. A PC tool saves it as PNG. The panel cannot be read back: its RD pin is tied to +3.3V on the front panel (netlist 12-14) | `CSX`, `WRX`, `D/CX`, `D0-D7` (write only) | `shot` | `CFG_SHOT_CHUNK` | S16/S17 |
| F25 | `Legible` UI legibility check: every text the UI draws, its cap height in px, mm and arcmin at 50 and 70 cm (panel 0.153 mm/px), contrast after RGB666, against human-factors minimums per class (readout, value, label, tab). Real-size view on the owner's monitor with a too-small overlay. Rule block for DISPLAY-UI-SPEC | none (PC build) | `lcd_legibility` | min sizes per class | S17 |
| F26 | `Fonts` brand display fonts: Barlow (text, tabular figures for readouts) and JetBrains Mono (console) rasterized per size with 4-bit anti-aliasing, hand-tuned to whole pixels on the 0.153 mm panel, sizes from F25. Backlight note: the backlight is switched by `PWM_BACKLIGHT` from the front-panel V203 (PB6, low-side FET on `LCD_LEDK`), not by the H417: brightness goes over the panel UART | none | `lcd screen font` | font size set | S17 |

Interlocks in firmware (all [I], from CS §2, §3g, §3aa):

- `en cos 1` needs: ISET set, `PG_LMR` high, self-test passed (after S5).
- `k1 1` needs: `EN_COS` high, OUT+ within 0.5 V of the target.
- `pump 0` refused while measured current > 20 mA. `range force` refused with the pump off.
- Any OUT+ sample outside the window: `EN_COS` low, K1 open, fault code.
- Boot and fault state: VSET 0, ISET 0, `EN_COS` low, `EN_LMR` low, K1 and RLY1 open, `CHRG_PWM` low.

Fault codes go in `include/board_faults.h` (only `FAULT_V5F_LOST` = 32 exists [V]).

---

## 3. Conflicts and open questions

| # | Topic | Side A | Side B | Action |
|---|---|---|---|---|
| C1 | USB 2.0 to SWD 0 Ω links | `BRINGUP-PLAN.md`, `MASTER.md`, MAN: fitted (PnP 11-26); BOM lists the two 0 Ω on the order | `DECISIONS.md` 2026-12-13, CS §0a, `PowerAnalyzer/AGENTS.md`: not fitted (owner) | [HW] look at the board. Owner's newer word wins |
| C2 | Crystal load caps | CS §7 N7: "12 pF DONE" | NL and BOM: 20 pF (four parts) | [HW] measure HSE error (MAN 3.3) |
| C3 | VIO18 VSEL | `MASTER.md`, MAN: CS says 011b | CS §7 and FW `CFG_VIO_VSEL` MODE7: 111b | 111b in firmware; fix the stale lines |
| C4 | Auto-range thresholds | CS §0 banner: 247.6 / 393.6 µA "on the 2 Ω shunt" | CS §3c table: 0.444 / 29.99 mA; RC §1 sim: 0.17-0.48 mA and 30.0-30.5 mA; NL: the 59.98 mV comparator watches the 20 mΩ amp, so ≈ 24.8 mA by arithmetic [I] | measure in S8, replace all three |
| C5 | Remote-sense channels | `notes/smu-remote-sense.md`: AIN0 force, AIN1 sense+, AIN3 star ground | NL: AIN0 `SENSE_DIV`, AIN1 `OUT_DIV`, AIN2 `SENSE−` via 4.7 k, AIN3 `+2.5_VREF` | use NL; update the note |
| C6 | Output ceiling | CS: 15.566 V nominal, 15.309 V worst case, "fine as built" | `simulations/output-stage-2026-11-15/fix-ceiling-tolerance/README.md` via RC §7.3: 15.032 V no load, 14.965 V at 2.7 A with 1 % adjust resistors | BOM shows 0.1 % parts on the 9.09 kΩ and 787 Ω (RT0402B..) [V BOM], so the fix may be in [I]. [HW] S4.5 and S10.6 |
| C7 | 0 V needs the CV amp high | `notes/smu-cv-cc-crossover-spec.md`: 806 Ω, 4.372 V, 60 mV margin | NL and live schematic: 787 Ω, so ≈ 4.44 V against TLV9062 V_OH on +5V [I] | [HW] S3.3, S4.6 |
| C8 | ISET scale | `notes/smu-cc-sense-high-range-only.md`: 763 µA/code, ÷2, code 164 = 0 A | CS §2: 0.5495, 839 µA/code; NL 82 k / 100 k; MCU VREF+ on `+2.5_VREF` | use CS; calibrate in S14 |
| C9 | Trigger connector | CS §6: SMA | NL: 2-pin terminal, 220 Ω, TVS | update CS |
| C10 | ADC_CONVERSION pin | CS §4 warning: on PD9, no timer | NL and CS §3f: PB12 (TIM9_CH3); PD9 is `RELAY_CTRL` | delete the CS §4 warning |
| C11 | Discharge | docs: "RLY1 discharge" | NL: needs `RELAY_CTRL_FET` (coil) and `RLY_FET` (FET) | firmware drives both (F11) |
| C12 | MAN stage order | MAN 4.3-4.4: no ISET before the ramp; MAN 5.3: 100 mA before any pump step | CS §2: ISET = 0 forces 0 V; pump needed for bypass FETs | follow this plan's S3 and S7 order; fix MAN |
| C13 | VPRE tracking resistor | `notes/smu-buck-ldo-source-stage.md`: 3.32 k | NL, BOM: 4.02 k | floor 4.80 V either way; update the note |
| C14 | CS §3aa divider load | CS: CV divider loads OUT+ (12.594 µA) | NL: divider on `OUT+_BUF` | note already says it; zero-load current re-measured in S14.4 |
| C15 | `CHRG_PWM` safe state | FW `Pins.cpp`: not in the safe list | NL: no pull resistor | add to F0 |
| C16 | System bootloader pins | CS §6: USB update via system bootloader | RC §7.2: bootloader uses PA11/PA12, here `MCU_OVERWRITE_MOS` and `MOS_CTR1` | SWD only for now; owner decides |
| C17 | 21 V PD | CS §6: 21 V 3 A contract | RC §6: 21 V is a PPS range on most chargers [I] | owner names the charger before S15 |
| C18 | `SENSE−` | — | NL: only to ADS AIN2 via 4.7 k, not in the regulation loop [V] | remote sense corrects the high side only, firmware adds the return drop [I] |

Old designators in BP and MAN (U36 self-test, U12 ADC, U27, U31, U21) do not match NL. Plan uses nets.

---

## 4. Bench equipment per stage

Owner's bench list from the lab-bench skill via RC §6; availability for this project [I].

| Stage | Equipment |
|---|---|
| all | 24 V bench supply with current limit (KORAD KA3005PS, 30 V 5 A; or Riden RD6030); WCH-LinkE on H1; USB-UART on H1 pins 5/7; ESD mat |
| S1 | 6.5-digit DMM (Keithley 2000 or HP 34401A) |
| S2, S3 | DMM; scope (Rigol DHO804), spring ground, 20 MHz BW limit |
| S4 | two DMMs (OUT+ and `VLDO`/`VPRE`); scope |
| S5 | DMM; scope |
| S6 | DMM; resistors 1 MΩ, 10 kΩ, 1 kΩ (0.25 W) |
| S7 | scope (pump 250 kHz, gate voltages, differential or two probes referenced to `VLDO`); DMM; 100 kΩ, 10 kΩ, 1 kΩ, 50 Ω 1 W |
| S8 | resistance decade box 100 Ω to 1 MΩ; DMM as series ammeter (µA range); scope |
| S9 | 2 Ω 25 W and 5 Ω / 10 Ω power resistors on a heat sink; DMM 10 A range; IR thermometer or thermocouple |
| S10 | electronic load in CR mode (Kunkin KP184) or a MOSFET step switch; 20 mΩ shunt / thick short; scope; for 10.7 a 10 Ω injection resistor and the generator (FeelTech FY3200S) |
| S11 | 1000 µF 25 V capacitor; scope |
| S12 | scope; DMM; stable 1 kΩ / 10 kΩ |
| S13 | 1 m lead pair; 5 Ω power resistor; DMM |
| S14 | 6.5-digit DMM; 4-wire reference resistors (1 kΩ, 100 Ω, 1 Ω, 0.1 Ω); power resistors |
| S15 | USB-C PD source offering 21 V 3 A (owner to name it); USB-C power meter |
| S16 | USB 3.0 host port and cable |
| S17 | front panel, 120 mm FFC |
| S18 | signal generator; scope |
| S19 | microSD card; Ethernet cable and switch |
