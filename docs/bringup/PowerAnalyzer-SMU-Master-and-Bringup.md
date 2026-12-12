# PowerAnalyzer SMU: bring-up manual

How to power the first boards, stage by stage, and what is left to build. The boards are delivered and nothing is powered yet.

## 1. Start here

Ten stages, in order. Do not skip one: each stage proves the power the next one needs.

![Figure 1. The ten bring-up stages, with the supply setting and the firmware each one needs](figures/fig-roadmap.png)

### Six rules for every stage

::: step 1 | Every first power-up starts at **8 V**, then 15 V, then 24.0 V. Never above 24.8 V. | Each stage banner gives the voltage and the current limit.
::: step 2 | One change at a time. Write every reading in the log sheet at the end. | A filled row per step.
::: step 3 | Scope and DMM ground on `GND`. | Never on `PGND` (the input block). Panel ground is `GND` only.
::: step 4 | Power the board first, then plug in the WCH-LinkE. | LinkE pin 4 (+3.3V) stays open.
::: step 5 | Main board: USB-B cable **unplugged** while SWD is on. | 0 R links [R80, R81] join USB 2.0 to the SWD pins.
::: step 6 | No DUT on the output posts until stage 6 passes. | Resistors and the electronic load only.

::: warning Power off at once if the input current passes the stage limit, a rail is 5 % off, a part is too hot to touch for 3 s, or you smell, see smoke or hear a click you did not command.

### What you need tonight

| Item | Use |
|---|---|
| **WCH-LinkE programmer** | SWD on both MCUs. **No firmware exists, so nothing past stage 2 runs without it** |
| Bench supply 30 V 5 A with current limit (KORAD KA3005PS) | all input power |
| DMM 6.5 digit (HP `34401A` or Keithley 2000) and a second DMM | rails, output, current |
| Scope, 4 channels (Rigol DHO804) | start-up, clocks, ripple |
| Electronic load (Kunkin KP184) | stages 5 and 6 |
| Power resistors 2 R, 5 R, 10 R (25 W), 100 R, 1 k, 10 k, 100 k, 1 M, 10 M | fixed loads |
| Tab jumper: 0.75 mm² wire, two 4.8 mm receptacles | main board without the panel |
| `CN1` to `CN5` harness, HX 1.0 7-pin, 150 mm, 1:1 | panel link |
| 20-way 1 mm FFC, 120 mm, contacts on opposite sides | display |
| 10k NTC, 2-wire 5 V fan, CR2032 | panel |
| MounRiver Studio II, PlatformIO ch32v | firmware builds |

::: note Designators in [brackets] are the ordered boards' (BOM and pick-and-place of 26 November 2026). Older docs and the 24 November netlist use other numbers. Check the silkscreen before you probe.

::: break

## 2. How the power flows

The main board has no power switch of its own. Its input goes out to the front panel and comes back through the panel's switch.

![Figure 2. Power path. The panel MCU is always on, and the main board is off until panel firmware closes the switch](figures/fig-power.png)

::: caution With blank panel firmware the main board stays dead. To test the main board alone, put a tab jumper across its tabs [U1] and [U2] (stage 2).

- Panel rails run from `IN PWR` before the switch, so the V203 is on whenever input power is.
- `PGND` and `GND` meet only at the input choke. The `CN1` to `CN5` link carries no power.
- USB-C: the H417 runs PD itself. It boots on 5 V only to ask for 21 V 3 A. **21 V is not a fixed PD voltage, so the charger must offer PPS up to 21 V at 3 A.**

| Rail | Expected (simulation) |
|---|---|
| +5.3V | 5.27 V, never above 5.50 V |
| +3.3V | 3.285 V |
| +5V | 4.99 V |
| +1.23V (MCU core) | 1.20 V to 1.26 V |
| +2.5_VREF | 2.500 V |
| +12V | 12.0 V |
| VPRE with the DAC at 0 V | 4.78 V |
| Panel +5V and +3.3V | 4.95 V and 3.3 V |

### What runs at each input voltage

Most of both boards works well below 24 V, so a fault shows up with little energy behind it.

