# V5F main core, fonts on SD, flash budget

Branch `v5f-main`, 2026-12-14. Build only: no flash, no board, no programmer.
`[V]` verified by build or host test, `[HW]` needs the board.

## What moved where

| Before | After | Core |
|---|---|---|
| `src/v3f/main.cpp` (ladder, app, console) | `src/v5f/main.cpp` | V5F |
| `src/v3f/Ladder.cpp`, `App.*`, `board_faults.cpp` | `src/v5f/` | V5F |
| `src/board/*` (every rung module) | unchanged path, now built into the V5F image only | V5F |
| `src/system/*` (Debug, Console, Fault, Hal, DMA, debug UART, tick) | V5F image only. Tick is SysTick0 at HCLK | V5F |
| `src/board/Display.*` | `src/v3f/Panel.*`: live home screen from the mailbox, requests, fault colour | V3F |
| `src/board/LcdBus_h417.*` | `src/v3f/`: FMC + DMA1 channel 7, TE count read from the mailbox | V3F |
| new | `src/v3f/main.cpp`: SystemInit, VIO18, TIM7 tick, panel and SD pins, wake, display loop | V3F |
| new | `src/v3f/SdCard.*`, `Fat32.*`, `SdFonts.*`: SD font load | V3F |
| new | `src/v5f/DisplayLink.*`: V5F side of the mailbox, `lcd`, `shot`, `fonts` commands | V5F |
| GPIO helpers in `system/Arduino_h417.cpp` | `src/shared/Gpio_h417.cpp` (both images) | both |
| `src/display/Fonts.cpp` (48 KB tables) | deleted. `sdcard/FONTS.BIN` on the SD card | SD |
| `TestScreens` home mockup | `src/display/Home.*` draws a `View`; bring-up screens behind `PA_TEST_SCREENS` | V3F |

V5F owns: the boot ladder (rung order kept, Cores rung renamed `v3f`), protection, OVP, setpoints, source enable,
range switching, ADC, DAC, charge pump, pump monitor, faults, console (UART7), Retain, SelfTest. `[V]`

IRQs. V5F enables SysTick0, DMA channels, I2C4 EV/ER, EXTI7_0 (range comparators) and EXTI15_8 (RDY_AD and TE).
V3F enables only TIM7, DMA1_Channel7 and SDMMC, all before the wake. `[V]` by source check.

Clock constants (RM 3.3.1 Figure 3-2: SYSCLK 400 MHz to V5F through HPRE, HCLK = SYSCLK / 4 = 100 MHz for V3F,
buses, DMA and all peripherals). `include/board_config.h` now has `CFG_SYSCLK_HZ`, `CFG_V5F_HZ`, `CFG_HCLK_HZ`,
`CFG_V3F_HZ`, `CFG_SDMMC_SRC_HZ`, each with the citation. Re-derived from `CFG_HCLK_HZ`: I2C4 timing, SPI2 baud
prescaler (`Spi2::brFor`, `sckHz`), charge pump SPI, FMC timing, debug UART BRR (HCLK / baud, 868 at 115200, the
same value the SDK writes), SDMMC dividers (SYSPLL 400 MHz: init /16 x /64 = 390.6 kHz, run /16 = 25 MHz). The
`clock` rung fails if SYSCLK, `SystemCoreClock` (400 MHz on V5F) or HCLK is wrong. `[V]` build, `[HW]` values.

## Cross-core interface

`include/shared_mailbox.hpp`, 256 B at 0x2017FF00, NOLOAD in both linker scripts. Full rules in
`firmware/main-h417/DATA/DUAL_CORE.md` section 0.

- One writer per field. V3F writes `magic` before the wake; V5F writes `v5f_ready`, `te`, `live`, `req`;
  V3F writes `disp`.
- `live`: seqlock. V5F publishes every 50 ms (`CFG_LIVE_PERIOD_MS`): OUT+ mV, output mA, setpoint, limit,
  24 V input, faults, range. V3F copies once per 100 ms frame and drops a torn copy. No retry loop.
- `req` / `ack`: V5F posts screen, init, backlight and hold requests; V3F answers on its next tick. V5F times out
  after 500 ms.
- `disp`: beat (every V3F tick), font status, SD state and errors, panel state, frame buffer address for `shot`,
  screen list.
- TE: EXTI15_8 is one line for TE (PD8) and RDY_AD (PA9). V5F owns it and counts line 8 into `g_mailbox.te`.
- No waits on shared SRAM: V3F reads once per 1 ms tick then `__WFI()`; V5F touches the mailbox at most every
  10 ms. `fence rw, rw` orders the stores (no D-cache on V5F, RM 4.2.3.9).
- Shared read-modify-write registers (RCC, GPIO CFGxR, AFIO, EXTI): V3F does all its writes before the wake. After
  it, V3F writes only FMC, SDMMC, TIM7, DMA1 channel 7 and atomic BSHR/BCR/W1C registers.
- Faults: `FAULT_V3F_LOST` (37) when the beat stops 500 ms, `FAULT_FONTS` (38) when the font load fails, both Warn.
  Output and protection never depend on V3F after the wake.
