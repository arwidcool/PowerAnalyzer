# A: Front-panel (V203) firmware requirements, from the docs

Date 2026-12-19. Read-only research. Nothing on the panel has been measured on hardware.
Root `SMU` = `G:/Other computers/Main PC/Sebbe Module/SMU`. `E/` = `SMU/front-panel/06-electrical/`. `PA/` = `SMU/PowerAnalyzer/`.
Authority used: live netlist > datasheet > CURRENT-SPEC and DECISIONS > older notes.
Netlist used: `SMU/netlists/live/Netlist_FrontPanel_V1.0_2026-11-26b.tel` (the newest on disk, parsed by net; designators not used).
EasyEDA was not opened, so there is no fresh export: if the owner edited the panel after 11-26, re-check the pin table in 1.2.
Marks: [N] seen in the netlist, [D] doc only, [H417] seen in the H417 source, [I] my inference, [U] unverified or open.

---------------------------------------------------------------------------------------------------------------------

## 1. Every firmware function the V203 must do

### 1.1 Function list

| # | Function | What it must do | Source |
|---|---|---|---|
| F1 | Early boot, reset cause | Start IWDG at once. Read the RCC reset flags: power-on reset means start OFF and clear the saved power state; watchdog or software reset means restore `PWR_HOLD` (PA3) from the backup register as the very first code. Hold PA9 low (GPIO), PA15 `INT_CH` high-Z, LED data low, fan PWM defined. The 1 uF + 100 k on the switch FET gate bridges only about 100 ms (about 70 ms above threshold) | E/POWER-KEY-LED-CONTROLLER-SPEC.md:325, 335-339; :73-85 |
| F2 | Clock policy | Run whenever any power is present, never Sleep/Stop/Standby. Standby (instrument off) at reduced clock (HSI 8 MHz, about 1.2 mA); awake at 72 MHz or less (LDO heat). Test builds may use HSE 25 MHz (bring-up step 1.8) | E/POWER-KEY-LED-CONTROLLER-SPEC.md:73-85, :155-160; PA/docs/bringup/PowerAnalyzer-SMU-Master-and-Bringup.md:196 |
| F3 | POWER key and switch | PA0 `PWR_KEY` (active high, 100 k pull-down), debounce in firmware. Short press while off: PA3 high only if the input sense is in a ready window (19.5-25.5 V, or 4.5-5.5 V USB-C standby), else ignore. Short press while on: tell the H417 "going down", wait for its acknowledge (time-out about 3 s), then PA3 low. Long press (about 4 s) while on: PA3 low at once. Key state in a BKP register | E/POWER-KEY-LED-CONTROLLER-SPEC.md:298-345 |
| F4 | Input sense ADC | PA1 `IN_PSU_V` and PA4 `OUT_PSU_V`: 470 k / 47 k + 100 nF, ratio 0.0909 (24 V reads 2.18 V). ADC reference is VDDA (+3.3V, about +-3 %); use VREFINT and one stored constant to tighten | E/POWER-KEY-LED-CONTROLLER-SPEC.md:273-283; E/FRONT-PANEL-BOM-AND-SPEC-REVIEW.md:193-196 |
| F5 | POWER LED state machine | One SK6812 on PB15 (SPI2 MOSI + DMA). dark = no input (V203 unpowered); steady yellow = 4.5-5.5 V; pulsing yellow = PD failed (still 5 V after the time-out, default about 3 s); red = bad power; blue = good 19.5-25.5 V, instrument off; green = `OUT_PWR` present and the H417 reported good | E/POWER-KEY-LED-CONTROLLER-SPEC.md:98-118; DECISIONS.md:293 |
| F6 | Key matrix | 5 x 5, 22 keys + encoder push, no diodes. Rows PA11, PB1, PB3, PB4, PB8 open-drain outputs (one low at a time, the others released); columns PB10-PB14 inputs with internal pull-up. About 1 ms full scan, 5-10 ms debounce, ignore 3+ key phantom patterns. Long press (default 600 ms) and auto-repeat are the V203's | E/KEY-MATRIX-AND-V203-PINS-SPEC.md:17-33, :54-56, :73-74; PA/firmware/main-h417/DATA/PANEL_LINK.md:56-58 |
| F7 | Encoder | TIM3 encoder mode on PA6/PA7 (SMS = 011), RC filter on the pins, 15 pulse / 30 detent EC11. Acceleration is the V203's. Send signed detents, at most every 5 ms, positive = clockwise (A and B are swapped against the first plan: set direction in firmware) | E/KEY-MATRIX-AND-V203-PINS-SPEC.md:52-53, :73-74; PANEL_LINK.md:51; DECISIONS.md:32 |
| F8 | Key LED chain | 24 SK6812MINI-EA on PA8 (TIM1_CH1 + DMA1 ch2) through a 3.3 V to 5 V shifter. Cap total chain current about 0.5 A in firmware (full white would be 0.86-1.04 A). LED data low (dark) in standby and whenever the H417 is gone | E/ELECTRICAL-NOTES.md:64-76; E/FRONT-PANEL-BOM-AND-SPEC-REVIEW.md:181-191 |
| F9 | LED command handling | Apply the H417 `LED` frame: 25 states, high nibble mode (0 off, 1 steady, 2 blink 1 Hz, 3 blink 4 Hz, 4 pulse), low nibble colour (0 white, 1 red, 2 green, 3 blue, 4 yellow, 5 cyan, 6 magenta, 7 orange). Index 0-23 = key chain in chain order, 24 = POWER LED (panel may ignore it: it owns that LED) | PANEL_LINK.md:40-42 |
| F10 | Backlight | PB6 `PWM_BACKLIGHT` = TIM4_CH1, 25 kHz, to a low-side 2N7002K on `LCD_LEDK`; `LCD_LEDA` from `+5V` through 15 R (about 120 mA). Duty follows the `BACKLIGHT` percent 0-100 (linear) | CURRENT-SPEC.md:1014, :1036; PANEL_LINK.md:34; netlist `PWM_BACKLIGHT`, `LCD_LEDK`, `LCD_LEDA` [N] |
| F11 | Buzzer | PA2 `BUZZER_PWM` = TIM2_CH3, 2.7 kHz, through a 2N7002K low-side driver; buzzer on `+5V` | E/KEY-MATRIX-AND-V203-PINS-SPEC.md:48; netlist [N] |
| F12 | Fan drive | PB7 `FAN_PWM` = TIM4_CH2 at 25 kHz (shared timer with the backlight) into the 2-pole RC and linear stage. Command 0 = fan stopped. Kick: about 200 ms at 100 % from stop, then step down. Lowest running duty about 20 % (model; measure the real fan). PB7 floating = full speed (fail-safe) | E/FAN-AND-NTC-SPEC.md:92-96, :178-185; E/FAN-TACH-REWORK.md:39-45 |
| F13 | Fan tach | PB9 `FAN_TACH` (EXTI9, rising) with a 64-bit SysTick timestamp (spec) or timer capture (rework note, open). Median of 4, time-out 500 ms (stopped/stalled), valid 300-15000 rpm, minimum spacing 0.4 x expected period, 4 dips per rev default (calibrate per fan) | E/FAN-AND-NTC-SPEC.md:180; E/FAN-TACH-REWORK.md:39-45 |
| F14 | NTC | PB0 `NTC` = ADC_IN8, about 10 Hz, median of 5, B-equation (10 k B3950). Open or short = sensor fault: fan full speed plus warning. AUTO curve 35 C off/min to 60 C full (start values) | E/FAN-AND-NTC-SPEC.md:123-145, :176-177, :218 |
| F15 | Fault reports | `FAN_FAULT`, `FAN_STALLED`, `NTC_FAULT` go to the H417 as new message types; the V203 never acts on the output stage; the H417 decides about derating | E/FAN-AND-NTC-SPEC.md:181 (not in protocol v1, see 6) |
| F16 | RTC | On-chip RTC on LSE 32.768 kHz (PC14/PC15), backup domain on VBAT (CR2032 OR-ed with `+3.3V` by a BAT54C, cell never charged). Answer `RTC_GET`, apply `RTC_SET`, report valid flag in HELLO | CURRENT-SPEC.md:1074-1090; E/KEY-MATRIX-AND-V203-PINS-SPEC.md:42-43; PANEL_LINK.md:35-36, :49 |
| F17 | H417 link | USART1 PA9 TX / PA10 RX, 1 Mbaud 8N1, frames in section 2. TX stays GPIO low until the first H417 HELLO, then USART1_TX; back to low on "going down" or link loss. `INT_CH` PA15 high-Z until the H417 is up (not used in v1) | E/POWER-KEY-LED-CONTROLLER-SPEC.md:29-46, :285-296; PANEL_LINK.md:6-15 |
| F18 | Link watchdog | No frame from the H417 for 3 s: dim the LEDs, keep the RTC, return to waiting for HELLO | PANEL_LINK.md:66-67 |
| F19 | Debug output | USART4 remapped PA5 TX / PB5 RX (header pins 5 and 7), or SDI printf over SWD. Datasheet confirms USART4_TX_1 on PA5 and USART4_RX_1 on PB5 | E/KEY-MATRIX-AND-V203-PINS-SPEC.md:51, :63, :79-80; Datasheets/MD/CH32V203DS0.md (pin table) |
| F20 | Update path | Custom IAP bootloader in V203 user flash that restores PA3 first. Never the WCH ROM bootloader (BOOT0) while the instrument is on. Not written yet | E/POWER-KEY-LED-CONTROLLER-SPEC.md:341-345; E/KEY-MATRIX-AND-V203-PINS-SPEC.md:82-91 |
| F21 | Standby behaviour | Instrument off: poll key, read `IN_PSU_V`/`OUT_PSU_V`, drive the POWER LED colour, hold fan at 0, key LEDs dark, matrix idle | E/POWER-KEY-LED-CONTROLLER-SPEC.md:82-84, :178-182 |