| Input | What works |
|---|---|
| 8 V | +5.3V, +3.3V, +5V, +1.23V, +2.5_VREF, both panel rails. +12V reads about 6 V |
| 15 V | everything above, plus +12V in regulation, so the relays work |
| 24 V | the full output range up to 15 V. Needed from stage 4 step 4.4 |

The rail limits come from the simulation sweep of the aux rails. +12V needs about 14 V in.

::: break

## 3. Where things are on the boards

Numbers mark power and probe points, letters mark the MCU side and connectors. Positions come from the ordered pick-and-place files.

![Figure 3. Main board, power path and probe points](figures/fig-map-main-power.png)

| # | Part | Probe or use |
|---|---|---|
| 1 | [U4] 24 V terminal | supply in, check polarity |
| 2 | [F1] fuse 5 A | input |
| 3 | [U1] tab, `PWR_S` | out to the panel |
| 4 | [U2] tab | back from the panel |
| 5 | [Q1] soft-start FET | gets warm on start |
| 6 | [L1] | `VIN_REG` on pin 2 |
| 7 | [C16] | +5.3V |
| 8 | [C20] | `LDO_IN` (after [U44]) |
| 9 | [U6] AMS1117 | +3.3V |
| 10 | [U10] ME6210A50 | +5V on pin 3 |
| 11 | [L3] | +1.23V on pin 2 |
| 12 | [U3] L7812 | +12V on pin 3 |
| 13 | [U38] ADR3425 | +2.5_VREF on pin 6 |
| 14 | [U12] LMR51450 | `VPRE` buck, 1.1 MHz |
| 15 | [U13] COS29752 | `VLDO` = output before the relay |
| 16 | [K1] output relay | click on command only |
| 17 | [CN1] red post | OUT+ |
| 18 | [CN2] black post | OUT− |

::: break

![Figure 4. Main board, MCU side and connectors](figures/fig-map-main-io.png)

| | Part | Note |
|---|---|---|
| A | [H1] debug header | WCH-LinkE, figure 7 |
| B | [R80, R81] 0 R links | join USB 2.0 to SWD. Remove both if USB 2.0 is not needed |
| C | [U19] CH32H417 | main MCU, QFN-128: check for bridges |
| D | [X1] 25 MHz | load caps 20 pF fitted |
| E | [U41] TPC51701 ADC | QFN: check for bridges |
| F, G, H | [R101] 20 mR, [R102] 2 R, [R103] 200 R | shunts for 3 A, 30 mA and 300 µA |
| I | [USB1] USB-C | PD input, stage 8 only |
| J | [U22] USB-B 3.0 | to the PC, stage 8 |
| K | [CN5] | panel link |
| L | [FPC1] | display FFC |
| M | [CN4] | remote sense |
| N | [CN3] | trigger |
| O | [SW1] | reset |

::: break

![Figure 5. Front panel, rear side](figures/fig-map-panel.png)

| # | Part | Probe or use |
|---|---|---|
| 1 | [U1] tab, `IN PWR` | supply in for stage 1 |
| 2 | [U2] tab, `OUT_PWR` | 0 V until firmware |
| 3 | [Q1, Q2] power switch | driven by `PWR_HOLD` (PA3) |
| 4 | [U3] TPS54302 | panel +5V buck |
| 5 | [U5] ME6210A33 | panel +3.3V |
| 6 | LED1 and LED2 [R9, R10] | +5V and +3.3V, probe on the resistors |
| 7 | [H3] debug header | WCH-LinkE |
| 8 | [U9] CH32V203 | panel MCU |
| 9 | [X1] 25 MHz | HSE |
| 10 | [SW2] BOOT0 | **never press while the main board runs** |
| 11 | [SW1] | reset |
| 12, 13 | [H1] fan, [H2] NTC | fan and 10k NTC |
| 14 | [R30, R36, R35, C20] | fan tach rework, figure 6 |
| 15 | [CN1] | link to the main board |
| 16 | [FPC2] | display FFC |
| 17 | [FPC1] | display |
| 18 | [U8] CR2032 | RTC battery |

![Figure 6. Fan tach rework on the panel. Orange values are required, white values are optional](figures/fig-fan-rework.png)

::: break

## 4. Headers and the panel link

