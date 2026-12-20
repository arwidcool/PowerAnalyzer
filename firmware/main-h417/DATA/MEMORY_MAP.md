# CH32H417 memory map: what the chip has, what we use, what goes where

Every figure is from the reference manual (RM V1.7, `DATA/CH32H417RM.md`) or the datasheet (DS V1.8,
`DATA/CH32H417DS0.md`), or from a build of this project. `[V]` verified, `[I]` inferred, `[HW]` needs the board.
The build prints the used column on every build (`tools/size_budget.py`). Update this file when a region or a
placement rule changes.

## 1. The chip

| Block | Address | Size | Speed | Who | Source |
|---|---|---|---|---|---|
| Code flash | 0x00000000 | 960 KB (DBMODE=1) or 480 KB (DBMODE=0) | slow: about 25 MHz equivalent (12.5 MHz at DBMODE=0) | both cores, storage | RM 1.2.1 |
| ITCM | 0x200A0000 | 128 KB | V5F zero wait; V3F 2 HCLK cycles | V5F code | RM 1.2.1, Table 4-2 |
| DTCM | 0x200C0000 | 256 KB | V5F zero wait; V3F 2 HCLK cycles | V5F data; can be V5F code (one extra wait on jumps) | RM 1.2.1 |
| Shared SRAM | 0x20100000 | 512 KB | zero wait at HCLK for both cores | V3F code and data, anything both cores need | RM 1.2.1 |
| V5F instruction cache | inside the core | 32 KB | | caches code fetched from flash, SRAM or external memory | RM 4.1, 4.2.3.9 |

Total SRAM 896 KB = 128 + 256 + 512 KB. The 960 KB flash is storage, not running memory.

Facts that decide placement:
- **Flash is slow.** At 400 MHz a V5F fetch from flash without the cache waits about 16 cycles. So code is copied
  from flash into ITCM (V5F) or shared SRAM (V3F) at boot by the WCH startup and runs from there. [V] (RM 1.2.1,
  `startup_ch32h417_v5f.S` "Load highcode")
- **Flash can still run code** (CODE region is RWX, RM Table 4-1). <!-- opt5 --> The cold code in `.flashcode` runs
  from flash, uncached (opt5, `reports/OPT-V5F-memory-report.md`). **The V5F has no cache CSRs:** CACHE_STRTG_CTLR
  (0xBC2) and OPCACHE_CTLR (0xBD0), listed in RM 4.2.3, trap as illegal instructions (F28 12-15: core lock-up, chip
  reset loop) [V]. Never write them. Boot with cold code from flash: 38.9 ms at 400/200 (F28) [V]. The V3F has no
  cache.
- **Flash wait states** are the V3F's: its SystemInit sets `FLASH_ACTLR.SCK_CFG` = 01 (HCLK/2) for HCLK 100 MHz,
  RM 46.4.1 "HCLK <= 150 MHz" [V, SDK source]. The 400/200 default (`PA_HCLK_200` = 1, owner 12-15; fallback env `main_v3f_100`) sets 10
  (HCLK/4) before FPRE goes to 2: the flash clock stays 50 MHz, and `Clock::verify` checks SCK_CFG
  (`reports/CLK-200-report.md`) [V build]. V5F never writes the register. Nothing erases or programs the
  internal flash while the images run (settings and calibration are in the I2C EEPROM) [V, source grep].
- **V5F to shared SRAM** runs at HCLK (100 MHz; 200 MHz with `PA_HCLK_200`), so at least 4 (2) V5F cycles per access [I]. V5F hot data stays in DTCM.
- **DMA reaches ITCM and DTCM** (`DMA_itcm_mode`, `DMA_dtcm_mode`, reset read+write, RM ~line 5971). [V on the
  board: SPI2 and I2C4 DMA buffers in DTCM, 511 495 transfers, 0 errors, F27 12-14]
- **Flash erase**: standard mode 8 KB pages at DBMODE=1, 4 KB at DBMODE=0; fast mode 64 KB or 32 KB blocks,
  256-byte page writes (RM 46.2.1). Which DBMODE our chips have: [HW],
  read `R32_FLASH_CFGR0`.

## 2. How this project uses it (build of 12-14, branch `v5f-main`)