### 1.2 Pin table (netlist 11-26b, by net) [N]

| Pin | Port | Net | Use | Pin | Port | Net | Use |
|---|---|---|---|---|---|---|---|
| 1 | VBAT | `VBAT` | cell / +3.3V via BAT54C | 25 | PB12 | `KEY_COL3` | input (also SPI2_NSS: do not enable) |
| 2 | PC13 | none | free | 26 | PB13 | `KEY_COL4` | input (also SPI2_SCK: leave as GPIO) |
| 3, 4 | PC14, PC15 | `OSC32_IN/OUT` | LSE | 27 | PB14 | `KEY_COL5` | input (also SPI2_MISO: leave as GPIO) |
| 5, 6 | PD0, PD1 | `XI`, `XO` | 25 MHz HSE (33 pF) | 28 | PB15 | `LED_PWR` | POWER LED data, SPI2_MOSI + DMA |
| 7 | NRST | `RST` | reset | 29 | PA8 | `LED_MCU` | key LED chain, TIM1_CH1 + DMA |
| 10 | PA0 | `PWR_KEY` | POWER key | 30 | PA9 | `TX_TO_BOARD` | USART1_TX (100 k pull-down) |
| 11 | PA1 | `IN_PSU_V` | ADC | 31 | PA10 | `RX_FROM_BOARD` | USART1_RX (100 k pull-down) |
| 12 | PA2 | `BUZZER_PWM` | TIM2_CH3 | 32 | PA11 | `KEY_ROW1` | open-drain row (USB pin: USB off) |
| 13 | PA3 | `PWR_HOLD` | switch FET, high = on | 33 | PA12 | none | free |
| 14 | PA4 | `OUT_PSU_V` | ADC | 34, 37 | PA13, PA14 | `SWDIO`, `SWCLK` | debug header |
| 15 | PA5 | `DEBUG_TX` | USART4_TX remap | 38 | PA15 | `INT_CH` | via 100 R, high-Z |
| 16 | PA6 | `ENC_B` | TIM3_CH1 | 39 | PB3 | `KEY_ROW3` | row |
| 17 | PA7 | `ENC_A` | TIM3_CH2 | 40 | PB4 | `KEY_ROW4` | row |
| 18 | PB0 | `NTC` | ADC_IN8 | 41 | PB5 | `DEBUG_RX` | USART4_RX remap |
| 19 | PB1 | `KEY_ROW2` | row | 42 | PB6 | `PWM_BACKLIGHT` | TIM4_CH1 |
| 20 | PB2 | `BOOT1` | 10 k to GND | 43 | PB7 | `FAN_PWM` | TIM4_CH2 |
| 21 | PB10 | `KEY_COL1` | input | 44 | BOOT0 | `BOOT0` | 4.7 k to GND, button |
| 22 | PB11 | `KEY_COL2` | input | 45 | PB8 | `KEY_ROW5` | row |
| 46 | PB9 | `FAN_TACH` | EXTI9 | 8,9,23,24,35,36,47,48 | supplies | `+3.3V`, `GND` | |

