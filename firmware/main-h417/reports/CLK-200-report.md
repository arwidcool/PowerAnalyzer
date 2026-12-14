# CLK-200: 400/200 MHz clock option (12-15)

Branch `clk-work` in `D:/pio-build/agents/pa-clk`, base a9daef9. Not flashed. RESULTS open item 13.

Marks: [V] verified here (build, host test, binary compare). [I] from the RM / DS, not measured. [HW] needs the board.

## 1. Result

| Item | Result |
|---|---|
| Switch | `PA_HCLK_200`. Owner 12-15: default 1 (400/200) in `main_v3f` / `main_v3f_debug`. Fallback 400/100: env `main_v3f_100` (+ `main_v5f_100`) [V] |
| Default `main_v3f` (before 12-15) | Unchanged at 100 MHz. Binaries byte-identical to a9daef9 except the build time, once 3 deliberate edits are taken out (section 4) [V] |
| Builds | `main_v3f`, `main_v3f_debug`, `main_v3f_200`, `main_v3f_200_debug`: fw_rules clean, Memory PASS both cores, 0 warnings [V] |
| Host tests | PASS, with the new `clock_test` at 100 and at 200 MHz [V] |
| Limits | Every HCLK item derives from `CFG_HCLK_HZ` with a `static_assert`. One exception at 200 MHz: LCD data hold (section 5) |

## 2. How it switches

- The SDK has no 400/200 `SystemInit`. V3F runs the SDK's 400/100 preset, then `busClock()` (`src/v3f/main.cpp`):
  flash `SCK_CFG` 01 -> 10 (HCLK/4), then `FPRE` /4 -> /2. Same order as the S0 soak. Before V5F wakes and before
  any peripheral starts. Skipped if the PLL is not the system clock (HSE down).
- Flash: RM 46.4.1 allows 75 MHz flash clock (00 at HCLK <= 75, 01 at HCLK <= 150). HCLK/4 at 200 MHz = 50 MHz,
  the same flash clock as today's HCLK/2 at 100 MHz [I]. The RM row for 10 also says "HCLK maximum is 150MHz, not
  recommended": 200 MHz is outside the RM table. No flash erase or write runs in the images (EEPROM holds settings).
- `Clock::verify` (boot rung `clock`) now also fails if `SCK_CFG` is not the expected divider.
- Core voltage stays rated (`LDO_VDDK` 011). DS Table 3-2: HCLK max 160 MHz at 011, 200 MHz at 101 (performance,
  TA <= 70 C, good cooling). 400/200 at 011 passed S0: 10 min soak, margin to 500/250, 20 resets [V].

## 3. Every HCLK-dependent item

Values from `clock_test` (`test/host_tests.bat`) [V]. Limits checked by `static_assert` in the file named.

