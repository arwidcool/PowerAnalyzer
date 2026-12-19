# Front panel V203: pin map and hardware picture from the netlist (research B)

Date 2026-12-19. Read-only research. No project file was edited.

## 0. Sources and method

| Item | Value |
|---|---|
| Netlist (authority) | `netlists/live/Netlist_FrontPanel_V1.0_2026-11-26b.tel` (newest front-panel file in `netlists/live` and `netlists/history`; nothing newer exists) |
| Fresh export | `D:/BetterSPICE-temp/agents/fp-netlist/` does **not exist**, so no `Netlist_FrontPanel_fresh.tel` and no diff was possible. Everything below is the 11-26b file. Re-check when a fresh export appears. |
| Parser | Column-0 line containing `;` = net header, quotes stripped, indented lines = continuation, trailing `,` ignored (the trap in `smu-tel-netlist-parsing.md`). 121 nets. U9 shows 46 of 48 pins connected (pins 2 and 33 open). The raw file was also read line by line; every net quoted below was checked in the raw text. |
| MCU pin numbers | `Datasheets/MD/CH32V203DS0.md` Table 3-1-1, LQFP48 column. AF, remap and DMA: `CH32FV2x_V3xRM.md` (AFIO_PCFR1/PCFR2, Table 10-27, DMA Table 11-5 for CH32V20x_D6). |
| Cross-checks | `KEY-MATRIX-AND-V203-PINS-SPEC.md`, `MAIN-BOARD-INTERFACE-AND-SPADE-TERMINALS.md`, `ELECTRICAL-NOTES.md`, `FAN-AND-NTC-SPEC.md`, `FAN-TACH-REWORK.md`, `LCD-BACKLIGHT-SCHEMATIC.html`, `ER-TFT035-6_Datasheet.md`, main-board netlist `2026-12-15`. The netlist wins every time. |
| Designators | Renumbered since the specs (the BOM csv and the specs use older numbers). Here: **net name first**, designators only as a hint from the 11-26b file. U9 = the CH32V203C8T6. |

**The V203 spec file is stale in places** (rows were on PB0 first, PB7/PB9/PA11 were "free"). Pin table below is the netlist, not the spec.

---

## 1. All 48 pins of the CH32V203C8T6 (LQFP48)

Direction is seen from the MCU. FT = 5 V tolerant pin; non-FT pins (PA0-PA7, PB0, PB1) must never see more than 3.3 V.
"DMA" = a DMA1 channel can serve it (DMA1 has 8 channels on the V203, Table 11-5).