![Figure 7. Debug headers and the CN5 to CN1 link, pin by pin](figures/fig-headers.png)

::: warning The H417 has no BOOT pin. SWD on [H1] is the only way into a blank or crashed main MCU.

::: caution BOOT0 on the panel releases PA3, and that cuts the main board's power.

::: break

## 5. Stage 0: inspect, no power

::: stage none | none | none | 1 h

::: step 0.1 | Look at both boards under magnification. | No bridges on [U19], [U41], TSSOP and SOT parts. Diodes, TVS, FETs, relays and electrolytics the right way round.
::: step 0.2 | Check the hand-fit panel parts. | Tabs [U1, U2], encoder [SW18], headers [H1] fan, [H2] NTC, [H3] debug.
::: step 0.3 | Do the fan rework (figure 6). | [R30] 1k, [R36] 3.3M. Optional [R35] 1M, [C20] 10 µF.
::: step 0.4 | Fit a 10k NTC. | The silkscreen says 100K: it is wrong.
::: step 0.5 | DMM resistance from each rail to `GND`, black lead on `GND`, both polarities. | High readings. +3.3V and +1.23V read lower: many loads. | below 10 R on any rail
::: step 0.6 | Main board: look at [U5] TPS54302 pin 5 (EN) and measure it to `VIN_REG` and to `GND`. | Nothing connected to the pin. It floats and the internal pull-up turns the buck on. | a resistor divider on it: stay at 21 V or less and check it first

::: note Step 0.6: the 15 November design fed `VIN_REG` to this pin through 220k and 100k. At 24 V that is 7.5 V, above the pin's 7 V maximum. The 24 November netlist leaves it open.

Probe each rail at the point in figures 3 and 5: `PWR_S`, `VIN_REG`, +5.3V, +3.3V, +5V, +1.23V, +12V, +2.5_VREF, `VLDO`, then panel `IN PWR`, +5V, +3.3V, `OUT_PWR`.

::: break

## 6. Stage 1: front panel alone

The panel goes first: it is small, cheap, and it is the main board's power switch.

::: stage 8 V, 15 V, then 24 V on panel tab [U1] | 50 mA | P1 from step 1.8 | 2 h

![Figure 8. Stage 1 setup](figures/fig-setup-1.png)

::: step 1.1 | Turn on at 8.0 V. | LED1 (+5V) and LED2 (+3.3V) light. Input under 20 mA at 8 V, under 10 mA at 24 V. | over 40 mA, or no LEDs
::: step 1.2 | DMM on +5V (LED1 resistor). | 4.90 V to 5.10 V
::: step 1.3 | DMM on +3.3V (LED2 resistor). | 3.25 V to 3.35 V
::: step 1.4 | DMM on `OUT_PWR`, tab [U2]. | 0 V | near the input: switch stuck on
::: step 1.5 | DMM on `IN_PSU_V` (PA1). | 0.091 × input: 0.73 V at 8 V, 2.18 V at 24 V
::: step 1.6 | Scope +5V ripple. | small, at 400 kHz
::: step 1.7 | Raise to 15 V, then 24.0 V. Repeat 1.2 to 1.5 at each. | Same rail readings at every input.
::: step 1.8 | LinkE on [H3] and read the chip ID. Flash P1: HSE 25 MHz, debug UART on PA5 at 115200, hello once a second with `IN_PSU_V` and `OUT_PSU_V`. | Hello text, `IN_PSU_V` matches the DMM.
::: step 1.9 | Scope the crystal [X1]. | 25.000 MHz
::: step 1.10 | Firmware: POWER (PA0) toggles `PWR_HOLD` (PA3). | `OUT_PWR` rises to the input voltage.
::: step 1.11 | Raise the limit to 0.3 A. POWER LED (PB15), then the key LEDs (PA8) at low brightness. | LEDs light, a few mA more per LED.
::: step 1.12 | Short key pads with tweezers, turn and push the encoder. | Each key and detent on the debug UART.
::: step 1.13 | Buzzer on PA2 at 2.7 kHz. | a beep
::: step 1.14 | Fan on [H1]: PWM PB7 at 0, 19, 25, 50, 100 %, with a 200 ms kick from stop. | Runs from about 20 %. Tach PB9 reads rpm.
::: step 1.15 | NTC on [H2]. | about 25 °C at room
::: step 1.16 | RTC with the CR2032 in. | Time holds over a power cycle.