| Item | 100 MHz | 200 MHz | Limit | Source | Where |
|---|---|---|---|---|---|
| HCLK = V3F = bus | 100 | 200 MHz | 160 (011), 200 (101) | DS Table 3-2 | v3f/main.cpp |
| Flash clock | HCLK/2 = 50 | HCLK/4 = 50 MHz | 75 MHz | RM 46.4.1 | v3f/main.cpp |
| SysTick0 CMP (V5F 1 ms) | 99,999 | 199,999 | whole counts | RM 4.6.1.1 | Arduino_h417.cpp |
| TIM7 PSC (V3F 1 ms) | 99 | 199 | 16 bit | RM Fig 3-2 | Tick_v3f.cpp |
| TIM6 PSC (PD GoodCRC) | 99 | 199 | 16 bit | RM Fig 3-2 | UsbPd.cpp |
| USART7 BRR, 921,600 | 109 (-0.45 %) | 217 (+0.006 %) | >= 16, 2 % | RM USART | DbgUart_h417.cpp |
| USART2 BRR, 1 Mbaud | 100 (0 %) | 200 (0 %) | >= 16, 2 % | RM USART | PanelLink.cpp |
| SPI2 SCK, DAC8551 | /8 = 12.5 | /16 = 12.5 MHz | 20 (part 30) | DAC8551 ds | Spi2.cpp |
| SPI2 SCK, TPC51701 setup | 12.5 | 12.5 MHz | 15 (part 55) | S5 notes | Spi2.cpp |
| SPI2 SCK, acquisition | /4 = 25 | /8 = 25 MHz | 25 (part 55) | S5, tDSDO [I] | Acq.cpp |
| TIM9 period, 800 kSPS | 125 | 250 counts | whole counts | | Acq.cpp |
| CNV high | 3 | 6 counts | >= 30 ns | tCNVH [I] | board_config.h |
| DMA latency + quiet budget | 20 + 20 | 40 + 40 counts | >= 200 ns each | [I] | board_config.h |
| Frame fit (CNV + DMA + 16 SCK + quiet) | 107 / 125 | 214 / 250 | <= period | | Acq.cpp |
| TIM11 pump PWM 250 kHz | 400, high 60 | 800, high 120 | 16 bit, exact 15 % | notes | ChargePump.cpp |
| ADCPRE (ADC1 pump, ADC2 PA6) | /2 | /4 | ADCCLK 14-80 MHz | DS Table 3-48, RM 3.4.2 | PumpMon.cpp, RailMon.cpp |
| ADCCLK | 50 | 50 MHz | 14-80 MHz | DS Table 3-48 | PumpMon.cpp |
| I2C4 FREQ | 60 | 60 | 4-60 | RM 21.12.2 | I2c4.cpp |
| I2C4 CCR (SCL) | 84 (396.8 kHz) | 167 (399.2 kHz) | 12 bit, <= 400 kHz | RM 21.12.8 | I2c4.cpp |
| I2C4 TRISE | 31 | 61 | 6 bit (63) | RM 21.12.9 | I2c4.cpp |
| PD BMC TX count (bit rate) | 166 (299.4 k) | 332 (300.3 k) | 9 bit, 270-330 k | RM 24.2.3, PD spec | UsbPd.cpp |
| PD BMC RX count | 249 | 499 | 9 bit (511) | RM 24.2.3 | UsbPd.cpp |
| FMC ADDSET / DATAST | 2 / 2 | 4 / 4 HCLK | tcs, twrl >= 15 ns | ILI9488 17.4.1 | LcdBus_h417.cpp |
| FMC ns per byte | 50 | 45 ns | twc >= 30 ns | ILI9488 17.4.1 | LcdBus_h417.cpp |
| FMC data hold (1 HCLK, fixed) | 10 | **5 ns** | tdht >= 10 ns | RM Fig 40-4, ILI9488 | LcdBus_h417.cpp |
| Full frame on the bus, RGB565 | 15.4 | 13.8 ms | | | |
| TIM10 trigger filter IC4F | 0011 (8 x HCLK) | 0101 (8 x HCLK/2) | >= 80 ns | RM 15.4 | Logic.cpp |
| SDMMC clock | 390.6 kHz / 25 MHz | same | 400 kHz / 25 MHz | RM Fig 3-2 (SYSPLL, not HCLK) | SdCard.cpp |
| USB 3.0 PLL | HSE 25 MHz | same | | RM RCC PLLCFGR2 | not HCLK |
| V5F core, SystemCoreClock | 400 | 400 MHz | 400 (011) | DS Table 3-2 | unchanged |

No busy-wait cycle counts in the main images. `test_*` envs are not touched.

## 4. What changed

| File | Change |
|---|---|
| `include/board_config.h` | `PA_HCLK_200`, `CFG_FPRE_DIV`, `CFG_FLASH_DIV`, `CFG_HCLK_HZ` derived. ADCPRE, LCD ADDSET/DATAST, acq counts, trigger filter now derived from HCLK and ns. Limit constants |
| `src/v3f/main.cpp` | `busClock()`: flash /4 then FPRE /2 under `PA_HCLK_200`. Clock asserts |
| `src/board/Clock.cpp` | Rung also checks flash `SCK_CFG` (deliberate, both builds) |
| `src/board/PumpMon.cpp`, `RailMon.cpp` | ADCPRE from `CFG_PUMP_ADCPRE_BITS` (0 at 100 MHz, same register value). One fault text shorter (deliberate) |
| `src/board/Logic.cpp` | `framesToUs()`: same result, no overflow for edges over 21 s apart (deliberate). Filter assert |
| `Acq.cpp`, `Spi2.cpp`, `I2c4.cpp`, `ChargePump.cpp`, `UsbPd.cpp`, `DbgUart_h417.cpp`, `PanelLink.cpp`, `SdCard.cpp`, `LcdBus_h417.cpp` | `static_assert` on each limit |
| `platformio.ini` | `main_v3f_200`, `main_v3f_200_debug`, `main_v5f_200` |
| `tools/size_budget.py` | Whole-chip report uses the env pair being built (it read `main_v3f` / `main_v5f` always, so `main_v3f_debug` reported the wrong ELF) |
| `tools/flash_run.sh` | 12-15: `build` (400/200), `debug` (400/200 + test screens), `build100` (fallback) |
| `test/clock_test.cpp`, `test/host_tests.bat` | Table above, both clocks |
| `DATA/MEMORY_MAP.md` | Flash wait-state note for the option |