| Pin | Port | Net | Connects to (by net and function) | Dir | Peripheral / AF needed | DMA |
|---|---|---|---|---|---|---|
| 1 | VBAT | `VBAT` | Diode-OR (BAT54C common cathode): `+3.3V` or the CR2032 holder; 100 nF to GND | power | RTC backup domain | n/a |
| 2 | PC13 | none | **Open** (no net) | free | TAMPER-RTC. Output only 2 MHz, 3 mA, cannot drive LEDs (DS note 2). Park as input pull-down. | no |
| 3 | PC14 | `OSC32_IN` | 32.768 kHz crystal, 18 pF to GND | analog | LSE | n/a |
| 4 | PC15 | `OSC32_OUT` | same crystal, 18 pF to GND | analog | LSE | n/a |
| 5 | OSC_IN | `XI` | 25 MHz crystal, 33 pF to GND | analog | HSE (3-25 MHz allowed) | n/a |
| 6 | OSC_OUT | `XO` | same crystal, 33 pF to GND | analog | HSE | n/a |
| 7 | NRST | `RST` | 10 k to `+3.3V`, 100 nF to GND, reset button to GND, header H3 pin 6 | in | reset | n/a |
| 8 | VSSA | `GND` | | power | | |
| 9 | VDDA | `+3.3V` | direct to the panel 3.3 V rail (no filter part). ADC reference = this LDO rail, not a precision reference. | power | | |
| 10 | PA0 | `PWR_KEY` | POWER key pad (other side `+3.3V`), 100 k to GND | in | GPIO + EXTI0 (rising) or WKUP. Not FT, 3.3 V only (key goes to +3.3V, fine). TIM2_CH1/ADC_IN0 unused | no |
| 11 | PA1 | `IN_PSU_V` | 470 k from `IN PWR` (raw input), 47 k to GND, 100 nF to GND (ratio 0.0909; 24 V -> 2.18 V; full scale 36 V) | analog in | **ADC_IN1** | yes (ADC1, ch1) |
| 12 | PA2 | `BUZZER_PWM` | 330 R to the gate of the buzzer MOSFET (100 k gate to GND); buzzer on `+5V` with BAT54 flyback | out | **TIM2_CH3** PWM (default map), about 2.7 kHz | not needed |
| 13 | PA3 | `PWR_HOLD` | 1 k to the gate (`PWR_BUTTON_SWITCH`) of the 2N7002K that turns on the power switch FETs; 100 k + 1 uF hold the gate through a reset | out | GPIO push-pull, high = instrument on | no |
| 14 | PA4 | `OUT_PSU_V` | 470 k from `OUT_PWR` (switched return to main board), 47 k to GND, 100 nF | analog in | **ADC_IN4** | yes (ADC1, ch1) |
| 15 | PA5 | `DEBUG_TX` | header H3 pin 5 only | out | **USART4_TX remap** (`USART4_RM[0]`=1 in AFIO_PCFR2 bit 16) | USART4_TX = ch1 (busy with ADC, see 7) |
| 16 | PA6 | `ENC_B` | encoder pin B, 10 k to `+3.3V`, 10 nF to GND | in | **TIM3_CH1** encoder mode | no |
| 17 | PA7 | `ENC_A` | encoder pin A, 10 k to `+3.3V`, 10 nF to GND | in | **TIM3_CH2** encoder mode | no |
| 18 | PB0 | `NTC` | 1 k from the NTC buffer op-amp output; 10 nF to GND; BAT54C clamp to `+3.3V` | analog in | **ADC_IN8**. Not FT: the clamp protects it. | yes (ADC1, ch1) |
| 19 | PB1 | `KEY_ROW2` | row 2 (SW "7 8 9 SIDE1 SIDE2") | out | GPIO open-drain | no |
| 20 | PB2 | `BOOT1` | 10 k to GND | in | BOOT1 (keep low) | no |
| 21 | PB10 | `KEY_COL1` | column 1 | in | GPIO input pull-up (FT) | no |
| 22 | PB11 | `KEY_COL2` | column 2 | in | GPIO input pull-up (FT) | no |
| 23 | VSS_1 | `GND` | | power | | |
| 24 | VDD_IO_1 | `+3.3V` | | power | | |
| 25 | PB12 | `KEY_COL3` | column 3 | in | GPIO input pull-up. **Is TIM1_BKIN**: keep TIM1 break off (BDTR.BKE = 0) | no |
| 26 | PB13 | `KEY_COL4` | column 4 | in | GPIO input pull-up. Is TIM1_CH1N: never enable CC1NE | no |
| 27 | PB14 | `KEY_COL5` | column 5 (also the encoder push switch) | in | GPIO input pull-up. Is TIM1_CH2N: never enable CC2NE | no |
| 28 | PB15 | `LED_PWR` | 4.7 k to GND, SN74LV1T125 buffer on `+5V`, 330 R, the one POWER key LED | out | **TIM1_CH3N** (CC3NE only) or SPI2_MOSI | TIM1_CH3 = ch6; SPI2_TX = ch5 |
| 29 | PA8 | `LED_MCU` | 4.7 k to GND, SN74LV1T125 buffer on `+5V`, 330 R, key LED chain of 24 | out | **TIM1_CH1** PWM (default map) | yes, TIM1_CH1 = ch2 |
| 30 | PA9 | `TX_TO_BOARD` | 100 k to GND, Schmitt buffer (SN74LVC1G17 on `+3.3V`), 100 R, cable pin 5 | out | **USART1_TX** (default map) | yes, ch4 |
| 31 | PA10 | `RX_FROM_BOARD` | cable pin 4 direct, 100 k to GND | in | **USART1_RX** | yes, ch5 |
| 32 | PA11 | `KEY_ROW1` | row 1 (soft keys) | out | GPIO open-drain. USB-D- pad: never enable USBD. USART1_CTS/TIM1_CH4 stay off | no |
| 33 | PA12 | none | **Open** (no net) | free | park as input pull-down. USB-D+/CAN_TX/TIM1_ETR | no |
| 34 | PA13 | `SWDIO` | header H3 pin 1 | io | SWD (SDI) | n/a |
| 35 | VSS_2 | `GND` | | power | | |
| 36 | VDD_2 | `+3.3V` | | power | | |
| 37 | PA14 | `SWCLK` | header H3 pin 3 | in | SWD | n/a |
| 38 | PA15 | `INT_CH` | 100 R to cable pin 7, no pull | out | GPIO (push-pull when asserting, high-Z or low until the H417 is up). Plain GPIO on the V203 (no JTAG) | no |
| 39 | PB3 | `KEY_ROW3` | row 3 (also encoder push switch row side) | out | GPIO open-drain (plain GPIO on V203) | no |
| 40 | PB4 | `KEY_ROW4` | row 4 | out | GPIO open-drain | no |
| 41 | PB5 | `DEBUG_RX` | header H3 pin 7 | in | **USART4_RX remap** (same remap bit) | USART4_RX = ch8 |
| 42 | PB6 | `PWM_BACKLIGHT` | 330 R to a 2N7002K gate (100 k to GND); switches the display backlight cathode | out | **TIM4_CH1** PWM (default map) | not needed |
| 43 | PB7 | `FAN_PWM` | 10 k + 2 x 1 uF filter into the fan drive loop; 1 M pull-up to `+3.3V` on the filtered node | out | **TIM4_CH2** PWM, push-pull; Hi-Z = fan full speed | not needed |
| 44 | BOOT0 | `BOOT0` | 4.7 k to GND, button to `+3.3V`, header H3 pin 8 | in | BOOT0 | n/a |
| 45 | PB8 | `KEY_ROW5` | row 5 | out | GPIO open-drain. Is TIM4_CH3: never enable CC3E | no |
| 46 | PB9 | `FAN_TACH` | 1 k from the tach comparator output; BAT54C clamp to `+3.3V` | in | **EXTI9** or **TIM4_CH4** input capture | **no DMA** (TIM4_CH4 has no DMA request, Table 11-5) |
| 47 | VSS_3 | `GND` | | power | | |
| 48 | VDD_IO_3 | `+3.3V` | | power | | |