Matrix (rows x columns), and the H417 key ids (PANEL_LINK.md:56-58) [I for the id mapping]:

| | COL1 | COL2 | COL3 | COL4 | COL5 |
|---|---|---|---|---|---|
| ROW1 | SOFT1 = 0 | SOFT2 = 1 | SOFT3 = 2 | SOFT4 = 3 | SOFT5 = 4 |
| ROW2 | 7 = 23 | 8 = 24 | 9 = 25 | SIDE1 = 5 | SIDE2 = 6 |
| ROW3 | 4 = 20 | 5 = 21 | 6 = 22 | SIDE3 = 7 | ENC push = 8 |
| ROW4 | 1 = 17 | 2 = 18 | 3 = 19 | OUTPUT = 9 | spare |
| ROW5 | `.` = 10 | 0 = 16 | DEL = 11 | ENTER = 12 | spare |

Source of the matrix: E/KEY-MATRIX-AND-V203-PINS-SPEC.md:21-27; netlist row/column nets agree [N] (encoder push D = `KEY_COL5`, E = `KEY_ROW3`). Digit id = 16 + d.
The physical SIDE1..3 and SOFT1..5 order comes from PnP comments only (bringup/research/B-front-panel.md:140-155): confirm by shorting pads at bring-up.

### 1.3 Peripheral and DMA plan implied by the docs

- DMA1 map confirmed in the RM (`Datasheets/MD/CH32FV2x_V3xRM.md:7274-7284`): ch1 ADC1 (also TIM2_CH3, TIM4_CH1), ch2 TIM1_CH1, ch4 USART1_TX, ch5 USART1_RX (also SPI2_TX, TIM1_UP), ch6 TIM1_CH3.
- The spec (E/KEY-MATRIX-AND-V203-PINS-SPEC.md:69-71) puts the POWER LED on SPI2_TX = ch5, which collides with USART1_RX, and therefore makes the link RX interrupt-driven. Its own fallback is the POWER LED on TIM1_CH3N (PB15 default pin) with DMA1 ch6, which frees ch5 for USART1_RX DMA. That fallback fits the owner's DMA rule better (section 4). Both LED strings share the 800 kHz bit period, so one TIM1 can serve both [I].
- SPI2 on the POWER LED path: PB12/PB13/PB14 are matrix columns, so SPI2 must be TX-only with software NSS and only PB15 set to the alternate function [I].
- ADC: PA1, PA4, PB0 (plus VREFINT), DMA1 ch1.
- TIM4: both PWM channels at 25 kHz; TIM2_CH3 for the buzzer; TIM3 encoder; TIM1 LED chain.

---------------------------------------------------------------------------------------------------------------------

## 2. The UART link to the H417

Authority: `PA/firmware/main-h417/DATA/PANEL_LINK.md` (protocol v1, written 12-14, not run against a panel) and the H417 code `src/board/PanelLink.cpp` (checked: frame format, types, timings agree) [H417]. The panel owns the V203 side.

### 2.1 Wires

| Net | H417 | V203 | Panel buffer |
|---|---|---|---|
| `TX_TO_DISPLAY` / `RX_FROM_BOARD` | PA2 USART2_TX AF7 | PA10 USART1_RX | direct, 100 k pull-down on the panel net |
| `RX_FROM_DISPLAY` / `TX_TO_BOARD` | PA3 USART2_RX AF7 | PA9 USART1_TX | SN74LVC1G17-class buffer (Ioff) + 100 R, 100 k pull-down on its input |
| `INT_CH` | PC3 | PA15 | 100 R series on the panel; unused in v1 |

`CN5` (main) / `CN1` (panel), HX 1.0-7P: pin 1, 2, 3, 6 and shell 8, 9 = GND, pin 4 `RX_FROM_BOARD`, pin 5 `TX_TO_BOARD_BUF`, pin 7 `INT_CH`. Netlist agrees on the panel [N]. No power on the cable (CURRENT-SPEC.md:1011-1014; E/ELECTRICAL-NOTES.md:23-33; E/MAIN-BOARD-INTERFACE-AND-SPADE-TERMINALS.md:29-38).

### 2.2 Line settings and frame

- 1 000 000 baud, 8N1, no flow control. Constant on the H417: `CFG_PANEL_BAUD` (`include/board_config.h:698`).
- Frame: `0xA5 | len | type | payload (len-1 bytes) | crc_lo | crc_hi`. `len` = type + payload bytes, 1 to 32. CRC16-CCITT (poly 0x1021, init 0xFFFF, MSB first, no final xor) over `len`, `type`, payload, little endian. `0xA5` may occur inside a frame, only the CRC proves a frame. On a bad length or CRC drop one byte and hunt the next `0xA5`. A frame that stops half way for 20 ms is dropped. Multi-byte values little endian. No acknowledgements: loss is covered by state replay (PANEL_LINK.md:17-26; PanelLink.cpp:108-185).
- Worked bytes: H417 HELLO `A5 03 01 01 00 1D 1B`; panel HELLO `A5 05 81 01 01 00 01 35 94` (PANEL_LINK.md:87).
- 1 Mbaud timing on the V203: USARTDIV must come from a crystal clock, HSI is +-2.2 % and 8 MHz / 16 gives only 500 kbaud as the maximum [I]. 25 MHz HSE with PLL x5 = 125 MHz gives exactly 7.8125 (E/FRONT-PANEL-BOM-AND-SPEC-REVIEW.md:98); other awake clocks that divide exactly: 50 MHz (3.125) and 75 MHz (4.6875) [I]. Changing the system clock changes the divisor: the baud register must be reloaded with it.