| Region | Linker region | Size | Used | Free | Biggest users |
|---|---|---|---|---|---|
| Flash, update loader | 0x00000-0x01FFF | 8 KB | 3.5 KB (43.8 %) | 4.5 KB | `src/loader`, written only by the programmer, runs from shared SRAM 0x20100000 |
| Flash, image record | 0x02000-0x020FF | 256 B | 64 B | | sizes, CRCs and version of both images (`include/boot_map.h`) |
| Flash, V3F image | 0x02100-0x1FFFF | 119.75 KB | 24 KB (20.0 %) | 96 KB | |
| Flash, V5F image | 0x20000-0x5FFFF | 256 KB | 133 KB (52.1 %) | 123 KB | of it 80 KB cold code and all strings that run and stay there (`.flashcode`, opt5) |
| Flash, unassigned | 0x60000-0xEFFFF | 576 KB | 0 | 576 KB | free for calibration, settings, logs |
| ITCM, V5F code | RAM_CODE (v5f) | 128 KB | 52 KB (41.0 %) | 76 KB | hot only: Acq, RangeCmp, UsbPd, Ads1115, network stack, Fmt, DisplayLink, ISRs |
| DTCM, V5F data | RAM (v5f) | 255 KB | 212 KB (83.2 %) | 43 KB | S12 acquisition 88 KB (below), Ethernet 12-16: stream send ring 32 KB (`s_netStreamTx`), frame buffers 24 KB, connections; debug UART TX 8 KB, USB 6.5 KB |
| Shared, V3F code | RAM_CODE (v3f) | 64 KB | 22 KB (34.9 %) | 42 KB | Frame, Gfx, Home, Panel, SdCard, Play |
| Shared, V3F data | RAM (v3f) | 447 KB | 357 KB (79.8 %) | 90 KB | SD clip ring 240 KB (`s_playRing`, 12-16, 27 ms of 30 fps), band buffers 60 KB, font pack 48 KB |
| Shared, RETAIN | 0x2017FD00 | 496 B | 332 B | | kept over resets |
| Shared, loader request | 0x2017FEF0 | 16 B | 8 B | | `update` asks the loader to stay; survives a reset |
| Shared, MAILBOX | 0x2017FF00 | 256 B | 232 B | | cross-core interface, layout "PA57" (12-21: panel status 16 B, SD file 8 B) |

PlatformIO's "RAM" bar adds code and data together. <!-- opt-v3f --> Shared SRAM in all 12-16: 74.2 % (388,984 B), of it 240 KB the clip ring. Before it 26.3 %, and
75.8 % before the V3F display pass (`reports/OPT-V3F-display-report.md`).

### V5F DTCM: S12 acquisition (board/Acq)

| Buffer | Size | Who writes | Note |
|---|---|---|---|
| `s_acqRx` | 32 KB | DMA1 ch8 (SPI2 RX) | 16384 frames, 20 ms at 800 kSPS, circular; ALLOW_RAM |
| `s_acqTx` | 32 KB | V5F (plan), read by DMA1 ch7 (TIM4 CC1) | one CFG word per frame, circular; ALLOW_RAM |
| `s_acqFlags` | 16 KB | V5F reader | channel and valid/drop/blank per frame, for `log` |
| `s_acqLog` | 8 KB | V5F, `log <n>`, `log trip` | 2048-sample snapshot, printed line by line. A short guard trip keeps every 7th frame of the last 18 ms here |

Smaller rings cost samples on a slow pass: the reader must stay within 16384 - 512 - 4 - 2048 frames (about
17 ms) of the DMA or it skips ahead (FAULT_ACQ 4). Halving both rings saves 32 KB and leaves about 7 ms.
<!-- opt5 --> Kept at 16384 frames (opt5 12-15): the USB stream (S16) sends 2048-frame blocks straight from these rings
and arms one only with 4096 frames (5.1 ms) left before its overwrite. With 8192 frames a block could be armed only
within 8192 - 2048 - 4096 = 2048 frames (2.6 ms) of being written, against 10240 frames (12.8 ms) now: the host's
scheduling jitter would cost frames. `s_acqTx` must match the RX ring: the reader takes each frame's channel from it.