Count: 46 connected, 2 open (PC13 pin 2, PA12 pin 33), 8 supply pins (8, 9, 23, 24, 35, 36, 47, 48), plus VBAT and NRST.
Free pins left: only PC13 and PA12. **No free ADC pin.** No free pin for anything new.

---

## 2. Key matrix, buttons, encoder

### 2.1 Matrix (5 x 5, 23 positions used, no diodes, no external pull-ups)

Wiring in the netlist: key pad pin 1 = column net, pad pin 2 = row net. Rows are driven, columns are read.

| Row net (pin, port) | COL1 `KEY_COL1` (21, PB10) | COL2 `KEY_COL2` (22, PB11) | COL3 `KEY_COL3` (25, PB12) | COL4 `KEY_COL4` (26, PB13) | COL5 `KEY_COL5` (27, PB14) |
|---|---|---|---|---|---|
| `KEY_ROW1` (32, PA11) | SOFT1 (SW3) | SOFT2 (SW4) | SOFT3 (SW5) | SOFT4 (SW6) | SOFT5 (SW7) |
| `KEY_ROW2` (19, PB1) | 7 (SW9) | 8 (SW10) | 9 (SW11) | SIDE1 (SW12) | SIDE2 (SW13) |
| `KEY_ROW3` (39, PB3) | 4 (SW14) | 5 (SW15) | 6 (SW16) | SIDE3 (SW17) | encoder push (SW18 pins D/E) |
| `KEY_ROW4` (40, PB4) | 1 (SW19) | 2 (SW20) | 3 (SW21) | OUTPUT (SW22) | spare |
| `KEY_ROW5` (45, PB8) | `.` (SW23) | 0 (SW24) | DEL (SW25) | ENTER (SW26) | spare |

The key names come from `KEY-MATRIX-AND-V203-PINS-SPEC.md` (the netlist carries only the SW designators and the footprint family: SPLIT = soft keys, SPLIT_SIDE = SIDE keys, RING = number keys, RING_OUTPUT, ENTER). The row/column membership above is read from the netlist and matches the spec table exactly.

- Electrical: no diode per key (ghosting with 3 or more keys at once: firmware ignores those patterns). No external pull-ups: columns use the internal pull-up (RPU 30-50 k per DS).
- All five columns are consecutive on port B: PB10..PB14. One read of GPIOB->INDR (>> 10, mask 0x1F) gives a whole row.
- Rows are on mixed ports: PA11 (port A), PB1, PB3, PB4, PB8 (port B). Release/drive with BSRR/BRR writes per port.
- Row driver mode: open-drain (low or release). A released row is high-Z, so only the selected row pulls a column low.

### 2.2 Encoder (EC11, `SW18`)

| Pin of the encoder | Net | Hardware |
|---|---|---|
| A | `ENC_A` (PA7, TIM3_CH2) | 10 k to `+3.3V`, 10 nF to GND (RC about 100 us) |
| B | `ENC_B` (PA6, TIM3_CH1) | 10 k to `+3.3V`, 10 nF to GND |
| C (common) | `GND` | |
| D | `KEY_COL5` | push switch, column side |
| E | `KEY_ROW3` | push switch, row side |
| EH (shell) | `GND` | |

TIM3 encoder mode counts every detent in hardware. A and B are swapped against the first plan (A is CH2): set the direction sign in firmware.

### 2.3 Other buttons

| Button | Nets | Notes |
|---|---|---|
| POWER key (`SW8`, ring power key) | `PWR_KEY` to `+3.3V` when pressed; 100 k to GND | PA0. Active high. Own pin, not in the matrix. |
| Reset | `RST` to GND | button + header H3 pin 6 |
| Boot0 | `BOOT0` to `+3.3V` when pressed; 4.7 k to GND | button + header H3 pin 8 |

---

## 3. LEDs and drivers

No LED controller IC (no I2C, no SPI chip, no address). All lamps are **SK6812MINI-EA** (WS2812 type, one wire, 800 kHz class, NRZ) plus two plain indicators.

| Item | Net chain | Driver | Notes |
|---|---|---|---|
| Key LED chain, **24 LEDs** | `LED_MCU` (PA8) -> 4.7 k to GND at the buffer input -> SN74LV1T125 (SC-70-5, `+5V`, OE tied to GND = always enabled) -> `LED_DRV` after a 330 R -> first LED DIN. Chain nets `LED_D2` ... `LED_D9`, then 15 unnamed link nets, last DOUT open. | TIM1_CH1 + DMA1 ch2 | Chain order by designator (netlist): LED3 (first, on `LED_DRV`), LED4 ... LED26 (last, DOUT open). That is 24 LEDs. **Which LED sits under which key is not in the netlist** (the older order list in `ELECTRICAL-NOTES.md` uses old designators). Take it from the PCB. |
| POWER key LED, **1 LED** | `LED_PWR` (PB15) -> 4.7 k to GND -> SN74LV1T125 (`+5V`) -> 330 R -> `LED_DRV_PWR` -> LED27 DIN, DOUT open | TIM1_CH3N + DMA1 ch6 (or SPI2_MOSI + ch5) | separate string for fault isolation |
| Red indicator on `+5V` | `+5V` -> 3 k -> LED -> GND | none | lit whenever `+5V` is up |
| Red indicator on `+3.3V` | `+3.3V` -> 330 R -> LED -> GND | none | lit whenever `+3.3V` is up |