### 2.3 H417 to panel

| Type | Name | Payload | Panel action |
|---|---|---|---|
| 0x01 | HELLO | ver (1), flags | First one releases PA9 to USART1_TX and answers 0x81. Sent every 500 ms until answered |
| 0x02 | LED | start, n, n x state | Apply (F9). H417 sends all 25 (start 0, n 25) |
| 0x03 | BACKLIGHT | percent 0..100 | Set PB6 duty (F10) |
| 0x04 | RTC_SET | epoch u32 (Unix s UTC) | Set RTC, no reply (H417 follows with RTC_GET) |
| 0x05 | RTC_GET | none | Answer 0x85 |
| 0x06 | STATE | 1 good, 2 going down, 3 fault | 1 = instrument good: POWER LED green, enable TX/key events/key LEDs. 2 and 3: see 6 |
| 0x07 | PING | none | Answer 0x87 PONG. Sent every 1 s while up |

### 2.4 Panel to H417

| Type | Name | Payload | When |
|---|---|---|---|
| 0x81 | HELLO | ver, fw_major, fw_minor, flags | Answer to HELLO, and again after every panel reset. flags bit 0 = RTC valid (battery held) |
| 0x82 | KEY | id, kind | kind 1 down, 2 up, 3 long press, 4 auto-repeat. Ids in 1.2 |
| 0x83 | ENC | delta i8 | Detents since the last frame, after acceleration, positive = clockwise, at most every 5 ms |
| 0x84 | POWER | kind | 1 short press, 2 long press, 3 release. The V203 does the on/off itself; for the UI |
| 0x85 | RTC | valid, epoch u32 | Answer to RTC_GET. valid 0 = never set |
| 0x87 | PONG | uptime_ms u32 | Answer to PING |

### 2.5 Link rules and who owns what

1. H417 sends HELLO every 500 ms until the panel answers; the panel answers HELLO and the link is up.
2. On every panel HELLO the H417 sends LED (if set), BACKLIGHT (if set), STATE 1, RTC_GET. A panel that resets is brought back by its own new HELLO.
3. H417 takes its wall-clock base from the RTC answer; the PC sets it later with RTC_SET. Wall-clock time is only for the display; acquisition time stamps never come from it (PANEL_LINK.md:60-68; CURRENT-SPEC.md:1074-1090).
4. While up, PING every 1 s. Any valid frame counts as life. No frame for 3 s: H417 declares link down, fault `panel` (code 50), restarts HELLO. The panel does the same for the H417 (no PING for 3 s: dim LEDs, keep the RTC).
5. The H417 accepts events only from a panel that sent HELLO since the last link loss.
6. Ownership. V203: matrix scan, debounce, long press, repeat, encoder decode and acceleration, POWER key and switch FET, POWER LED colour, key LED rendering, backlight PWM, buzzer, fan, NTC, RTC, input-voltage sensing. H417: everything on screen (FSMC, ILI9488, TE), UI logic, LED command content, backlight level, PD negotiation, "good" decision, RTC setting from PC. The V203 does not touch the display bus.
7. H417 mailbox to the UI (V3F): `link` 0/1/2 and a ring of 8 events (kind 1 down, 2 up, 3 long, 4 repeat, 5 encoder, 6 power) (PANEL_LINK.md:70-75).

---------------------------------------------------------------------------------------------------------------------

## 3. Power-up, POWER key, always-on, RTC, fan/NTC, LEDs, backlight, knob ring

### 3.1 Power chain on the panel [N for nets, D for values]

- Two 4.8 mm tabs: `IN PWR` (raw input from the main board `PWR_S` tab) and `OUT_PWR` (back to the main board). Panel switch = back-to-back P-FETs on `GATE_PWR`, pulled down by a 2N7002K whose gate net `PWR_BUTTON_SWITCH` = 1 k from `PWR_HOLD` (PA3), 100 k and 1 uF to GND. Without the V203 driving PA3 high, `OUT_PWR` stays 0 V and the main board is dead (E/POWER-KEY-LED-CONTROLLER-SPEC.md:298-325; bringup/research/B-front-panel.md:26-34).
- TPS54302 from `IN PWR`, EN open, always on, output `+5V` (about 4.95 V, FB 100 k / 13.7 k). ME6210A33PG from `+5V` gives the one panel `+3.3V` (V203, display, buffer; about 40-45 mA). Two red LEDs show `+5V` and `+3.3V` (LED1 via 3 k, LED2 via 330 R). `CN5.3` is unused (E/POWER-KEY-LED-CONTROLLER-SPEC.md:19-47, :49-72).
- Panel ground is `GND`, never `PGND` (CURRENT-SPEC.md:1052-1066).
- The V203 therefore runs from the moment `IN PWR` rises above the buck start threshold (about 4.4 V rising), including USB-C 5 V (about 4.3-4.5 V through the buck, estimate).

### 3.2 Sequence (rev 5.3 / 5.4, E/POWER-KEY-LED-CONTROLLER-SPEC.md:68-72, :209-216)

1. Input present: V203 starts, POWER LED shows the input state, key chain data low, TX/`INT_CH` not driven, PA3 low (cold power-up is OFF).
2. POWER pressed: if the window check passes, PA3 high, the switch closes, the main board and H417 boot.
3. H417 HELLO arrives, V203 answers, H417 sends STATE 1 ("good"): V203 enables key events and key LEDs, POWER LED green.
4. Shutdown: key chain data low, TX/`INT_CH` high-Z, back to 1.
- Blank panel firmware leaves the switch off (DECISIONS.md:31).

### 3.3 Always-on rules