::: caution 24 key LEDs at full white draw up to 0.5 A from +5V. Cap the brightness in firmware.

**Pass:** rails right, MCU flashes, POWER switches `OUT_PWR`, every part answers.

::: break

## 7. Stage 2: main board rails

::: stage 8 V, 15 V, then 24 V on terminal [U4] | 0.2 A at 8 V, then 0.3 A | none | 1 h

::: note Main MCU [U19] not fitted yet? Run this stage anyway and read the end of this chapter.

![Figure 9. Stage 2 setup: tab jumper in, nothing else plugged](figures/fig-setup-2.png)

::: step 2.1 | Scope `VIN_REG` and +5.3V, then turn on at 8.0 V. | `VIN_REG` ramps, +5.3V up in 55 ms to 450 ms. | stuck in current limit over 2 s
::: step 2.2 | Read the input current. | well under 0.15 A at 8 V, under 0.1 A at 24 V | at the limit: power off, find the heat
::: step 2.3 | DMM on `PWR_S`, tab [U1]. | the input minus the ORing drop
::: step 2.4 | DMM on +5.3V at [C16]. | 5.27 V | over 5.45 V: stop, [U44] limit is 5.50 V
::: step 2.5 | DMM on `LDO_IN` at [C20]. | about 5.3 V
::: step 2.6 | DMM on +3.3V. | 3.285 V, MCU allows 3.15 V to 3.45 V
::: step 2.7 | DMM on +5V at [U10] pin 3. | 4.99 V
::: step 2.8 | DMM on +1.23V at [L3] pin 2. | 1.20 V to 1.26 V | outside 1.17 V to 1.27 V
::: step 2.9 | DMM on +12V at [U3] pin 3. | about 6 V at 8 V in, 12.0 V from 15 V in
::: step 2.10 | DMM on +2.5_VREF at [U38] pin 6. | 2.500 V within 1.25 mV
::: step 2.11 | DMM on `INA_REF`. | 50.08 mV
::: step 2.12 | DMM on `VPRE` and `VLDO`. | about 0 V, enables are low at reset | `VLDO` rising
::: step 2.13 | `PSU_OK` (PE1). | high
::: step 2.14 | `PD_OK` (PF14), USB-C empty. | 0 V | high: phantom VBUS
::: step 2.15 | Scope ripple on +5.3V, +3.3V, +1.23V, 20 MHz bandwidth, ground spring. | Record it.
::: step 2.16 | Touch [U5], [U6], [U3], [Q1] after 5 min. | warm at most | hot
::: step 2.17 | Raise the limit to 0.3 A. Go to 15 V, then 24.0 V. Repeat 2.2 to 2.14 at each. | Rails unchanged, +12V at 12.0 V.
::: step 2.18 | Raise the limit to 1 A at 24 V. Repeat 2.2 and 2.16. | same

**Pass:** all rails in range, no heat, output side dead.

### Main MCU not fitted yet

Run stages 0 to 2 without [U19]. It is safe, and it proves every rail before the hardest part goes on. Stop before stage 3.

Each output control has a resistor that holds it safe while the MCU is missing:

| Net | Pulled to | Without the MCU |
|---|---|---|
| `EN_LMR` | `GND`, 100k | output buck off |
| `EN_COS` | `GND`, 10k | output at 0 V |
| `RELAY_CTRL`, `RELAY_CTRL_FET`, `RLY_FET` | `GND`, 10k | [K1] and [RLY1] open |
| `MCU_OVERWRITE_MOS`, `OE_LL` | `GND`, 10k | no forced range, logic port off |
| `EN_VREF` | +3.3V | +2.5_VREF on |
| `MOS_CTR1`, `MOS_CTR2` | none | float, harmless with the output off |

::: note Read from the 24 November netlist, older than the board. Check each pull with the DMM in stage 0.

::: step 2.19 | Stage 2 without [U19]. | Lower input current. +3.3V and +1.23V almost unloaded, still in range.