- All 25 SK6812 and both buffers run from `+5V` (4.95 V). Each LED has 100 nF on `+5V`.
- The data input threshold of the SK6812 is 0.65-0.7 x VDD, so the 3.3 V pins need the buffers (done).
- Static draw about 0.6 mA per LED dark (15 mA total). Firmware cap for the chain about 0.5 A (owner note).
- Timing for TIM1 at 125 MHz (HSE 25 MHz x 5): ARR = 155 (806 kHz, 1.24 us), CCR "0" = 38 (0.30 us), CCR "1" = 75 (0.60 us), then at least 65 zero periods (80 us latch). At 144 MHz: ARR 179, 43, 86.
- Because both strings use TIM1 (one time base), both are 800 kHz-class and in step. When only one string runs, leave the other channel at CCR = 0 (pin stays low).

---

## 4. Backlight, fan, tach, NTC, power key and hold, RTC

### 4.1 Backlight (display module ER-TFT035-6)

`PWM_BACKLIGHT` (PB6, TIM4_CH1) -> 330 R -> gate of a 2N7002K (100 k gate to GND) whose drain is `LCD_LEDK`. `LCD_LEDA` is `+5V` through a **15 R 1206** (resistor sets the current, no regulator). Display pins 2 and 3 are `LCD_LEDK`. At full duty about 83-110 mA from `+5V` (97 mA typical, 0.14 W in the resistor). PWM 20-25 kHz. Duty 0 = backlight off. With PB6 high-Z the gate is held low by 100 k: **backlight off at reset.**

### 4.2 Fan drive (2-wire 5 V fan, linear)

| Stage | Nets | Function |
|---|---|---|
| Set point | `FAN_PWM` (PB7) -> 10 k -> node A; node A has 2 x 1 uF to GND and **1 M to `+3.3V`**; -> 10 k -> op-amp A inverting input | PWM becomes a DC level. Corner about 8 Hz. |
| Loop | Op-amp A of the quad op-amp (TLV9064 class on `+5V`): + input = `FAN+` divided 10 k / 20 k (2/3); 100 nF feedback cap (integrator); output -> 1 k -> gate of a P-FET | `FAN+` = 1.5 x filtered PWM level = **0 to 4.95 V** at 0 to 100 % duty |
| Supply | P-FET source from `+5V` through a **0 R link**, with 22 uF + 100 nF | link can be replaced |
| Output | `FAN+` header H1 pin 1 (10 uF to GND); `FAN-` header H1 pin 2 -> **2.2 R shunt** to GND | |
| Fail-safe | the 1 M to `+3.3V` on node A | **PB7 Hi-Z (reset, no firmware) = fan at full speed.** 0 % duty (PB7 driven low) = fan 0.05 V = stopped. |

### 4.3 Tach (no tach wire: ripple of the motor current)

`FAN-` -> 100 nF -> ripple amp C (+ input biased to `MID` = 1.65 V through 100 k) gain 1 + 200 k / 2.2 k = 92 (R30 2.2 k; corner values per `FAN-TACH-REWORK.md`) -> 10 k -> comparator D (+ input) with 2.2 M positive feedback (hysteresis), - input = `MID` -> output -> 1 k -> **`FAN_TACH` (PB9)** + BAT54C clamp to `+3.3V`. Op-amps run on `+5V`, output can swing to 5 V: PB9 is FT, plus the clamp.
`MID` = `+3.3V` split by 2 x 100 k, 1 uF to GND.
**Pending value changes** (`FAN-TACH-REWORK.md`, 2026-11-29): R30 2.2 k -> 1 k, R36 2.2 M -> 3.3 M, R35 100 k -> 1 M, C20 4.7 uF -> 10 uF. The 11-26b netlist still has the old values (2.2 k, 2.2 M, 100 k, 4.7 uF). Firmware does not care, but the low-speed limit does (about 600 rpm old, about 250 rpm new).
Firmware facts (from the rework note): measure the time between pulses, no pulse for 0.5 s = stopped, start with a 100 % kick for about 200 ms, lowest running duty about 20 %. Pulses per revolution unknown (measure).

### 4.4 NTC

External 10 k NTC (B3950, 2-wire) on header H2 (pin 1 `NTC_BIAS`, pin 2 GND). `NTC_BIAS` = 10 k to `+3.3V` over the NTC, 100 nF to GND. Op-amp B follows it (unity buffer, on `+5V`), output -> 1 k -> `NTC` (PB0, ADC_IN8) with 10 nF to GND and a BAT54C clamp to `+3.3V`. Divider voltage at 25 C = 1.65 V. With no NTC fitted the node reads 3.3 V (open) and with a short it reads 0.

### 4.5 Power key and power hold (V203 does the toggle, no flip-flop)