### S17 panel link and S18 logic/trigger (V5F, added 12-14, build 3)

| Item | Where | Bytes | Note |
|---|---|---|---|
| S17 + S18 code, strings, `Dma2::setup` | ITCM today | +6572 B (67664 to 74236, 51.6 % to 56.6 %) | measured against the build before S17; all `PA_COLD` except the USART2 interrupt (48 B) |
| USART2 RX ring, TX frame, state | DTCM | 256 + 36 B + state | RX ring circular on DMA2 ch3 |
| Trigger capture ring | DTCM | 128 B | 32 x u32, DMA2 ch4. All S17 + S18 data: +584 B DTCM |
| Mailbox `keys` block | shared SRAM | 18 B | |
| Link v2 and panel update (12-21) | ITCM | `PanelLink::task` 2120 B with the update steps and the CRC32 inlined | runs every pass; frame handling, console and settings are `PA_COLD` |
| Link TX frame | DTCM | 137 B (was 36) | one update DATA frame: 128 B + offset |
| Panel image for the update | V3F clip ring (`Play::ring()`), shared SRAM | up to 56 KB of the 240 KB, no buffer of its own | `v3f/SdFile`: held from `panel update` to its end; V5F reads it in place |
| `SdFile` sector buffer | V3F data | 512 B | |
| Whole build 12-21 | | ITCM 64.1 %, DTCM 84.3 %, V5F flash 69.7 %, V3F code 36.6 %, V3F data 79.9 % | `size_budget` PASS |

SCPI lookup (12-17): `kCmds` with its texts and `find`, `match`, `node`, `split`, `ScpiDev::fault` are `PA_HOT`, in RAM. From flash one query held the main loop up to 10 ms [V].

Auto-zero and SD test (12-17): `SharedDisp` holds the card's start log (`sd_rsp`, `sd_fg`, `sd_lines`) and `sd_test`, the address of the debug image's `SdTestRes` in V3F RAM; `SharedLive.out_frac` is the current's nA part. `zl[1][63]` and `zl[2][63]` of the calibration record hold the MID and HIGH no-load reference. The SD test uses the clip player's 240 KB ring, no buffer of its own.

`PA_COLD` (`include/pa_cold.h`, section `.text.cold`) marks code that is not an interrupt or per-frame work. Since
opt5 it runs from flash (`.flashcode`, rule 2). Logic and PanelLink `task()` and the link scheduler are hot again.
DMA2 ch1 display (V3F), ch2/ch3 panel UART, ch4 trigger, ch5 range trip (F20); ch6-ch8 free. DMA1 ch1-ch8 are all taken.

### VSET ramp (V5F, added 12-16)

| Item | Where | Note |
|---|---|---|
| TIM2 | peripheral, update interrupt | one ramp step per 100 us, only while VSET moves. `Setpoints.cpp`, ITCM, no buffer |

### F20 range trip (V5F, added 12-16)

| Item | Where | Size | Note |
|---|---|---|---|
| TIM3 | peripheral | no channel | reloads TIM1 every 8 clocks (TRGO = update, TIM1 ITR2) |
| TIM1 | peripheral | CH4 only, counts down from the limit |  drives `MCU_OVERWRITE_MOS` (PA11, AF1) from boot on. ATRLR = limit + 8, CH4CVR = newest sample |
| TIM12 | peripheral | CH1 | one DMA request per current sample (every 2 frames) |
| DMA2 ch5 | `s_acqRx` to TIM1 CH4CVR | no own buffer | 32-bit read, 16-bit write: the current frame of each pair. One interrupt per ring (20 ms) |
| EXTI line 11 | `EXTI15_8` | | the pin falling: latches the release |
| code, all of F20 | ITCM | 43.1 % of 128 KB in use after it | `RangeTrip::begin` is `PA_COLD` |

### Rule check and MID to HIGH fix (12-16)

| Item | Where | Size | Note |
|---|---|---|---|
| whole V5F after it | ITCM | 49.2 % of 128 KB | `PanelLink::parse` and the per-sample current path moved to RAM: they run every pass |
| whole V5F after it | DTCM | 83.2 % of 256 KB | running means and range state only, no new buffer |
| `SharedLive.out_ua` | mailbox | 4 B | output current in uA for the display |