- RETAIN (0x2017FD00, 512 B) is `.noinit` in the V5F script and reserved in the V3F script.

## SD and font design

**Pins.** SD_CLK PC12, SD_CMD PD2, SD_D0-D3 PC8-PC11 are the SDMMC default map (RM 9.2.11.5 Table 9-32,
SDMMC_RM = 00). The brief said SDIO: the peripheral on these pins is SDMMC. AF push-pull, remap bits cleared.

**Font pack `FONTS.BIN`** (`tools/gen_lcd_font.py` writes `firmware/main-h417/sdcard/FONTS.BIN`, 46631 B):
header `PAFN`, u16 version 1, u16 font count, u32 total size, u32 CRC-32 (zlib) of bytes 16 to the end; a 32-byte
directory entry per font (name, glyph count, metrics, offsets); then the glyph records (the 8-byte `Fonts::Glyph`)
and bitmaps. `FontPack::load` checks the header, size, CRC and every offset, then binds the `Font` objects to the
buffer with no copy. The pack bytes are identical to the old `Fonts.cpp` tables, all six fonts. `[V]`

**Load path** (V3F, all state machines stepped once per tick, no waits):

- `SdCard`: power-up, CMD0, CMD8, ACMD41 (retry every 10 ms up to 1 s), CMD2, CMD3, CMD7, ACMD6 to the 4-bit bus,
  CMD16 on SDSC, then 25 MHz. Reads: DMA straight into the buffer (`DMA_BEG1`, 16-byte aligned), CMD17 or CMD18,
  `TRANDONE` in the SDMMC interrupt, CMD12 after a multi-block read. Timeouts on every step.
- `Fat32`: MBR or whole-card volume, VBR, root directory scan for the 8.3 name `FONTS   BIN`, FAT chain, reads
  whole cluster runs (up to 128 blocks per read). Portable code.
- `SdFonts`: drives both into a 64 KB buffer, then `FontPack::load`.

**No card or a bad file:** the status goes to `disp.fonts`; V5F prints one console line (`fonts: <reason>`) and
raises `FAULT_FONTS`; the panel shows a plain solid fault colour (`CFG_LCD_FAULT_RGB565`), no text.

**PC model.** `pc/` loads the same pack (`lcdsim --fonts`, default `sdcard/FONTS.BIN`). All 10 screens render
byte-identical to the renders before the change. lcdtests: 110 checks, 0 wrong. `[V]`

**Owner:** copy `firmware/main-h417/sdcard/FONTS.BIN` to the root of a FAT32 card.

## Flash and RAM per core (map files)

Before: `main` b2b603b, log `D:/BetterSPICE-temp/agents/v5fmain/build_before.log`.
After: `v5f-main` e473e69, `tools/size_budget.py`.

| Image | Code RAM (limit) | Flash (limit) | Data RAM |
|---|---|---|---|
| V3F before | 59528 of 65536 B, 90.8 % | 117132 of 131072 B, 89.4 % | 380204 B (.data 57060, .bss 323144) |
| V3F after (`main_v3f`) | 16492 B, 25.2 % | 17376 B, 13.3 % | 380076 of 457728 B, 83.0 % |
| V3F after (`main_v3f_debug`, test screens) | 19656 B, 30.0 % | 20540 B, 15.7 % | 380076 B |
| V5F before | 1088 of 131072 B, 0.8 % | 1468 of 262144 B, 0.6 % | about 2.3 KB |
| V5F after (`main_v5f`) | 51852 B, 39.6 % | 52532 B, 20.0 % | 15392 of 261376 B, 5.9 % |

V3F data RAM: 300 KB frame buffer and the 64 KB font buffer. V5F biggest: console TX ring 8 KB, log 2 KB,
`RangeCmp::task` 1.5 KB, CRC table 1 KB (`.bss`, built at boot, not const).

Efficiency (item 7):

- Const tables over 1 KB: none in either image (`size_budget.py` checks every `.rodata` symbol, allow list empty).
- printf family: gone from V5F. `system/Fmt` (0.9 KB) replaces newlib `vsnprintf` (1.6 KB); every console
  form is checked against C `snprintf` by `test/fmt_test.cpp`. V3F never had printf.
- 64-bit division: `__divdi3` and `__udivdi3` are gone from both images. `include/fixmath.h` does the same maths in
  32 bits; `test/fixmath_test.cpp` checks every converted expression against the 64-bit original over its whole
  input range (21.5 M cases, 0 wrong). The SDK `USART_Init` (64-bit divider) is replaced by direct register writes.
- Test screens behind `PA_TEST_SCREENS`: in `main_v3f_debug` and `pc/` only.

## Build and fw_rules

All ten envs build with `-Wall -Wextra`, 0 warnings: `main_v3f`, `main_v3f_debug`, `main_v5f`, `test_min`,
`test_clock`, `test_soak`, `test_soak_v5f`, `test_soak_safe`, `test_soak_noguard`, `test_soak_v5f200`
(log `D:/BetterSPICE-temp/agents/v5fmain/b8.log`). `fw_rules: clean` on every env. `size_budget: PASS` on both
main cores. `[V]`