| Piece | Nets |
|---|---|
| Key | `PWR_KEY` (PA0), key to `+3.3V`, 100 k to GND |
| Hold output | `PWR_HOLD` (PA3) -> 1 k -> `PWR_BUTTON_SWITCH` (gate of 2N7002K; 100 k to GND, 1 uF to GND) |
| Switch | the 2N7002K drain pulls `GATE_PWR` to GND through 10 k. Two P-FETs back to back: common source `IN_PSU`, one drain on `IN PWR` (raw input), the other drain on `OUT_PWR` (switched return to the main board). 100 k from `IN_PSU` to `GATE_PWR` keeps them off. 12 V zener (SOD-123FL) from `IN_PSU` to `GATE_PWR` limits Vgs. |
| Result | PA3 high = `OUT_PWR` follows `IN PWR` (minus the body diode before turn-on). PA3 low or reset = off. The 1 uF holds the gate through a short MCU reset. Power-on-reset state: off. |
| Sense | `IN_PSU_V` = raw input (before the switch, via 470 k / 47 k), `OUT_PSU_V` = after the switch. |

### 4.6 RTC and VBAT

32.768 kHz crystal (`OSC32_IN`/`OSC32_OUT` on PC14/PC15) with 18 pF per leg. VBAT (pin 1) = BAT54C OR of `+3.3V` and the CR2032 holder, 100 nF. The cell is never charged. With `+3.3V` present the cell is not loaded; with `+3.3V` gone the cell carries the RTC. HSE 25 MHz crystal with 33 pF per leg on `XI`/`XO`.

### 4.7 Buzzer

`BUZZER_PWM` (PA2, TIM2_CH3) -> 330 R -> 2N7002K (100 k gate to GND) -> buzzer (magnetic, 2.7 kHz) from `+5V`, BAT54 flyback diode to `+5V`.

---

## 5. Connectors, pin by pin

### 5.1 `CN1` cable to the main board (HANXIA HX 1.0-7P LT, main-board side is `CN5`)

| Pin | Panel net | Main-board net (netlist 2026-12-15) | Notes |
|---|---|---|---|
| 1 | `GND` | `GND` | |
| 2 | `GND` | `GND` | |
| 3 | `GND` | `GND` | was `+3.3V` in old docs: now GND on **both** boards. The panel is not powered through the cable. |
| 4 | `RX_FROM_BOARD` (PA10, 100 k to GND) | `TX_TO_DISPLAY_BUF` | UART main -> panel |
| 5 | `TX_TO_BOARD_BUF` (U7 buffer + 100 R from PA9) | `RX_FROM_DISPLAY` | UART panel -> main, no buffer or pull on the main side |
| 6 | `GND` | `GND` | |
| 7 | `INT_CH` (100 R from PA15) | `INT_CH` | panel -> main, no pull either side |
| 8, 9 | `GND` | `GND` | mounting tabs |

Main-board netlist confirms pins 4/5/7 and GND on 1, 2, 3, 6, 8, 9. A straight 1:1 cable.

### 5.2 Power tabs (two single quick-connect tabs, G480 type)

| Tab | Net | Meets (main board, `2026-12-15`) |
|---|---|---|
| tab 1 (both legs) | `IN PWR` = raw input, 21 V PD or 24 V brick | main-board net `PWR_S` (main tab 1) |
| tab 2 (both legs) | `OUT_PWR` = switched return | main-board net of the reverse-protection P-FET input (main tab 2) |

### 5.3 `FPC2` display FFC to the main board (20 pin, F1003-V-20-25T-R)

Pin 1 `TE`, 2 GND, 3 `TFT_RST`, 4 GND, 5 `CSX`, 6 GND, 7 `D/CX`, 8 GND, 9 `WRX`, 10 GND, 11 `D0`, 12 `D1`, 13 GND, 14 `D2`, 15 `D3`, 16 `D4`, 17 GND, 18 `D5`, 19 `D6`, 20 `D7`.
Main-board FFC connector is the same pin for pin (checked: TE via a resistor on pin 1, `TFT_RST_P` pin 3, `CSX_P` 5, `D/CX_P` 7, `WRX_P` 9, `D0_P` 11 ... `D7_P` 20). **No power on this cable.** The V203 touches none of these nets: the H417 drives the display (8-bit 8080, write-only; the panel ties RD high).

### 5.4 `FPC1` display module (50 pin, ER-TFT035-6 8080 8-bit)

| Pins | Net | Display function |
|---|---|---|
| 1 | `LCD_LEDA` | backlight anode (`+5V` via 15 R) |
| 2, 3 | `LCD_LEDK` | backlight cathode (to the PB6 FET) |
| 4-6 | open | NC |
| 7, 8, 9 | `LCD_IM0`, `LCD_IM1`, `LCD_IM2` | interface mode. Needs IM2 IM1 IM0 = **0 1 1** (8080 8-bit). Each net has two 0 R links, one to `+3.3V` and one to GND (see section 8). |
| 10 | `TFT_RST` | reset (10 k to GND on the panel) |
| 11-24 | GND | VSYNC, HSYNC, DOTCLK, DE, DB17-DB8 tied low (unused RGB/high bus) |
| 25-32 | `D7` ... `D0` | DB7..DB0 |
| 33 | open | SDO (leave open: correct) |
| 34 | GND | SDA (tie low: correct) |
| 35 | `+3.3V` | RD tied high (write only) |
| 36 | `WRX` | |
| 37 | `D/CX` | |
| 38 | `CSX` | |
| 39 | `TE` | tearing effect out |
| 40, 41 | `+3.3V` | VDDI |
| 42 | `+3.3V` | VCI |
| 43 | GND | |
| 44-47 | open | touch lines, touch unused |
| 48-52 | GND | |