Then fit the MCU:

::: step 2.20 | Solder [U19] with hot air or a hotplate and paste, before the panel is wired. | Centre pad soldered. No bridges on any side under magnification.
::: step 2.21 | Repeat step 0.5 on +3.3V and +1.23V. | Same as before the MCU. | below 10 R: a bridge under the chip
::: step 2.22 | Repeat stage 2. | All rails in range, no heat. Then go on to stage 3.

::: break


## 8. Stage 3: main MCU first contact

::: stage 15 V or 24 V on terminal [U4] | 0.3 A | M1, M2, M3 | 1 day

::: caution [U19] must be fitted and checked first (steps 2.20 to 2.22).

![Figure 10. Stage 3 setup: LinkE on H1, USB-B unplugged](figures/fig-setup-3.png)

::: step 3.1 | Connect the LinkE and read the chip ID and flash size. | The probe sees the V3F core first.
::: step 3.2 | Flash M1: V3F boot, HSE 25 MHz, PLL, VIO18 init, safe pin states, UART7 hello on PB6. | Text on [H1] pin 5. Supply current moves by tens of mA only.
::: step 3.3 | M1: 25 MHz out on MCO or a timer pin. | 25 MHz. Note the error: 20 pF load caps fitted.
::: step 3.4 | Flash M2: V5F at 400 MHz, both cores print. | Both cores alive, +1.23V in window, +3.3V about 100 mA.
::: step 3.5 | Flash M3: ADC on `PSU_VMON` (PA6), `CHR_PMP_VMON` (PC5), polls `USB_DET`, `PSU_OK`, `PD_OK`. | `PSU_VMON` matches the input through its divider.
::: step 3.6 | M3: toggle `EN_VREF`. | +2.5_VREF off and back on.

::: warning VIO18 first: almost every signal pin starts at 1.8 V. Write `R32_PWR_CTLR` bit 9 = 1, then `VSEL_VIO18` = 111b. Start from `EVT/EXAM/PWR/SEL_VIO18`.

::: caution `MOS_CTR1` (PA12) and `MOS_CTR2` (PA10) have no pull resistor. Drive them low in the first lines of code.

**Pass:** both cores run, clock right, VIO18 at 3.3 V, debug UART works.

::: break

## 9. Stage 4: source chain, relay open

::: stage 15 V, then 24 V from step 4.4 | 0.3 A | M4 | 1 day

[K1] stays open for the whole stage. Every output reading is at `VLDO`, before the relay. Steps 4.1 to 4.3 run at 15 V. Go to 24.0 V before step 4.4: the 15 V output needs it.

![Figure 11. Start-up and shut-down order for the source chain](figures/fig-startup.png)

::: step 4.1 | DAC8551 codes 0, mid, full. DMM on VSET. | 0 V, 1.25 V, 2.5 V
::: step 4.2 | DAC at 0, then `EN_LMR` high. | `VPRE` 4.78 V, `PG_LMR` high | VPRE high
::: step 4.3 | `EN_COS` high, DAC still 0. | `VLDO` near 0 V | spike to 5.3 V: wrong order
::: step 4.4 | Ramp VSET to 1, 5, 10, 15 V at 1 V/ms. DMM on `VLDO`. | OUT+ = 6.2356 × VSET. Error −52.8 mV at 0.5 V, −4.0 mV at 15 V. | over 15.6 V: power off
::: step 4.5 | Full DAC code. | 15.566 V, worst case 15.03 V
::: step 4.6 | Read all TPC51701 channels at 0 V out (`CFG[5:3]` = 011). | Each INA at the 50.08 mV pedestal, code about 1315.
::: step 4.7 | ADS1115: `OUT_DIV`, `SENSE_DIV`. | ratio 0.125, settles in 46 ms
::: step 4.8 | Zero-load current from 0 V to 15 V. | about 97.6 µA at 15 V. Record the curve: it is the calibration base.
::: step 4.9 | Scope `VPRE` ripple and OUT+ noise. | Record it. It decides the anti-alias filter.
::: step 4.10 | Shut down: `EN_COS` low, then `EN_LMR` low. | `VLDO` falls at about 72.5 V/s.