### V5F: S15 USB-C PD sink (board/UsbPd)

| What | Where | Size | Note |
|---|---|---|---|
| `s_rx` | DTCM | 512 B | USBPD RX DMA. PHY max packet 510 B (RM 24.1) and no length limit register, so the full size |
| `s_q`, `s_tx`, `s_gc`, state | DTCM | about 300 B | 4 received messages for task(), our message, GoodCRC |
| code + strings | ITCM | about 5.2 KB | ISRs (USBPD, TIM6), rxMode, phySend, onRx are hot. Policy, parsing, console, init are `PA_COLD`: in flash since opt5. `ccPoll` (1 ms), `timers`, `ppsKeepAlive` stay hot |

The USBPD DMA address register holds 21 bits (RM 24.2.17); DTCM 0x200C0000 is inside that window. That the
USBPD master reaches DTCM is [I] (RM: the DMA bus reaches the TCMs), check at S15.3 (`pd` rx count).
### S14 calibration and settings (EEPROM BL24C32, 4 KB, I2C4 0x50)

| EEPROM address | Size | What |
|---|---|---|
| 0x100 and 0x500 | 612 B + 16 B header each | calibration, copy 0 and copy 1 (`board/Cal`, `Store`) |
| 0x980 and 0x9C0 | 8 B + 16 B header each | user settings, copy 0 and copy 1 (`board/Settings`) |
| 0x900 and 0x940 | 16 B + 16 B header each | panel settings: theme, LED brightness, buzzer, fan (`board/PanelLink`, 12-21) |
| 0xA00 and 0xC20 | 514 B + 16 B header each | output voltage table, one point per 256 DAC codes (`Cal::s_vt`, `cal vt`) |
| 0xE40 and 0xEE0 | 140 B + 16 B header each | slow ADC readback line and table, one point per 0.262 V (`Cal::s_at`, `cal at`) |
| 0x400 and 0x800 | 140 B + 16 B header each | fast ADC readback table, one point per 0.262 V (`Cal::s_lt`, `cal lt`) |
| 0x4A0 and 0x8A0 | 28 B + 16 B header each | output capacitor model: 7 soaking branches in nF and the capacitor in 10 nF (`Cal::s_ct`, `cal cap`) |
| 0x380 and 0x780 | 112 B + 16 B header each (55 points, the slot is full) | LOW zero fine table: 1 nA per zero-load point, from long means of the shown current up and down (`Cal::s_zf`, `cal zf`) |
| 0x000 and 0x080 | 112 B + 16 B header each | LOW zero arch table: sag and skew of each segment between zero-load points, 4 nA units (`Cal::s_za`, `cal za`) |
| 0xFD0-0xFFF | 48 B | S19 test area (`eeprom test`) |

RAM: `s_buf` 640 B (one record image), `Cal::s_d` 612 B, `Cal::s_vt` 514 B, `Cal::s_at` and `s_lt` 140 B each, `Cal::s_zf` 106 B, `Cal::s_za` 112 B, `Eeprom` and `Store` state about 200 B: DTCM about 1.5 KB.
Zero-load points: 43 of 64, closer from 2.4 to 5 V, 3.28 and 3.30 V on each side of the LOW jump (`zlPoints`, `cal pts`, 42 B cold table).

Code: about 2 KB hot (line maths, zero-load lookup, EEPROM and store steps) and about 8 KB cold (console, guided
steps, report text, boot load), marked `PA_COLD` (`include/pa_cold.h`): in flash since opt5 (rule 2).
### V5F: S16 USB 3.0 (board/Usb)

| What | Where | Size | Note |
|---|---|---|---|
| ISRs, link handler, endpoint reset, stream task | ITCM | +2.5 KB (with Acq::view, Console::exec, dbgTee) | hot |
| Enumeration, descriptors, control requests, command channel, `usb`, init | flash (`PA_COLD`) | 3.9 KB | cold, from flash |
| `s_reply` | DTCM | 4 KB | 4 x 1 KB console text to the host, USBSS DMA reads |
| `s_hdr`, `s_cmdRx`, `s_ep0` | DTCM | 2.5 KB | frame header, one command packet, EP0 |
| Stream samples | none | 0 | the USB DMA reads `s_acqRx` and `s_acqFlags` in place |