### 5.5 Debug header `H3` (2 x 4, 2.54 mm; WCH-LinkE)

| H3 pin | Net | MCU pin |
|---|---|---|
| 1 | `SWDIO` | PA13 (34) |
| 2 | `GND` | |
| 3 | `SWCLK` | PA14 (37) |
| 4 | `+3.3V` | panel rail (output of the LDO) |
| 5 | `DEBUG_TX` | PA5 (15), USART4_TX remap |
| 6 | `RST` | NRST (7) |
| 7 | `DEBUG_RX` | PB5 (41), USART4_RX remap |
| 8 | `BOOT0` | BOOT0 (44) |

The pin numbers are the netlist pin numbers. The physical order is the footprint (2 rows x 4, pitch 2.54, 1-2 / 3-4 ... or 1-3-5-7 / 2-4-6-8: check the silkscreen). **Do not connect the LinkE 3V3 wire to H3 pin 4** (it is the LDO output). Connect SWDIO, SWCLK, GND (and RST if wanted). The WCH-Link UART TX/RX pins go to H3 pins 7/5 (crossed: LinkE RX to `DEBUG_TX`).

### 5.6 `H1` fan and `H2` NTC (2-pin, 2.54 mm)

| Header | Pin 1 | Pin 2 |
|---|---|---|
| `H1` fan | `FAN+` (0 to 4.95 V, 5 V 2-wire fan) | `FAN-` (to GND through 2.2 R) |
| `H2` NTC | `NTC_BIAS` | `GND` |

### 5.7 Coin cell

CR2032 holder: + = unnamed net `$2N110` (anode side of the VBAT OR diode), - = GND.

---

## 6. Power tree and powering the panel ALONE

### 6.1 Rails on the panel

```
IN PWR (tab 1, raw input 21-24 V, TVS 26 V to GND, 2 x 22 uF)
  |-- TPS54302 buck (always on, EN open) --> +5V  (about 4.95 V: FB 100 k / 13.7 k, 400 kHz, 15 uH)
  |        |-- 25 x SK6812, 2 x SN74LV1T125, buzzer, backlight (15 R), op-amps, fan (0 R link + P-FET), red 5 V indicator
  |        '-- ME6210A33 LDO --> +3.3V
  |                  |-- V203 (all VDD pins, VDDA), RTC OR (VBAT), TX buffer, display VDDI/VCI + RD, MID divider, NTC pull-up, encoder pull-ups, red 3.3 V indicator
  |-- 470 k / 47 k --> IN_PSU_V (PA1)
  '-- IN_PSU (via body diode of the first P-FET) --> power switch P-FETs --> OUT_PWR (tab 2) --> main board
```

The buck and the LDO are **always on whenever `IN PWR` is present**. The power switch FETs only gate `OUT_PWR` to the main board. The V203 has no sleep mode.

| Rail | Source | Present when only `IN PWR` is powered |
|---|---|---|
| `IN PWR` | tab 1 from the main board (or a bench supply) | yes (that is the input) |
| `IN_PSU` | `IN PWR` through the body diode of the first switch P-FET (about 0.7 V lower) | yes |
| `OUT_PWR` | switch FETs, only when `PWR_HOLD` is high | no, until firmware sets PA3 |
| `+5V` | TPS54302 from `IN PWR` | **yes** |
| `+3.3V` | ME6210A33 from `+5V` | **yes** |
| `MID` (1.65 V) | divider on `+3.3V` | yes |
| `VBAT` | `+3.3V` or the CR2032 | yes |
| any rail from the cable | none (cable pin 3 is GND now) | n/a |

### 6.2 What is alive with only the panel powered

Alive: V203 and its clocks, SWD, debug UART on H3, all 24 + 1 SK6812 LEDs and their buffers, both red indicator lamps (they prove the rails), keys, encoder, POWER key, buzzer, backlight FET (with a display module on `FPC1`, otherwise nothing to light), fan loop and tach amp (with a fan on H1), NTC chain (with an NTC on H2), RTC, both sense dividers, the power switch (PA3).
Not usable: the link to the H417 (`RX_FROM_BOARD` is held low by 100 k, idle low = framing/break; `TX_TO_BOARD_BUF` and `INT_CH` go to open cable pins). The display shows nothing: `TFT_RST` is held low (10 k to GND) and no data arrives. `OUT_PSU_V` reads about 0 until `PWR_HOLD` goes high; then it follows `IN PWR` (into an open tab 2, harmless).

### 6.3 How to power it alone

| Item | Value |
|---|---|
| Connect | bench supply **+ to the `IN PWR` tab** (tab 1, either leg) and **- to any panel GND**. Easy GND points: H3 pin 2, H2 pin 2, or any CN1 GND pin. Do **not** connect `OUT_PWR` (tab 2). |
| Voltage | **12 V** for the first power-up (anything 8 to 24 V works). Never above 24 V (the TVS clamps at 26 V standoff and the buck is rated 28 V). 5 V input puts the buck in dropout (`+5V` about 4.4 V, LEDs out of spec but the 3.3 V LDO still runs). |
| Polarity | **No reverse-polarity protection** on `IN PWR` (the TVS is a plain diode the wrong way). Set a current limit first. |
| Current limit | 300 mA is plenty. Expected about 70 mA at 5 V (LED standby 15 mA, V203 + LDO about 45 mA, indicators about 5 mA) = about 30-40 mA at 12 V; with all LEDs lit up to 0.5 A at 5 V = about 0.25 A at 12 V; backlight about 100 mA more. |
| Alive check | both red indicator lamps lit; `+5V` about 4.95 V; `+3.3V` about 3.3 V (H3 pin 4 is a good probe point). `IN_PSU_V` (PA1) reads about 0.091 x input. |
| Programming | WCH-LinkE on H3: SWDIO, SWCLK, GND (RST optional). No 3V3 wire. |
| Fan, NTC, display | optional; fit what you want to test (fan on H1, NTC on H2, module on FPC1). |

