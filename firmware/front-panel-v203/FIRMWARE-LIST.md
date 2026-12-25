# Front panel (CH32V203C8T6) firmware list

2026-12-19. Built from research A (docs), B (netlist pin map), C (H417 link code, toolchain) in `research/`.
Netlist: `netlists/live/Netlist_FrontPanel_V1.0_2026-11-26b.tel` (EasyEDA was not open; re-export before the pin header is frozen).
Pins checked by hand against the raw netlist: `LED_PWR` PB15, `LED_MCU` PA8, `PWR_HOLD` PA3, `PWR_KEY` PA0, `TX_TO_BOARD` PA9,
`RX_FROM_BOARD` PA10, `PWM_BACKLIGHT` PB6, `FAN_TACH` PB9, `KEY_ROW1` PA11, `NTC` PB0, `DEBUG_TX` PA5.
Nothing here has run on hardware. Marks: [N] netlist, [D] docs, [H417] H417 code, [I] inferred.

## What the panel does alone (power only, no main board)

| Alive with power only | Needs the main board |
|---|---|
| V203, clocks, SWD, debug UART on H3 | Real H417 HELLO / STATE / PING |
| 24 key LEDs + POWER LED | Display picture (FSMC, ILI9488, TE; panel `TFT_RST` held low) |
| Keys, encoder, POWER key, buzzer | USB-PD result, "going down" handshake |
| Backlight PWM (lights if the display module is on FPC1) | RTC set from the PC |
| Fan + tach (fan on H1), NTC (on H2) | Load on `OUT_PWR` |
| RTC + VBAT, both sense dividers, `PWR_HOLD` switch | |
| Link protocol, with a 3.3 V USB-serial at 1 Mbaud playing the H417 on CN1.4 / CN1.5 [I] | |

## Bench setup for the first power-up [N]