::: warning There is no hardware over-voltage trip. Firmware checks every sample and opens [K1].

**Pass:** VSET law and ceiling match, ADC reads every channel, rails clean.

::: break

## 10. Stage 5: output on, loads

::: stage 24.0 V on terminal [U4] | 2 A, then 3.5 A | M5 | 1 day

Loads go on the output posts [CN1, CN2]. Remote sense [CN4] stays open until step 5.12.

::: step 5.1 | [U36] buffer self-test. | pass | fail: stop here
::: step 5.2 | 5 V into 1 k, close [K1]. | 5.00 V, 5 mA, 30 mA range
::: step 5.3 | 100 mA load, 50 R at 5 V. | The 3 A amp rises above its pedestal. | falls: 20 mR shunt reversed
::: step 5.4 | CC 1 A, then 3 A into 2 R. | 2.9986 A at a 3.000 A setting
::: step 5.5 | 10 V and 2 A limit, sweep the load. | CV flat to 2 A, then CC at 1.9988 A
::: step 5.6 | Load step 0 A to 2.9 A at 5 V and 15 V. | Dip about 140 mV, back in about 26 µs. | ringing
::: step 5.7 | 3 A at 1 V to 4 V out for 10 min. | Record the COS29752 temperature. | thermal shutdown
::: step 5.8 | 20 mR short at 5 V, 3 A limit. | CC, then 70 mA to 92 mA after about 6 ms
::: step 5.9 | Ceiling at 2.7 A to 3 A. | at least 15.000 V, worst case 14.965 V
::: step 5.10 | 15 V no load, open [K1], [RLY1] on. | Output falls fast.
::: step 5.11 | Set the firmware window low, command above it. | [K1] opens.
::: step 5.12 | Remote sense on [CN4] with a long lead. | Sense correction works, slowly.

::: caution Check the `RELAY_CTRL` pin on the board before the first [K1] command.

**Pass:** CV, CC, short, thermal and over-voltage trip behave.

::: break

## 11. Stage 6: measurement and auto-range

::: stage as stage 5 | 0.5 A | M6 | 2 days

::: step 6.1 | Loads 10 M, 1 M, 100 k, 10 k at 5 V. | 0.5 µA, 5 µA, 50 µA, then over-range switches up.
::: step 6.2 | Sweep 0.1 mA to 0.5 mA and 25 mA to 31 mA at 0.5, 5, 12, 15 V. | Trips near 0.17 mA to 0.48 mA and 30.0 mA to 30.5 mA up. Record trip against voltage.
::: step 6.3 | Hold 200 µA to 230 µA. | no chatter
::: step 6.4 | Range change at 12 V out. | low to mid about +64 mV, mid to high about +49 mV
::: step 6.5 | Noise on the 300 µA range, no load, at 800, 400, 267 kSPS. | about 158, 111, 91 nA rms
::: step 6.6 | Each range against the 6.5-digit DMM in series. | within ±0.20 % before calibration
::: step 6.7 | CC at 2, 10, 100 mA, 1 A, 3 A. | Within the table in report C, section 1.4.
::: step 6.8 | Hold 50 mA CC, sweep the load. | The output does not step.

**Pass:** every range reads, trips recorded, no chatter.

::: break

## 12. Stage 7: both boards together

::: stage 24.0 V on terminal [U4] | 0.5 A | P2, M7, M8 | 1 day

::: caution P2 only switches the main board on with 19.5 V to 25.5 V at the input. Test builds skip that check, so stage 7 can start at 15 V.

![Figure 12. Stage 7 setup: tab jumper out, tabs and link wired between the boards](figures/fig-setup-7.png)

::: step 7.1 | Power on. | Panel LEDs on, main board off, a few mA.
::: step 7.2 | Press POWER. | Panel PA3 high, main rails come up as in stage 2.
::: step 7.3 | Link at 1 Mbaud. | H417 says hello, V203 answers, keys show on the main debug UART.
::: step 7.4 | Short press POWER. | Panel sends going-down, main answers in 3 s, power drops.
::: step 7.5 | Hold POWER 4 s. | forced off
::: step 7.6 | Fit the FFC, check the contact side. Backlight PWM on PB6. | backlight on
::: step 7.7 | M8: FSMC and ILI9488 init, test pattern. | Picture right, byte order right.
::: step 7.8 | Set the panel RTC from the main board. | time set