An alternative (3.3 V into H3 pin 4, V203 alone with LEDs dead and the LDO back-fed) is **not recommended**.

---

## 7. Firmware peripheral plan and DMA conflict check

### 7.1 Clock

HSE 25 MHz (3-25 MHz allowed) with PLL x5 = 125 MHz (the spec value), or any multiple up to 144 MHz. LSE 32.768 kHz for the RTC. All timing numbers below are for 125 MHz.

### 7.2 Peripheral plan

| Job | Pins | Peripheral | Notes |
|---|---|---|---|
| Key LED chain | PA8 | **TIM1_CH1 PWM + DMA1 ch2**, 576 words + zero tail | CC1E only; MOE = 1, BKE = 0 |
| POWER LED | PB15 | **TIM1_CH3N + DMA1 ch6** (CC3NE only, DMA request from CC3) | uses the same TIM1 time base as the key chain; fallback SPI2_MOSI + ch5 (see 7.3) |
| Link to the H417 | PA9, PA10 | **USART1** default map, TX **DMA ch4**, RX **DMA ch5 circular + IDLE interrupt** | up to 3-4.5 Mbaud, byte interrupts would eat the core. PA9 held low (GPIO) until the H417's hello. |
| Backlight | PB6 | **TIM4_CH1 PWM** 20-25 kHz | |
| Fan | PB7 | **TIM4_CH2 PWM** same period as the backlight (25 kHz) | no remap |
| Fan tach | PB9 | **EXTI9** (both edges or one edge) with the 64-bit RISC-V SysTick counter (STK_CNTL/H, HCLK or HCLK/8) read as the timestamp | TIM4_CH4 capture also possible but TIM4 wraps every 40 us at 25 kHz, so it needs an update-event count; and TIM4_CH4 has no DMA. EXTI9 plus SysTick is cleaner. About 50-400 interrupts per second. |
| Sense and NTC | PA1, PA4, PB0 | **ADC1** scan of IN1, IN4, IN8, continuous, **DMA1 ch1 circular** (3 half-words), sample time 239.5 cycles, ADCCLK 14 MHz or less | divider source impedance 43 k with 100 nF to GND: use the longest sample time. Optional analog watchdog on IN1 for an input drop. Use VREFINT (IN17) to correct the 3.3 V LDO rail. |
| Encoder | PA6, PA7 | **TIM3 encoder mode** (SMS = 011), input filter in ICxF | read CNT in the scan tick |
| Buzzer | PA2 | **TIM2_CH3 PWM** 2.7 kHz, 50 % | |
| POWER key | PA0 | GPIO input, EXTI0 rising edge to flag, debounce in the tick | |
| Power hold | PA3 | GPIO out | |
| Key matrix | PB10-14 (read), PA11, PB1, PB3, PB4, PB8 (rows) | GPIO + a periodic tick from the **SysTick compare** (RISC-V SysTick) or TIM4 update (25 kHz / N). One row per tick: read columns of the row driven in the previous tick, release it, drive the next. About 5 kHz tick = 1 kHz full scan, 5-10 ms debounce per key. The row settle time (about 50 k x 30 pF = 1.5 us) is covered by the tick, no busy-wait. | no DMA (rows split over two ports) |
| Debug | PA5 (TX), PB5 (RX) | **USART4 remap** (AFIO_PCFR2 USART4_RM[0] = 1) | TX by interrupt ring buffer (DMA ch1 is the ADC), RX on **DMA ch8** circular + IDLE, or WCH SDI printf over SWD. Leave CK, CTS, RTS off: the remap puts them on PA6, PA7 and PA15. |
| INT to H417 | PA15 | GPIO | |
| RTC | PC14, PC15 | RTC on LSE, VBAT | |
| Park pins | PC13, PA12 | input pull-down | |

### 7.3 DMA1 channel map (CH32V20x_D6, 8 channels, RM Table 11-5), conflicts checked

| Ch | Requests that share this channel | Used here | Conflict |
|---|---|---|---|
| 1 | ADC1, USART4_TX, TIM2_CH3, TIM4_CH1 | **ADC1 (circular)** | None as long as buzzer (TIM2_CH3), backlight (TIM4_CH1) and USART4_TX use no DMA. USART4_TX stays interrupt driven. |
| 2 | SPI1_RX, USART3_TX, TIM1_CH1, TIM2_UP, TIM3_CH3 | **TIM1_CH1** key LEDs | none |
| 3 | SPI1_TX, USART3_RX, TIM1_CH2, TIM3_CH4/UP | free | |
| 4 | SPI2_RX, USART1_TX, I2C2_TX, TIM1_CH4/TRIG/COM, TIM4_CH2 | **USART1_TX** | none (TIM4_CH2 fan PWM uses no DMA; TIM1_CH4 is not enabled) |
| 5 | SPI2_TX, USART1_RX, I2C2_RX, TIM1_UP, TIM2_CH1, TIM4_CH3 | **USART1_RX** | **This is the conflict of the old plan**: SPI2_TX (POWER LED) and USART1_RX both want ch5. Resolved by moving the POWER LED to TIM1_CH3N on ch6. |
| 6 | USART2_RX, I2C1_TX, TIM1_CH3, TIM3_CH1/TRIG | **TIM1_CH3** POWER LED | none (TIM3 encoder uses no DMA) |
| 7 | USART2_TX, I2C1_RX, TIM2_CH2/CH4, TIM4_UP | free | |
| 8 | USART4_RX | **USART4_RX** (debug, optional) | none |