- The V203 never enters Sleep/Stop/Standby; it is not a wake-up design (the key is polled by a running MCU). Watchdog reset is the only restart, and the 1 uF on the gate bridges it (E/POWER-KEY-LED-CONTROLLER-SPEC.md:73-85).
- Back-power rules so a standby panel does not drive the unpowered H417: PA9 low until the H417 HELLO, PA15 high-Z, `TFT_RST` has a 10 k pull-down on the panel [N: `R37` 10 k to GND], `RX_FROM_BOARD` 100 k pull-down [N] (E/POWER-KEY-LED-CONTROLLER-SPEC.md:29-46, :285-296). Standby draw about 0.1-0.15 W.

### 3.4 RTC and VBAT

- LSE crystal on PC14/PC15 with 18 pF each. VBAT = CR2032 holder OR-ed with `+3.3V` through BAT54C: cell never charged, VBAT never floats [N] (E/KEY-MATRIX-AND-V203-PINS-SPEC.md:42-43). Expect about +-20 ppm to about 36 ppm slow (crystal load estimate in E/FRONT-PANEL-BOM-AND-SPEC-REVIEW.md:198-205); corrected from the H417 whenever linked.
- Trap [I]: with a cell fitted, the backup registers (power-state byte) survive a VDD power cycle. The power-on-reset test must use the RCC reset flags, not "BKP is empty". RTC init must not trigger a backup-domain reset that wipes the power-state register.
- Bring-up check: time holds over a power cycle (step 1.16).

### 3.5 Fan and NTC

- 2-wire 5 V fan on a header, linear drive from filtered PWM (PB7), shunt-ripple tach to PB9 via a comparator, TLV9064 on `+5V`. NTC 10 k B3950 on a header, buffered, clamped by BAT54C to `+3.3V`, into PB0 (E/FAN-AND-NTC-SPEC.md:75-145).
- Delivered boards carry v0.8 values (R30 2.2k, R36 2.2M, R35 100k, C20 4.7 uF) [N]. Rework v0.9 (R30 1k, R36 3.3M) is simulated; v0.10 (R35 1M, C20 10 uF) is not simulated (E/FAN-TACH-REWORK.md:8-37). Whether the rework is done is not recorded.
- The silkscreen near the NTC header says 100K; the design is 10 k (bringup chapter 5 step 0.4). Fit 10 k.
- Standby: command 0, fan stopped. Firmware limits for the real fan are not measured: start/stall voltage, dip depth, pulses per rev.
- Q for the fan stage: dissipation up to about 0.4 W in the SOT-23 P-FET at 150 mA.

### 3.6 LEDs

- Two strings: 24 key LEDs on PA8 through an SN74LV1T125 shifter with a 4.7 k pull-down (dark while the V203 resets), and the POWER LED on PB15 through its own shifter and 4.7 k pull-down. Both on `+5V` (SK6812 needs 3.7-5.5 V). Each LED draws 0.6 mA when dark (25 x 0.6 = 15 mA) (E/POWER-KEY-LED-CONTROLLER-SPEC.md:24-27, :64-67).
- Chain order as wired (DECISIONS.md:348, E/ELECTRICAL-NOTES.md:67): LED 14, 15, 19, 11, 10, 9, 8, 7, 13, 12, 1, 18, 17, 16, 23, 22, 21, 28, 27, 26, 30, 29, 25, 20, with OUTPUT last. Those numbers are old designators: do not use them in code. The key-to-index map by position (SIDE1, SIDE2, SIDE3, SOFT5..SOFT1, 9..1, DEL, 0, `.`, ENTER right/middle/left, OUTPUT) is only my PnP-derived reading (bringup/research/B-front-panel.md:168-171): verify by lighting each index in turn.
- Brightness cap about 0.5 A for the chain; 25 LEDs full white is above the 0.3 A bench limit in stage 1.

### 3.7 Backlight

- PB6 TIM4_CH1, 25 kHz, 330 R to the Q5 gate, 100 k gate to GND: off at reset, high = on. LEDA from `+5V` via 15 R 1206, LEDK via the FET. About 120 mA and about 0.2 W in a 0.25 W 1206: tight, not an alarm at partial duty (bringup/research/B-front-panel.md:164).
- The V203 owns the backlight. The H417 sends only a percent over the link. See stale items in 6.3.

### 3.8 Knob ring

Dropped by the owner 2026-11-20 (12-LED halo around the encoder). Nothing in firmware. Knob hole stays; encoder is a plain EC11 with push in the matrix (front-panel/18-knob-ring/README.md:1-5; DECISIONS.md:353). The Kelvin sense and trigger connectors are on the main board front plate, not on the panel (front-panel/17-sense-trigger-connectors is research only).

---------------------------------------------------------------------------------------------------------------------

## 4. Owner rules that bind this firmware

Applies to `PowerAnalyzer/firmware/front-panel-v203` (same layout as main-h417; README there says milestones P1 and P2).