- Supply + to the `IN PWR` tab, - to panel GND (H3.2). Nothing on `OUT_PWR`, CN1 or the FFC.
- 12 V, 50 mA limit first; 0.3 A only for the LED and fan steps. No reverse-polarity protection on `IN PWR`.
- WCH-LinkE on H3: SWDIO (1), GND (2), SWCLK (3), RST (6). Never H3.4 (that is the panel's own 3.3 V).
- Debug UART: LinkE RX to H3.5 (`DEBUG_TX`), LinkE TX to H3.7 (`DEBUG_RX`), 115200.
- Before power: `LCD_IM0/1/2` links fitted as IM2 IM1 IM0 = 0 1 1 only (both links of a pair short 3.3 V), 10 k NTC (silk says 100K).

## Peripheral map [N + I]

| Job | Pin | Peripheral | DMA |
|---|---|---|---|
| Key LED chain (24 x SK6812) | PA8 | TIM1_CH1 PWM 800 kHz, only for a frame (about 0.8 ms); TIM1 scans keys the rest of the time | ch2 (borrowed from the key scan for the frame) |
| POWER LED (1 x SK6812) | PB15 | TIM1_CH3N, same TIM1, same frame | ch6 |
| Link to H417, 1 Mbaud 8N1 | PA9 TX / PA10 RX | USART1 | TX ch4, RX ch5 circular + IDLE (half, full and idle interrupts parse) |
| Sense: `IN_PSU_V`, `OUT_PSU_V`, `NTC`, VREFINT | PA1, PA4, PB0 | ADC1 injected group (4 data registers), timer trigger, 239.5 cycles | none: ch1 is the debug TX |
| Backlight 25 kHz | PB6 | TIM4_CH1 | none |
| Fan 25 kHz | PB7 | TIM4_CH2 | none |
| Fan tach | PB9 | EXTI9 + SysTick 64-bit stamp | none (no request) |
| Encoder (A/B swapped) | PA6 / PA7 | TIM3 encoder mode, input filter | none |
| Buzzer, 2.7 kHz resonance, any note | PA2 | TIM2_CH3 PWM, TIM2 alone (owner 12-20), PSC 7 = 12.5 MHz | ch7 TIM2_CH4: burst ATRLR..CH3CVR every period (pitch + duty), refilled on half/complete |
| Key matrix 5 x 5 | rows PA11 PB1 PB3 PB4 PB8 (open drain), cols PB10-PB14 (pull-up) | TIM1 2.7 kHz steps between LED frames; ROW1 (PA11) held low (owner 12-20) | ch2 TIM1_CH1 rows to GPIOB BSHR, ch3 TIM1_CH2 GPIOB INDR to RAM |
| POWER key / hold | PA0 in / PA3 out | EXTI0, both edges: the interrupt stamps the edge, the level is read 10 ms after the last one / GPIO level | none |
| Debug UART 115200 | PA5 TX / PB5 RX | USART4 partial remap | TX ch1, RX ch8 |
| RTC | PC14 / PC15 LSE, VBAT | RTC + BKP | |
| Unused | PC13, PA12 | input pull-down | |

DMA1 (8 channels, fixed request map, RM Table 11-5): ch1 debug TX, ch2 key rows (LED data during a frame), ch3 key columns, ch4 link TX, ch5 link RX, ch6 POWER LED, ch7 buzzer, ch8 debug RX. A third key-scan transfer (ROW1 on GPIOA) has no channel: ROW1 is held low.

LED module (item 9): a frame stops the scan DMA, switches TIM1 to 800 kHz and ch2 to CCR1, and in its complete interrupt puts TIM1 and ch2 back and restarts the scan at step 0 (DMA counters reloaded). The scan loses about 0.8 ms per frame. Before each restart ch2 and ch3 run one transfer into a dummy word with the timer stopped, so a stale CC1 or CC2 request cannot shift the rows (12-22); every scan is checked and `keys` counts stale requests and scans out of step.

Crystal lost while running (12-22): hardware falls back to HSI 8 MHz, `Clock::task()` then runs HSI x12 = 96 MHz and every module takes new dividers (`retune()`); fault `hse_lost` stays up. No PLL lock: 8 MHz, link off.

Never enable: TIM1 BKE / CH1N / CH2N (land on matrix pins), TIM1 CH4 as a pin output (CC4E is on, 12-20: the ADC trigger needs it; PA11 stays a GPIO output, so the timer never drives it), TIM4 CH3 (PB8 row), USART4 CK/CTS/RTS (PA6/PA7/PA15), USART1 CTS/RTS, USB.

## The firmware list, in bring-up order

Each item: module, what it does, how it is proven with the panel alone.

| # | Module | Does | Proof on the bench |
|---|---|---|---|
| 0 | Project | `platformio.ini` (`ch32v`, `genericCH32V203C8T6`, build_dir `D:/pio-build/PowerAnalyzer-front-panel-v203`), H417 layout, `fw_rules.py` copied in, `size_budget.py` for 64 KB / 20 KB, `MEMORY_MAP.md`, `flash_run.sh` (build, image-age check, OpenOCD `wch-riscv.cfg`, live serial) | Clean build, fw_rules clean, size report |
| 1 | `Clock` | HSE 25 MHz, PLL x4 = 100 MHz (12-20: ADC clock at most 14 MHz, 1 Mbaud exact), own code (SDK assumes 8 MHz), ready flags checked per pass, no spin | Debug UART at exact 115200; 25.000 MHz on `XO` |
| 2 | `Pins` + `Boot` | Safe states first: `PWR_HOLD` low on power-on reset, PA9 GPIO low, PA15 high-Z, LED data low, rows released; reset cause from RCC flags; restore `PWR_HOLD` from BKP after IWDG/software reset | `OUT_PWR` 0 V at power-up; CN1.5 low |
| 3 | `DbgUart` + `Console` | USART4 remap, TX ring, RX DMA; hello line once a second; console commands per module | Hello within 15 s of reset |
| 4 | `Sense` | ADC1 scan + DMA, VREFINT correction, input windows 19.5-25.5 V and 4.5-5.5 V | `IN_PSU_V` = 0.0909 x input vs DMM |
| 5 | `PowerKey` | PA0 debounce, short press on (window checked, skipped in test builds), long press 4 s off, state in BKP | PA3 high, `OUT_PSU_V` follows input |
| 6 | `PowerLed` | POWER LED colour from input state: see the POWER LED colour table below | Colours across 5 / 12 / 24 V |
| 7 | `Matrix` | TIM1 + DMA scan (rows ch2, columns ch3, ROW1 held low), debounce 9 ms in the DMA interrupt, long press 600 ms, auto-repeat, 3+ key phantom reject, key ids per `PANEL_LINK.md` | Each key pad shorted shows its id on debug |
| 8 | `Encoder` | TIM3 encoder, direction set in firmware, acceleration, detents at most every 5 ms | Turn and push print signed detents |
| 9 | `KeyLeds` | 24 SK6812 via TIM1 + DMA, modes off/steady/blink 1 Hz/4 Hz/pulse, 8 colours, chain current cap 0.5 A, dark in standby | Light index 0..23 in turn, write down key per index |
| 10 | `Buzzer` | TIM2_CH3 PWM, DMA burst per period: tones, glides, fades; startup jingle (owner picking: 5 or 6) | Beep |
| 11 | `Backlight` | TIM4_CH1 25 kHz, percent to duty, off at reset | Scope PB6 / `LCD_LEDK`; display backlight dims |
| 12 | `Fan` (**later, owner 12-19**) | TIM4_CH2 PWM, 200 ms kick from stop, lowest duty about 20 %, tach EXTI9 median of 4, 500 ms stall time-out; AUTO starts at 35 C, stops at 32 C | rpm at 25 / 50 / 100 % |
| 13 | `Ntc` (**later, owner 12-19**) | B-equation 10 k B3950, median of 5, open/short fault, AUTO curve 35-60 C | About room temperature |
| 14 | `Rtc` | LSE RTC, valid flag in BKP, no backup-domain reset that wipes the power state | Time holds over a power cycle with the cell in |
| 15 | `Link` + `Crc16` | USART1 1 Mbaud, frame `A5 len type payload crc16`, CCITT 0x1021 init FFFF, low byte first; answer every H417 HELLO (even when up), PONG, LED, BACKLIGHT, RTC_SET/GET, STATE; TX low until the first good H417 frame, then its own HELLO (12-22); 3 s watchdog dims LEDs | USB-serial script sends the H417 frames; spec examples `A5 03 01 01 00 1D 1B` and `A5 05 81 01 01 00 01 35 94` as test vectors |
| 16 | `Iwdg` | Watchdog fed once per verified pass | Forced reset keeps `PWR_HOLD` state |
| 17 | `Settings` | **Dropped (owner 12-20):** settings live in the H417 EEPROM; the H417 sends them over the link at boot | |
| 18 | Update loader (`src/loader`) | Own loader at flash 0, run from RAM: restores `PWR_HOLD` first, checks the record and the firmware CRC32 (CRC unit by DMA), starts it at 0x2000. Update mode on request (console `update`, link frame UPDATE 0x08) or with no valid firmware: same frames on the console UART4 115200 and the link USART1 1 Mbaud (`include/boot_map.h`), 256 B fast pages read back, record written last. PC side `tools/panel_update.py` | 12-20 on the board: update A to B and back over the console 8.0 s, cut update + reset stays in the loader, wrong CRC refused, link UPDATE frame, 30 s idle exit |

Host tests (`test/host_tests.bat`, 12-22): key scan on a model of the matrix wiring, POWER key bounce, update loader on a simulated flash. Not covered: CRC16, frame parser, LED bit encoder.

Crash record (12-22): `src/board/Retain.cpp` keeps boot count, fault log, boot table and the last trap over every reset but power-on; console `retain`, printed at boot after a crash.

## H417 side gaps (main-board session, not this one) [H417]

- Key events reach `g_mailbox.keys` but nothing reads them.
- STATE 2 (going down) and 3 (fault) never sent; no shutdown acknowledge.
- No messages yet for fan, NTC, fault, input voltage, buzzer, firmware version.

## Decisions needed from the owner

| # | Question | Proposed |
|---|---|---|
| D1 | POWER LED on TIM1_CH3N + DMA ch6 (spec's own fallback) so link RX gets DMA ch5 | Yes: the spec's SPI2 plan forces link RX onto interrupts, against the DMA rule |
| D2 | Awake clock: spec says 125 MHz, power spec says 72 MHz or less (LDO heat). 25 MHz HSE gives 50, 75, 100 or 125, never 72 | 100 MHz awake since 12-20 (ADC /8 = 12.5 MHz, USART1 BRR 100); standby sleeps between interrupts since 12-23 (FP.51), clock stays 100 MHz |
| D3 | V203 flash script needs `flash_guard.py` to know the V203 folder | Extend the guard to the V203 `flash_run.sh build` only |
| D4 | Backlight with no link | Off until a BACKLIGHT frame; console command for bench |
| D5 | Key to LED index map: firmware table on the V203, or the H417 sends per key id | V203 table, filled from the item 9 bench walk |
| D6 | Long press, repeat rate, encoder acceleration, buzzer patterns not specified | 600 ms, 400 ms then 50 ms, 3-step acceleration, click on key |
| D7 | Fan tach rework (v0.9 / v0.10 values) on the real board? | Owner to say; firmware threshold follows |
| D8 | Protocol v2 for fan / NTC / voltage / version messages | Add after the panel runs alone |

## Not verified

- No fresh EasyEDA netlist (11-26b used).
- CH32V203 PLL multipliers at 25 MHz HSE not read from the RM yet (item 1 checks first).
- OpenOCD `wch-riscv.cfg` never attached to a V203 on this PC.
- SK6812MINI-EA bit timing and byte order from its datasheet, not these notes.
- Whether the WCH startup for the V203 runs C++ constructors.

## POWER LED colours (`src/board/Power.cpp` `led()`, owner 12-21)

| State | Colour | How |
|---|---|---|
| No input | off | dark |
| Input bad (outside 19.5-25.5 V and 4.5-5.5 V) | red | steady |
| USB 5 V only | amber | steady |
| On, still 5 V after the PD timeout (PD failed) | amber | pulse, 2 s |
| Standby (off), input good | green | slow pulse, 4 s (owner 12-21: ready to press) |
| On, waiting for the H417 | blue | pulse, 2 s |
| On, H417 good | green | steady |

Key LEDs are dark until the H417 is good. Standby sleeps between interrupts since 12-23 (FP.51) at the 100 MHz clock (D2).