Notes:
- Fallback if the TIM1_CH3N idea fails on the bench (complementary output with only CC3NE set): POWER LED on SPI2_MOSI + ch5, USART1_RX on interrupts or moved to ch5 only while the LED is idle. The first plan is better: no sharing.
- TIM1: three pins of the default map collide with the matrix (`BKIN` PB12, `CH1N` PB13, `CH2N` PB14) and one with a row (`CH4` PA11). Rule: only CC1E (PA8) and CC3NE (PB15) are ever set, BKE = 0.
- TIM4: `CH3` is PB8 = `KEY_ROW5`. Never set CC3E.
- USART1 CTS (PA11) and RTS (PA12) stay off. USB (PA11/PA12) stays off.
- ADC trigger option if a fixed rate is wanted: TIM4_CC4 or TIM2_CC2 as external trigger (no pin needed). Continuous scan with circular DMA already keeps the newest value in RAM.
- Interrupt priority: DMA transfers of the LED streams are not interrupted; keep USART1 IDLE and EXTI9 above the key tick.

---

## 8. Anything that looks wrong, unconnected or stale

1. **Open pins:** PC13 (pin 2) and PA12 (pin 33) have no net. Park them as pull-down inputs. The old spec's other "free" pins (PA11, PB7, PB9) are now used (row 1, fan PWM, tach) and PB0 became the NTC input; the old row-1 pin PB0 is not a row any more.
2. **`LCD_IM0/1/2` jumper resistors:** every net has two 0 R links (one to `+3.3V`, one to GND) and the netlist cannot show which are fitted. Need IM2 IM1 IM0 = 0 1 1. Fit exactly three: the `+3.3V` link on IM0, the `+3.3V` link on IM1, the GND link on IM2 (nets: `LCD_IM0` to `+3.3V`, `LCD_IM1` to `+3.3V`, `LCD_IM2` to GND). The BOM csv says three are "DNP, must be set not in BOM or they short 3.3 V to GND": check the real board. (Fitting both links of one pair shorts `+3.3V` to GND.)
3. **Fan tach rework values not in the 11-26b netlist** (R30, R36, R35, C20 still old). Fresh netlist needed to see if the schematic was updated.
4. **`TX_TO_BOARD` idle:** held low by 100 k and the buffer U7 drives cable pin 5 low until PA9 becomes USART TX. The main-board pin has no pull: firmware rule: keep PA9 a GPIO low until the H417's hello (already in the spec). `RX_FROM_BOARD` is pulled **low** by 100 k, so with the main board off the UART RX sees a constant low (one framing error, no more edges). Do not treat that as data. UART idle is high when the main board is on.
5. **`INT_CH` has no pull on either board**, only 100 R on the panel. Keep PA15 high-Z until the H417 is up.
6. **Cable pin 3 is GND on both boards** (main-board netlist 2026-12-15 confirms). Any old document that says `CN5.3 = +3.3V` is stale.
7. **No reverse polarity or inrush protection on `IN PWR`** (TVS only). Matters for the bench supply test.
8. **ADC reference is the 3.3 V LDO** (VDDA direct on `+3.3V`, no ferrite, no separate reference). Sense readings are good to a few percent unless corrected with VREFINT. Fine for power-state decisions.
9. **PB0 (NTC) and PA0-PA7 are not 5 V tolerant.** PB0 is protected by the BAT54C clamp. Nothing else on these pins sees more than 3.3 V (checked: PA0 key to `+3.3V`, PA1/PA4 dividers, PA6/PA7 pull to `+3.3V`).
10. **Remap side effects:** USART4 remap (PA5/PB5) also moves CK/CTS/RTS to PA6/PA7/PA15 (encoder and INT_CH). Keep those USART4 functions disabled.
11. **TIM4_CH4 (tach pin) has no DMA request** on the V203. The tach can only use an interrupt (EXTI9 or the capture interrupt).
12. **LED chain to key mapping** is not in the netlist (see section 3). Read it from the PCB before writing the key-LED table.
13. **Unconnected pins that are fine:** buffer U7 pin 1 (NC), buck EN (open, internal pull-up, always on), last DOUT of the two LED strings, LCD1 symbol (mechanical only).
14. **Display data and reset do not pass the V203.** `TFT_RST` has only a 10 k pull-down on the panel, so the display sits in reset until the H417 releases it. The V203 only controls its backlight.
15. **Front-panel BOM csv and the V203 spec use the old designators** (e.g. buck U19, power MOSFET Q10, CN5). Use the net names of this file.

STATUS: DONE