| Rule | Text | Source |
|---|---|---|
| MAIN RULE | Zero blocking code (no busy-wait, no `delay()`, no spin, no flag polling in a loop), zero bit-banging (every bus and waveform uses its peripheral, a GPIO is only a level), hardware registers and DMA wherever possible, highest quality, no stopgap drivers. Enforced by `tools/fw_rules.py` (build) and `SMU/tools/fw_rules_hook.py` (after each edit); a waiver needs `fw-rules: allow(<rule>) <reason>` plus the owner's OK | PA/AGENTS.md:6-24; memory no-bit-banging |
| Data used when it lands | No check interval on data in RAM; the DMA completion or peripheral event acts on it. A slower rate needs a physical reason written beside it. The checker flags any loop inside a timer interrupt (`tick`) | PA/AGENTS.md:13-15; fw_rules.py (TICK rule); memory data-used-when-it-lands |
| Nothing run every pass is flash-cold | `PA_COLD` is for rarely run code only (H417 rule; keep the idea) | PA/AGENTS.md:16-18 |
| Say what is not verified | Mark `[V]` verified, `[I]` inferred, `[HW]` needs the board | PA/AGENTS.md:111-113 |
| Constants | Every number in a config header (`include/board_config.h` pattern) | PA/AGENTS.md:46-47 |
| Memory map | Read/keep a MEMORY_MAP; buffers over 16 KB need a reason; images hold code and safety data only; no printf family; no 64-bit division where 32 fits | PA/AGENTS.md:26-48; memory h417-flash-budget, h417-memory-map-rule |
| No warnings | `-Wall -Wextra` stays | PA/AGENTS.md:109 |
| Never flash without the owner's OK | Build only unless told. Flash only the current build by one script; `SMU/tools/flash_guard.py` refuses `pio -t upload`, `openocd program`, `wlink`/WCH-LinkUtility flashing, and passes any command containing `flash_run.sh build|debug|build100|prev|known-good` | PA/AGENTS.md:56; memory smu-poweranalyzer-repo-firmware, flash-current-build-only; flash_guard.py:19-31 |
| Do not power from the LinkE | Never feed the panel from the WCH-LinkE 3.3 V pin | E/KEY-MATRIX-AND-V203-PINS-SPEC.md:79-80 |
| Never ROM-bootload while on | BOOT0 never pressed or forced while the instrument runs (PA3 drops, power drops) | E/POWER-KEY-LED-CONTROLLER-SPEC.md:341-345; bringup chapter 4 caution |
| Tests short | 5 minutes at most, 10 only if really needed; longer wait for the wrap-up | memory bench-tests-short |
| Bench setup first | Tell the owner exactly what to connect and wait for "go" before any bench test | memory bench-setup-before-every-test |
| No blind waits | After every flash or reset confirm the image started within about 15 s from live serial; hook refuses end-only serial captures over 30 s | memory no-blind-waits-on-board |
| Stream data live | Scripts: `python -u`, flush per line, never pipe into tail/head/sort; read the file early and report the first readings | CLAUDE.md (global); memory bench-scripts-stream-output |
| Rewrite no stale notes | Result goes into the master record the same turn: `PA/docs/bringup/RESULTS.md`, a `*-run-log.md`, `SMU/WORKLOG.md`; update every note on that topic | PA/AGENTS.md:126-140 |
| Past work first | Read RESULTS.md and the topic run log before a test or fix | PA/AGENTS.md:119-124 |
| Never log a miss as by design | Anything outside an owner limit is FAIL | memory never-log-a-miss-as-by-design |
| Complete fix only | No open items inside a "done" claim | memory complete-fix-only |
| Concise text | Any text a user reads (debug strings shown to the owner, error text, UI) short, concise, direct (concise-text skill) | global CLAUDE.md |
| No emojis | Anywhere | global CLAUDE.md |
| Headless | No console windows from any command or child process (`CREATE_NO_WINDOW`, hidden) | global CLAUDE.md; memory headless-no-popups |
| CPU-heavy work in Rust | Python is for light glue only (frame generator, serial logger) | global CLAUDE.md |
| Estimates | Claude Code time only | global CLAUDE.md |
| Cite nets, not designators | Designators renumber | PA/AGENTS.md:108 |
| Reports | Report as an artifact link and a self-contained HTML in `SMU/reports/` | memory reports-as-artifacts |
| Never rename the repo | Its URL is a QR code on the boards | PA/AGENTS.md:114 |
| Past-work hook and guards | `past_work_hook.py` blocks the first bench action until a run log was read; `hw_run_guard.py` refuses end-only captures and long tests | memory past-work-first |

Consequences for the V203 design [I]:
- The matrix needs a settle time of about 5 us after a row goes low (E/KEY-MATRIX-AND-V203-PINS-SPEC.md:73). A busy-wait is not allowed: use one timer tick per row (row n driven on tick k, read on tick k+1), no `for` loop over rows in the interrupt.
- Debounce over 22 keys is a loop: put it in the main `task()` pass, not in the timer interrupt (the checker would flag the `tick` rule), or state the physical reason and ask for a waiver.
- UART TX and RX, both LED strings, ADC, and the encoder are all DMA or hardware. Fan tach edge handling in an EXTI interrupt is an event, not polling.
- `fw_rules_hook.py` only checks projects that have their own `tools/fw_rules.py`; `front-panel-v203/tools/` does not exist yet, so the checker must be copied there or the project is unchecked. The `flash_guard.py` text match on `flash_run.sh` means a V203 flash script should keep that name and the same current-build-only behaviour.

---------------------------------------------------------------------------------------------------------------------

## 5. Test with only power on the panel, and what needs the main board

### 5.1 Setup (bringup Stage 1, `PA/docs/bringup/PowerAnalyzer-SMU-Master-and-Bringup.md:181-200`, `SMU/BRINGUP-PLAN.md:62-100`)

Supply + to the panel tab `IN PWR`, supply - to panel `GND` (debug header pin 2 or any CN1 ground pin). Nothing on CN1, the FFC or the tab `OUT_PWR`. Start at 8 V with a 50 mA limit, then 15 V, then 24 V. WCH-LinkE on the debug header (SWDIO, SWCLK, GND, RST; not +3.3V). Raise the limit to 0.3 A only for the LED and fan steps.
Before power (hand work): tabs, encoder, fan and NTC headers, debug header fitted; 10 k NTC not the 100K shown; DMM resistance rail to GND high; optional fan rework (bringup chapter 5 steps 0.1-0.6).

### 5.2 Testable with power only