## 13. Stage 8: USB and PD

::: stage PC and charger | 0.5 A, then 3 A | M9, M10 | 2 days

::: step 8.1 | Remove the LinkE. USB-B 3.0 to the PC, M9 from `EVT/EXAM/USBSS/DEVICE/CH372Device`. | Enumerates at SuperSpeed.
::: step 8.2 | WCH speed test from the EVT. | far above 0.9 MB/s
::: step 8.3 | Terminal off, USB-C charger in, M10 PD sink. | Boots on 5 V with relays open, asks for 21 V, `PD_OK` high.
::: step 8.4 | Terminal and USB-C both live. | ORing takes the higher. Watch for back-feed.
::: step 8.5 | Unplug USB-C under load. | clean hand-over, no reset

## 14. Stage 9: calibrate and verify

::: step 9.1 | Soak, then sweep 0 V to 15.6 V with [K1] open on every range. | the zero-load table
::: step 9.2 | Voltage gain and offset, current gain per range, against the 6.5-digit DMM. | Stored in flash.
::: step 9.3 | Run the bench checks left in chapter 16. | each one logged

::: break

## 15. Firmware to write

None exists for either MCU. Write it in this order. Each milestone unlocks a stage.

| ID | MCU | Content | Stage |
|---|---|---|---|
| P1 | V203 | clock 25 MHz, debug UART, input sense ADC | 1 |
| P2 | V203 | POWER key, PA3 hold, input window 19.5 V to 25.5 V (off in test builds), IWDG, LEDs, keys, encoder, buzzer, fan, NTC, RTC | 1, 7 |
| M1 | H417 | V3F boot, HSE, VIO18, safe pin states, UART7 | 3 |
| M2 | H417 | V5F start, both cores | 3 |
| M3 | H417 | internal ADC, rail monitor, `EN_VREF` | 3 |
| M4 | H417 | SPI2 to DAC and ADC, `EN_LMR` and `EN_COS`, VSET ramp, ADS1115 | 4 |
| M5 | H417 | [K1], [RLY1], ISET, over-voltage trip, [U36] self-test | 5 |
| M6 | H417 | 800 kSPS acquisition, decimation to 400 kSPS, ranges | 6 |
| M7 | H417 | panel link | 7 |
| M8 | H417 | display | 7 |
| M9 | H417 | USB 3.0 device | 8 |
| M10 | H417 | USB-PD sink, PPS 21 V 3 A | 8 |

Later: application IAP bootloader on both MCUs, SD, Ethernet, logic and trigger ports.

PC software: none yet. It needs a USB driver choice, a command and stream protocol, a capture app, a calibration tool and a firmware update tool. Heavy host code goes in Rust.

### Facts the first code needs

| Topic | Fact |
|---|---|
| VIO18 | Bit 9 of `R32_PWR_CTLR` (0x40007000), then `VSEL_VIO18` = 111b. `CURRENT-SPEC.md` says 011b: wrong |
| Debug UART | H417: USART7 on PB5/PB6. V203: USART4 remap on PA5/PB5 |
| No ROM ISP | PA11/PA12 and PB7 are used, so WCH ISP over USB or serial cannot work. Updates need a custom IAP |
| USB-PD | Clear `CC1_PD` and `CC2_PD` in `R32_USBPD_CONFIG` at start: the 5.1k [R78, R79] are fitted |
| ADC | TPC51701, REFIN on +2.5_VREF, `CFG[5:3]` = 011 |
| Pins high at reset | `OE_BUF`, `EN_VREF`, `TRIG_DIR` |
| Pins low at reset | `EN_LMR`, `EN_COS`, `RELAY_CTRL`, `RELAY_CTRL_FET`, `RLY_FET`, `MCU_OVERWRITE_MOS`, `OE_LL` |
| Panel link | Main USART2 (PA2/PA3), 1 Mbaud. Panel holds PA9 low until the hello. `INT_CH` panel PA15 to main PC3 |
| Panel pins | POWER PA0, hold PA3, LEDs PA8, POWER LED PB15, buzzer PA2, backlight PB6, fan PB7, tach PB9, NTC PB0, encoder PA6/PA7 |
| Full pin maps | report A section 5.3 (main), report B section 4 (panel) |