Build 12-14 S16 against the S12 base: ITCM +2512 B, DTCM +6844 B, V5F flash image +6444 B.

## 3. Placement rules (every agent, every change)

1. **V5F hot code** (interrupts, control, protection, measurement, DSP, USB data path): ITCM. Default.
2. <!-- opt5 --> **V5F cold code** (init, begin/verify, console commands, print and report text): flash, through the
   V5F I-cache. Mark functions `PA_COLD` and const data only cold code reads `PA_COLD_DATA`, both from
   `include/pa_cold.h` (the one definition; no other cold macro). The V5F script's `.flashcode` output (before
   `.highcode`) takes `.text.cold*`, `.text.unlikely*`, `.rodata.cold*` (the strings and switch tables of `PA_COLD`
   functions), every string literal, and a few library objects only the console calls. Never `PA_COLD`: an interrupt
   handler, a `task()` body, anything an interrupt or every main-loop pass calls, per-frame work. The build fails if
   an IRQ handler, a `task()` or a `...Task()` lands in flash (`tools/size_budget.py`; `coldTask()` runs on events only).
   An interrupt waits for a running flash fetch, up to 2.5 us [V] (HW-26 26.52): `phyTask` and `slowTask` (Ethernet),
   `tee` (USB), `crc16` and `send` (panel), `sessTask` (HiSLIP) are in ITCM since 12-16, +1.6 KB. Strings are read from flash uncached (about
   16 cycles a word): fine for printing, never for a timed loop.
3. **V5F data, DMA buffers, capture rings**: DTCM. Zero wait for the core, DMA can reach it.
4. **V3F code and data**: the shared 512 KB. The V3F only runs the display.
   <!-- opt-v3f --> No screen copy: the display draws in bands into `s_band` (`CFG_LCD_BAND_PX`) and DMA sends
   them. A new screen is a scene function for `Frame::show`, never a buffer of its own.
5. **Data both cores touch**: the mailbox only (`include/shared_mailbox.hpp`, `DATA/DUAL_CORE.md` section 0).
6. **Fonts, images, help text**: the SD card, never an image (AGENTS.md flash budget).
7. **Calibration, settings, logs kept over power-off**: the unassigned flash from 0x60000, whole erase pages, never
   inside an image range.
   Calibration and user settings are the exception (TEST-PLAN F16, owner): the BL24C32 EEPROM, two CRC32 copies each,
   map below. Logs and anything bigger go to the flash.
8. **A RAM buffer over 16 KB or a const table over 1 KB** needs an entry with its reason in `tools/size_budget.py`.
   The build fails without one.
9. **Limits**: the build fails over 92 % of code RAM or an image's flash range on either core.
10. If code outgrows ITCM: first cold code to flash (rule 2), then DTCM as code (RM 1.2.1), never a bigger image
    without checking this table.

## 4. Open items

| # | What | Why it matters |
|---|---|---|
| 1 | <!-- opt-v3f --> Done in code 12-15: band drawing, two 30 KB buffers, no screen copy (`display/Frame`). [HW] `lcd screen anim`, `shot` | Frees 240 KB. `shot` sends one band per request; `tools/shot_rx.py` stitches |
| 2 | <!-- opt5 --> Done in code 12-15 (opt5): I-cache on for flash, cold code in `.flashcode`. [HW] check after the first flash: boot, `ver`, console speed, `acq stats` unchanged | No flash erase in either image (settings are in the EEPROM), so nothing stalls flash code. Only the update loader erases flash, from RAM, before any image runs. A future flash log must stop calls into flash code during an erase |
| 3 | DBMODE not read. The loader reads it itself and `usb_update.py info` prints the erase page | Sets flash size (960 or 480 KB), speed and erase page size |
| 4 | Stacks are 2 KB per core, never measured | A stack overflow corrupts data silently. Needs a high-water check |
| 5 | <!-- opt-v3f --> Done 12-15: font pack 48 KB for the 46.6 KB file | A bigger FONTS.BIN loads as "file too big": raise `CFG_FONT_PACK_MAX` with it |