| What | How | Expect | Source |
|---|---|---|---|
| Rails | LED1 and LED2, DMM on `+5V`, `+3.3V` | 4.90-5.10 V, 3.25-3.35 V; under 20 mA at 8 V, under 10 mA at 24 V (blank MCU maybe more) | bringup steps 1.1-1.3, 1.7 |
| Switch off by default | DMM on `OUT_PWR` | 0 V with blank firmware | step 1.4 |
| Input sense | DMM on `IN_PSU_V`; firmware prints `IN_PSU_V` | 0.0909 x input (2.18 V at 24 V) | step 1.5, 1.8 |
| Programming, chip ID | WCH-LinkE over SWD (owner OK needed to flash) | chip ID read | step 1.8 |
| HSE | scope on `XO` (x10) | 25.000 MHz | step 1.9 |
| Debug UART | PA5 at 115200 (USB-serial on header pin 5, or SDI printf) | hello once a second with both sense values | step 1.8 |
| POWER key and switch | press the key pad | PA3 3.3 V, `OUT_PWR` rises to the input (no load), `OUT_PSU_V` reads it | step 1.10 |
| POWER LED colours | vary input voltage (5 V yellow, 24 V blue, odd value red) | per table in 3 | E/POWER-KEY-LED-CONTROLLER-SPEC.md:98-118 |
| Key LEDs | PA8 chain at low brightness, then identify index to key | LEDs light, a few mA each; order confirmed | step 1.11 |
| Keys and encoder | short pad pairs with tweezers (mats not cast), turn and push the encoder | each key and detent on the debug UART | step 1.12 |
| Buzzer | PA2 2.7 kHz | beep | step 1.13 |
| Backlight PWM | scope on the PB6 gate or `LCD_LEDK`; with the display module on its FPC the string lights without the H417 (LED string independent of the ILI9488) [I] | 25 kHz PWM, brightness follows duty | F10 |
| Fan and tach | fan on the header, PB7 at 0, 19, 25, 50, 100 %, 200 ms kick | runs from about 20 %, tach rpm read; U6 pin 8 ripple over 50 mV pp at low speed | step 1.14 |
| NTC | 10 k NTC on its header | about 25 C at room | step 1.15 |
| RTC | CR2032 in, power cycle | time holds | step 1.16 |
| IWDG, reset-cause logic, BKP restore | force a watchdog reset with the switch closed | `OUT_PWR` stays up (gate bridging) | F1, rule 5 |
| Link protocol | no H417 needed: a 3.3 V USB-serial adapter at 1 Mbaud on CN1 pin 4 (`RX_FROM_BOARD`) and pin 5 (`TX_TO_BOARD_BUF`), common ground, plays the H417 and sends the frames in 2 (a loopback jumper pin 5 to pin 4 gives the V203 its own frames) [I]; the example HELLO bytes are in PANEL_LINK.md:87 | HELLO answered, keys/encoder frames appear, LED/BACKLIGHT/RTC frames apply | [I] |
| Power-up behaviour of TX | scope CN1.5 | stays low until the first HELLO | E/POWER-KEY-LED-CONTROLLER-SPEC.md:33-34 |

### 5.3 Needs the main board (or the H417)

- Real H417 HELLO/STATE/PING flow and the 3 s link watchdog in both directions (H417 PanelLink code has run only in PA2-PA3 loopback, `panel loop`).
- "Going down" and its acknowledge (3 s time-out) and the forced-off path with a live instrument (bringup step 7.4-7.5).
- USB-PD negotiation result (21 V arrives or not), pulsing yellow after a failed contract, green only after the H417 reports good with `OUT_PWR` present.
- Everything on the display: FSMC drive, ILI9488 init, TE, byte order, FFC contact side (the V203 does not drive any of it; backlight dimming from the UI).
- RTC sync from the H417/PC (steps 7.3, 7.8) and key events reaching the UI.
- `INT_CH` into the H417 (unused in v1).
- Main-board load on `OUT_PWR` and the 24 V PD input (inrush through the switch, TVS behaviour).

---------------------------------------------------------------------------------------------------------------------

## 6. Conflicts and open questions

### 6.1 Documents that disagree (winner marked)

| # | Topic | A | B | Winner |
|---|---|---|---|---|
| C1 | Backlight owner | "Backlight control stays with the H417": FRONT-PANEL-HANDOVER.md:41, DECISIONS.md:539, memory smu-front-panel-mcu-v203 | V203 PB6 `PWM_BACKLIGHT` -> 2N7002K on `LCD_LEDK`: CURRENT-SPEC.md:1014 and :1036, netlist [N], TEST-PLAN F26 row (line 466), WORKLOG row "Backlight owner" | B. A is stale |
| C2 | Baud | "3-4.5 Mbps is comfortable", 8 MHz crystal: E/ELECTRICAL-NOTES.md:14-16, E/KEY-MATRIX-AND-V203-PINS-SPEC.md (older text), bringup D2 open question | 1 Mbaud: CURRENT-SPEC.md:1011, PANEL_LINK.md:14, `CFG_PANEL_BAUD` (board_config.h:698) | 1 Mbaud on a 25 MHz HSE (crystal fitted [N]). D2 stays formally open; the code is 1 Mbaud |
| C3 | KEY_ROW1 pin | PB0: E/KEY-MATRIX-AND-V203-PINS-SPEC.md:54 | PA11 (pin 32); PB0 is `NTC`: netlist [N], bringup/research/B-front-panel.md:126 | Netlist |
| C4 | Free pins | PC13, PA11, PA12, PB7, PB9: E/KEY-MATRIX-AND-V203-PINS-SPEC.md:67 | Free: PC13 and PA12 only [N] | Netlist |
| C5 | Net names | `FAN_VSET_PWM`, `NTC_TEMP`: E/FAN-AND-NTC-SPEC.md, CURRENT-SPEC.md:1033 | `FAN_PWM`, `NTC` [N] | Netlist |
| C6 | Coin cell | CR1220, MY-1220-03: CURRENT-SPEC.md:1087, FRONT-PANEL-HANDOVER.md:64 | CR2032 holder, BAT54C OR-ing [N], E/KEY-MATRIX-AND-V203-PINS-SPEC.md:42 | CR2032 |
| C7 | Display supply and CN5.3 | CURRENT-SPEC.md (rev 5.3 text): display on main `+3.3V` via CN5.3 | Rev 5.4: one panel `+3.3V`, `CN5.3` unused and on GND on both boards (DECISIONS.md:43; E/POWER-KEY-LED-CONTROLLER-SPEC.md:19-30) | Rev 5.4 |
| C8 | `CN5.1` | `+5.3V`: older notes | GND on both boards (CURRENT-SPEC.md:1052-1066) | GND |
| C9 | Buck FB | 13.3 k: spec text | 13.7 k fitted and accepted: DECISIONS.md:43 | 13.7 k (not firmware) |
| C10 | Fan tach method | EXTI9 + 64-bit SysTick: E/FAN-AND-NTC-SPEC.md:56, :180 | Timer capture, "better at low rpm": E/FAN-TACH-REWORK.md:41, bringup D4 | Open. PB9 is TIM4_CH4, but TIM4 runs the 25 kHz PWM, so a capture wraps every 40 us [I] |
| C11 | Link RX | RX on interrupts because DMA1 ch5 is taken by SPI2_TX: E/KEY-MATRIX-AND-V203-PINS-SPEC.md:60, :69-71 | Owner rule: DMA for every multi-byte transfer and stream (PA/AGENTS.md:10) | Rule wins; use the spec's own fallback (POWER LED on TIM1_CH3N + DMA1 ch6) so RX gets ch5 [I]. Needs owner OK for the fallback |
| C12 | Sample "going down" | "Panel sends going-down, main acks within 3 s": bringup step 7.4, E/POWER-KEY-LED-CONTROLLER-SPEC.md:331 | Protocol v1 has only POWER kind 1 (panel to H417) and STATE 2 (H417 to panel); the H417 code only ever sends STATE 1 (`s_state` is set once, PanelLink.cpp:51) | Protocol v1 is what exists; handshake is open (Q2) |
| C13 | Awake clock | "72 MHz or less when awake": E/POWER-KEY-LED-CONTROLLER-SPEC.md:155-160 | 72 MHz is not reachable from the 25 MHz HSE with PLL multiplier 3 or more (75 MHz at x3 from HSE, or 50 MHz via HSE/2 x4) [I] | Pick 50 or 75 MHz; owner to confirm which counts as "72 or less" |
| C14 | CN5 pin count | "9-pin": CURRENT-SPEC.md:1052 | 7 signal pins plus two GND shell pads [N] | 7 + 2 |
| C15 | Test build input window | 19.5-25.5 V only: spec | Test builds skip it so stage 7 can start at 15 V: bringup chapter 12 caution | Test builds only |