::: break

## 16. Open work

### Hand work before first power

| # | Item | Board |
|---|---|---|
| H1 | Visual check: bridges on [U19] and [U41], part orientation | both |
| H2 | Fit the encoder [SW18]: EC11N1525404 (LCSC C470748), or EC11E15244B2 after a footprint check | panel |
| H3 | Fan tach rework, figure 6 | panel |
| H4 | Fit tabs [U1, U2] and headers [H1, H2, H3] if missing | panel |
| H5 | Use a 10k NTC, not the 100K on the silkscreen | panel |
| H6 | Make the `CN1` to `CN5` harness and the two tab wires | both |
| H7 | Make a tab jumper | main |
| H8 | Decide on [R80, R81] | main |
| H9 | Main [C20] is 1 µF on a 10 µF position. Fine for now, change to 10 µF 0603 later | main |
| H10 | Get a WCH-LinkE | tools |

### Bench checks that no simulation covers

| # | Check | Why it matters |
|---|---|---|
| B2 | 25 MHz crystals start on both boards | 20 pF fitted, docs say 12 pF |
| B3 | Switching ripple at the shunts | can reverse the no-filter decision |
| B4 | 20 mR shunt orientation | may read backwards |
| B6 | Output ceiling at 3 A | worst case 14.965 V |
| B7 | Auto-range trips against voltage | three different numbers in the docs |
| B9 | CV and CC loop stability | the LDO model had no loop |
| B10 | COS29752 heat at 3 A, up to 12 W | no published theta-JA |
| B11 | Soft-start inrush, ORing with a real PD charger | SOA not checked |
| B12 | Phantom VBUS on an empty USB-C inlet | simulation shows 13.5 V |
| B14 | Display timing, FFC side, SD signals | untested |
| B15 | USB 3.0 speed, Ethernet | cannot be simulated |
| B16 | Real fan: start, stall, dip depth, pulses per turn | tach design |
| B19 | +5.3V against the 5.5 V limit of [U44] | tolerance stack reaches 5.52 V |

### Decisions for you

| # | Question |
|---|---|
| D1 | USB-PD: request 21 V as PPS? Which charger? |
| D2 | Panel link: 1 Mbaud or 3 Mbaud to 4.5 Mbaud, and the frame format |
| D3 | `INT_CH` resistor: 100 R fitted, the spec says 1 k to 10 k |
| D4 | Fan tach: EXTI and SysTick, or timer capture (better at low rpm) |
| D5 | [R80, R81]: keep USB 2.0 and unplug it to debug, or remove them |
| D6 | Output divider to 0.1 % on the next board so the ceiling reaches 15.000 V |
| D7 | Stream at 400 kSPS, or meet the 100 nA goal at 320 kSPS or below |
| D8 | Encoder: EC11N1525404 or EC11E15244B2 |

### Where the files are

| What | Where |
|---|---|
| Spec | `CURRENT-SPEC.md` |
| Decision log | `DECISIONS.md` |
| Research reports A, B, C | `bringup/research/` |
| Figures in this manual | `bringup/figures/`, made by `tools/bringup_figs.py` |
| Ordered BOM, pick-and-place, Gerbers | `Order/mainboard/`, `Order/frontpanel/` |
| Simulations | `simulations/` |
| MCU SDKs | `EVT/EVT/` (H417), `front-panel/00 - CH32 Github/` (V203) |
| Datasheets | `Datasheets/` |

::: break

## 17. Log sheet

| Step | Date | Board | Reading | Pass | Note |
|---|---|---|---|---|---|
| | | | | | |
| | | | | | |
| | | | | | |
| | | | | | |
| | | | | | |
| | | | | | |
| | | | | | |
| | | | | | |
| | | | | | |
| | | | | | |
| | | | | | |
| | | | | | |
| | | | | | |
| | | | | | |
| | | | | | |
| | | | | | |
| | | | | | |
| | | | | | |
| | | | | | |
| | | | | | |