Host tests (`test/host_tests.bat`, MSVC /W4, 0 warnings): fixmath 21467735 checks 0 wrong; fat32 13 of 13
(fragmented chains at 1, 4, 64 sectors per cluster, MBR and whole-card, bad CRC, short file, no file, too big,
exFAT, blank card); fmt 144 checks 0 wrong; protect_test ALL PASS. `[V]`

## Commits (`v5f-main`, not pushed)

| Commit | What |
|---|---|
| 1b37a2e | Fonts: FONTS.BIN font pack for the SD card, tables out of the flash image |
| 69aab33 | V5F main: move files (renames only, builds with the next commit) |
| b96db0e | V5F main core: V3F boots, wakes V5F, runs the display and the SD font load |
| 2ad654e | Flash budget: exact 32-bit scaled maths, host tests |
| e473e69 | Flash budget: small console formatter replaces newlib vsnprintf |
| 8e12788 | Docs: V5F main core, flash and code RAM budget |
| (this report) | Report |

## Verified and not verified

`[V]` by build and host tests: everything above that compiles, links, sizes, the font pack, the FAT32 reader,
the formatter, the 32-bit maths, the PC renders.

`[HW]` needs the board:

- SDMMC on PC8-PC12, PD2 with the AF register at reset (remap 00). PD3 (SDMMC STR) is the CAL_VOLT_MOS net:
  not configured for SDMMC, check nothing on it moves.
- Card init timing at 390.6 kHz and 25 MHz, 4-bit bus, DMA into shared SRAM.
- V5F peripheral timing with HCLK = 100 MHz: I2C4 rate, SPI2 and charge pump SCK, UART 115200, SysTick 1 ms.
- TE through V5F (EXTI15_8 line 8) at the panel rate.
- Retain survives a reset with V5F as the owner.
- A reset from V5F (`NVIC_SystemReset`) and the `reset_v3f.S` park still bring both cores up.

## Bench checks for the owner

Flash `main_v3f` (writes both images), then on the console:

1. Boot report: every rung PASS, `clock` shows SYSCLK 400 MHz, HCLK 100 MHz; `v3f` PASS.
2. FAT32 card with `FONTS.BIN` in the slot: `fonts` says `ok`, size 46631. The panel shows the home screen with
   live values.
3. No card: `fonts` says no card, fault `fonts` is listed, the panel is solid fault colour. The output still
   works: `vout 3300`, `k1 1`, meter reads 3.3 V on OUT+, then `vout 0`, `k1 0`.
4. `lcd te`: about 60 Hz.
5. `shot` gives a full frame on the console.
6. `cores`: beat moving. Halt V3F in the debugger: `v3f_lost` raised within 0.5 s.
7. `reboot` from the console: both cores come back, `boot` shows the boot count up by one.

## ACCEPTANCE

| # | Item | Result | Evidence |
|---|---|---|---|
| 1 | V5F owns ladder, every board module, protection, ADC/DAC, pump, faults, console, Retain, SelfTest, their IRQs; clock constants from HCLK with RM citations | PASS | `platformio.ini` filters (main_v5f: system, board, v5f); NVIC enables listed above; `board_config.h` clock block, Spi2/I2c4/ChargePump/DbgUart use `CFG_HCLK_HZ`; clock rung checks all three clocks. Build [V], timing [HW] |
| 2 | V3F: SystemInit, wake, display and SD font load only; reads V5F through a seqlock at frame rate; no tight polling | PASS | `src/v3f/main.cpp`; `Panel::readLive` seqlock, 100 ms frames; 1 ms tick + `__WFI()`; V5F mailbox access paced at 10 ms. Build [V] |
| 3 | FONTS.BIN pack (header, version, CRC); Fonts.cpp out of both images; SDMMC 4-bit DMA state machine; FAT32 root file; CRC check; fault code and solid fault colour; PC model loads the pack | PASS | pack identical to old tables; fat32_test 13/13; lcdsim 10 screens identical, lcdtests 110/0; `FAULT_FONTS`, `CFG_LCD_FAULT_RGB565`. Card on the board [HW] |
| 4 | MAIN RULE: no blocking, busy-waits or bit-banging; peripherals + DMA | PASS | `fw_rules: clean` on all envs, no waivers added |
| 5 | Every env builds, -Wall -Wextra, no warnings; flash/RAM per core before and after | PASS | 10 envs SUCCESS, 0 warnings (b8.log); table above |
| 6 | Docs: AGENTS.md layout, DUAL_CORE.md "how this project uses the cores", Place.h comment | PASS | 8e12788; Place.h in b96db0e |
| 7 | Flash and code RAM budget: safety data only in images, no const table over 1 KB, no printf, no 64-bit division, debug code behind a flag, size_budget.py post-build in both main envs, AGENTS.md section, before/after | PASS | size_budget PASS both cores (V3F 25.2 % code, 13.3 % flash; V5F 39.6 %, 20.0 %); no `__divdi3`/`__udivdi3`/`_svfprintf_r` in either ELF; fixmath and fmt host tests; `PA_TEST_SCREENS`; AGENTS.md budget section |

STATUS: SOLVED