### 6.2 Open questions (owner or protocol)

| # | Question |
|---|---|
| Q1 | Default backlight at power-up and with no link. Hardware default is off. The H417 sends BACKLIGHT only if it set one. Panel alone: off until a command, or a bring-up default (a lit display with `TFT_RST` low shows white)? |
| Q2 | "Going down" handshake: what exactly is the acknowledge, and who sends it? The H417 never sends STATE 2. Does the V203 treat POWER kind 1 plus a STATE 2 (or nothing for 3 s) as the sequence? The V203 on PD failure drops PWR_HOLD "owner to confirm" (E/POWER-KEY-LED-CONTROLLER-SPEC.md:113). |
| Q3 | No message types exist for fan/NTC faults, fan rpm or case temperature, input/output voltage report, buzzer commands, firmware version or update, or the fan override. The spec promises some of them (E/FAN-AND-NTC-SPEC.md:181-182). Protocol v2? |
| Q4 | Who owns the key-to-LED-index map for the 24-LED chain (the H417 sends indices "in chain order", the key ids are a different numbering)? |
| Q5 | Long-press time (600 ms default), auto-repeat delay and rate, encoder acceleration curve, counts per detent (15 ppr / 30 detents suggests 2 counts per detent in x4 mode [I]) are not specified. |
| Q6 | Buzzer: no patterns defined (key click, error, output on). |
| Q7 | POWER LED on a bad-power condition while on: the H417 decides about shutdown; does the V203 ever force PA3 low on its own other than the long press and PD failure? |
| Q8 | `INT_CH` resistor is 100 R, the spec asks 1-10 k (DECISIONS.md:43, bringup D3). Pin unused in v1. |
| Q9 | Fan AUTO curve owner: V203 runs it locally from its own NTC (spec) but the main board "decides about derating". Who commands manual fan override? |
| Q10 | IAP bootloader: not written; the V203 can only be updated by the WCH-LinkE until it exists. Flash 64 KB / SRAM 20 KB for the C8T6 is quoted from the project notes (bringup/research/B-front-panel.md:11), not read from the datasheet table [U]; the V203 zero-wait flash area is smaller than total flash (datasheet note 1). |
| Q11 | SK6812MINI-EA data byte order and exact bit timing: take from the part datasheet, not from these notes [U]. |
| Q12 | The V203 PLL range and multipliers at 25 MHz HSE were "not fully read" (E/FRONT-PANEL-BOM-AND-SPEC-REVIEW.md:98): check the RM before fixing clocks. |
| Q13 | ESD: no protection on matrix, encoder shaft or `CN5` (audit P1-9). Hardware, not firmware. |
| Q14 | Whether the fan rework values are applied on the delivered boards. |
| Q15 | The H417's ILI9488 `brightness()` call (v3f/Panel.cpp:306) is the controller's own register, not the V203 PWM: keep the two paths distinct in the UI. |

### 6.3 Stale text found (do not follow)

- "Backlight stays with the H417": FRONT-PANEL-HANDOVER.md:41, DECISIONS.md:539, memory note smu-front-panel-mcu-v203 (its text "backlight stays with the H417 ... unchanged").
- KEY-MATRIX pin table KEY_ROW1 on PB0 and the free-pin list (section 6.1 C3, C4).
- `+5V_AON`, `FP_PWR_EN` PA5, HT7550/HT7533, `+3V3_AON`, rev 5 buck enabled by the V203: superseded by rev 5.3/5.4 (E/POWER-KEY-LED-CONTROLLER-SPEC.md:120-215). PA5 is the debug UART TX now.
- "CR1220", "9-pin CN5", "CN5 +5.3V" (section 6.1).
- `netlist-2026-11-15j-live.tel` named in the handover as the current netlist: superseded.
- CURRENT-SPEC.md:1020-1024 still lists the fan as a "proposal not drawn"; the netlist has it drawn and fan/NTC is at v0.9 values on paper (E/FAN-AND-NTC-SPEC.md:23).
- `PowerAnalyzer/docs/TEST-PLAN.md:466` and WORKLOG "Backlight owner" row are right (V203 owns it).

STATUS: DONE