Default proof [V]: a copy of this branch with the 3 deliberate edits taken out builds to the same V3F and V5F
binaries as a9daef9, byte for byte, except the build date and time string.

## 5. Risks

1. **LCD data hold 5 ns at 200 MHz.** The FMC holds data 1 HCLK after WRX rises, with no register for it. ILI9488
   tdht is 10 ns. The build allows it only with `PA_HCLK_200`, as a bench gate. `lcd screen bars` and `anim` must
   show clean pixels. If not, 400/200 cannot drive this panel as built.
2. **HCLK 200 MHz is past the DS rating at rated core voltage** (160 MHz; 200 needs `LDO_VDDK` 101, TA <= 70 C).
   S0 proved 400/200 at rated voltage on this board for 10 min, not hot or cold. The 2 h hot/cold soak is still open.
3. **Flash read at HCLK/4 with HCLK 200** is outside the RM table. Flash clock is 50 MHz as today. V5F cold code
   (`.flashcode`) runs from flash through the I-cache: boot and console exercise it.
4. **I2C FREQ** is capped at 60 while the clock is 100 or 200 MHz, the same as today. TRISE 61 is near its 63 limit.
5. **USB 3.0 and USB-PD at 200 MHz bus** are untested. PD bit rate is exact (300.3 k).
6. **Power** [I]: DS Table 3-6-3 gives 116 mA at 400/100 (both cores, all peripherals) and 126 mA at 288/144. By
   Table 3-6-2 the V3F side adds about 0.37 mA per MHz, so 400/200 is about 150 mA, roughly +35 mA, +0.12 W at 3.3 V.

## 6. Bench steps (owner: tell before connecting; output off, `vout 0` + `k1 0`)

1. `bash tools/flash_run.sh debug` (was `build200` before 12-15). First serial lines within 15 s: boot table, `clock` rung reads
   `HSE 25 MHz  SYS 400  V5F 400  HCLK 200 MHz`, BOOT PASS.
   Locked up or no output: `bash tools/h417_rescue.sh` (18 s), then `bash tools/flash_run.sh build`.
2. `ver`: hash of this branch. `boot`: every rung OK. `cores`: V5F 400 MHz, V3F 200 MHz, display beating.
3. Console speed: `help` prints clean at 921,600.
4. `spi`: transfers rising, errors 0. `vset` / `vout 5` on the Keithley, then `vout 0`.
5. `acq` on, `acq`: 800,000 SPS, SCK 25 MHz, lag and overrun 0. Then off.
6. `ads` and `sense`: ADS1115 reads, no I2C errors in `i2c`. `eeprom` reads.
7. `pump` and `rails`: ADC readings as at 100 MHz.
8. `pd`: with USB-C PD source, 21 V contract or refusal as at 100 MHz. `trig`: filter, edges.
9. `lcd te` >= 30 Hz. `lcd screen bars`: right colours, no noise (risk 1). `lcd screen anim`: MAX under 25 ms
   (model 15-20 ms), OVER 0, no tear. `lcd screen fill` the same.
10. `usb`: link up at SuperSpeed, stream runs.
11. Release image: `bash tools/flash_run.sh build` (400/200). If 200 MHz fails a step: `bash tools/flash_run.sh build100`. Record every step in RESULTS.md (item 13).

STATUS: DONE
