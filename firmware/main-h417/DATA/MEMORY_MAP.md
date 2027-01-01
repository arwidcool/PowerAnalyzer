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
  from flash through the V5F's 32 KB instruction cache, on since 12-24: 20 rounds of test code 223 us without it, 1 us with
  it [V]. CACHE_STRTG_CTLR (0xBC2) and OPCACHE_CTLR (0xBD0) are machine-only: `pa_cache_set` writes them by an ecall.
  Written from `main()` they trap and the chip resets in a loop (F28 12-15) [V]. Tables in flash are not cached. No V3F cache.
- **Flash wait states** are the V3F's: its SystemInit sets `FLASH_ACTLR.SCK_CFG` = 01 (HCLK/2) for HCLK 100 MHz,
  RM 46.4.1 "HCLK <= 150 MHz" [V, SDK source]. The 400/200 default (`PA_HCLK_200` = 1, owner 12-15; fallback env `main_v3f_100`) sets 10
  (HCLK/4) before FPRE goes to 2: the flash clock stays 50 MHz, and `Clock::verify` checks SCK_CFG
  [V build]. V5F never writes the register. Only an update writes the internal flash while the images run: settings
  and calibration are in the I2C EEPROM.
- **V5F to shared SRAM** runs at HCLK (100 MHz; 200 MHz with `PA_HCLK_200`), so at least 4 (2) V5F cycles per access [I]. V5F hot data stays in DTCM.
- **DMA reaches ITCM and DTCM** (`DMA_itcm_mode`, `DMA_dtcm_mode`, reset read+write, RM ~line 5971). [V on the
  board: SPI2 and I2C4 DMA buffers in DTCM, 511 495 transfers, 0 errors, F27 12-14]
- **Who goes first in the DTCM**: `dtcm_rr_mode`, CSR 0xBC5 bits 19:18 (RM 4.2.3.12), stays at its reset value 3. 0 (DMA before the core)
  made no difference to the DAC slot's slips [V 12-24].
- **Flash erase**: standard mode 8 KB pages at DBMODE=1, 4 KB at DBMODE=0; fast mode 64 KB or 32 KB blocks,
  256-byte page writes (RM 46.2.1). Which DBMODE our chips have: [HW],
  read `R32_FLASH_CFGR0`.

## 2. How this project uses it (build of 01-01)

| Region | Linker region | Size | Used | Free | Biggest users |
|---|---|---|---|---|---|
| Flash, update loader | 0x00000-0x01FFF | 8 KB | 8,124 B (99.2 %) | 68 B | `src/loader`, the first loader, written only by the programmer, runs from shared SRAM 0x20100000 |
| Flash, image record | 0x02000-0x020FF | 256 B | 64 B | | sizes, CRCs and version of both images (`include/boot_map.h`) |
| Flash, V3F image | 0x02100-0x1FFFF | 119.75 KB | 97,752 B (79.7 %) | 24.3 KB | 42 KB of it cold code and texts that run and stay there |
| Flash, V5F image | 0x20000-0x79FFF | 360 KB | 355,408 B (96.4 %) | 12.9 KB | of it 222 KB cold code and all strings that run and stay there (`.flashcode`). The build stops at 97 % |
| Flash, firmware update | 0x7A000-0xEFFFF | 472 KB | 472 KB | 0 | 12-26, moved 12-28, DBMODE = 1 only: state 0x7A000 (8 KB, `include/fw_state.h`), swap sector 0x7C000 (8 KB), staging 0x7E000 (448 KB = 56 sectors), second loader 0xEE000 (8 KB). Both images together at most 448 KB, 56 of 56 sectors used (display 12, main 44): `tools/image_pack.py` warns, `tools/fw_file.py` refuses over it |
| ITCM, V5F code | RAM_CODE (v5f) | 128 KB | 122,056 B (93.1 %) | 8.8 KB | hot only: Acq, RangeCmp, UsbPd, Ads1115, network stack, Fmt, DisplayLink, ISRs |
| DTCM, V5F data | RAM (v5f) | 255 KB | 260,572 B (99.7 %) | 0.8 KB | S12 acquisition 88 KB (below), Ethernet 12-16: stream send ring 32 KB (`s_netStreamTx`), frame buffers 24 KB, connections; debug UART TX 8 KB, USB 6.5 KB |
| Shared, V3F code | RAM_CODE (v3f) | 56 KB | 54,796 B (95.6 %) | 2.5 KB | Frame, Gfx, Home, Panel, SdCard, Play |
| Shared, V3F data | RAM (v3f) | 407 KB | 416,500 B (99.9 %) | 268 B | SD clip ring 240 KB (`s_playRing`, 12-16, 27 ms of 30 fps), band buffers 60 KB, font pack 48 KB, web card I/O 8.1 KB (`s_io`) + FatW 2.5 KB (`s_work`) |
| Shared, V5FNET | 0x20175D00 | 40 KB | 40 KB (100 %) | 0 | V5F port 80 rings (12-21, NOLOAD, CPU only): 4 x 2 KB receive, 4 x 4 KB send, 16 KB `/ws/stream` send ring |
| Shared, V5FMSG | 0x2010E000 | 8 KB | 7.5 KB | 0.5 KB | CPU only, NOLOAD: `s_webMsg`, the `/ws/scpi` messages, the two file lists of an app update (12-29, were in DTCM), and since 12-29 the packed logic lines `s_lines` (4 KB, were in ITCM). Taken from the end of the V3F code RAM (now 56 KB) |
| Shared, RETAIN | 0x2017FD00 | 496 B | 328 B | 168 B | kept over resets: boot count, faults, last trap. Written at events only, never in a rhythm |
| DTCM, `.dtcmkeep` | 0x200C0300 | in the 255 KB | 316 B | | kept over resets, never zeroed: learned zero, capacitor model (92 B), learned voltage drift (184 B, 12-23). Written every 1 ms, so off the shared bus. V5F itself is locked out of 0x60000000 to 0xDFFFFFFF (`DUAL_CORE.md`) |
| DTCM, `.dtcmkeep`: `s_keep` (Watchdog) | next to it | in the 255 KB | 12 B | | last main loop task and where it was held, for the start after a watchdog reset (12-24). Whole watchdog: ITCM 0.5 KB, DTCM 40 B, V5F flash 2.1 KB, V3F code 76 B |
| Shared, loader request | 0x2017FEF0 | 16 B | 8 B | | `update` asks the loader to stay; survives a reset |
| Shared, MAILBOX | 0x2017FF00 | 256 B | 236 B | | cross-core interface, layout "PA59" (12-21: panel status 16 B, SD file 8 B, web card I/O address 4 B; PA59: `SharedSdIo` queue fields, same size) |

PlatformIO's "RAM" bar adds code and data together. <!-- opt-v3f --> Shared SRAM in all 12-16: 74.2 % (388,984 B), of it 240 KB the clip ring. Before it 26.3 %, and
75.8 % before the V3F display pass.

### V5F DTCM: S12 acquisition (board/Acq)

| Buffer | Size | Who writes | Note |
|---|---|---|---|
| `s_acqRx` | 32 KB | DMA1 ch8 (SPI2 RX) | 16384 frames, 20 ms at 800 kSPS, circular; ALLOW_RAM |
| `s_acqTx` | 32 KB | V5F (plan), read by DMA1 ch7 (TIM4 CC1) | one CFG word per frame, circular; ALLOW_RAM |
| `s_acqFlags` | 16 KB | V5F reader | channel and valid/drop/blank per frame, for `log` |
| `s_acqLog`, `s_logFl` | 4 KB, 2 KB | V5F, `log <n>`, `log trip` | 2048-sample snapshot, printed line by line. A short guard trip keeps every 7th frame of the last 18 ms here |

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
| Link v2 and panel update (12-21) | ITCM | `PanelLink::task` 0.9 KB | runs every pass; frame handling, console, settings, the update steps and what is sent on a change are `PA_COLD` (12-24) |
| Link TX frame | DTCM | 137 B (was 36) | one update DATA frame: 128 B + offset |
| Panel image for the update | V3F clip ring (`Play::ring()`), shared SRAM | up to 56 KB of the 240 KB, no buffer of its own | `v3f/SdFile`: held from `panel update` to its end; V5F reads it in place |
| `SdFile` sector buffer | V3F data | 512 B | |
| Whole build 12-21 | | ITCM 64.1 %, DTCM 84.3 %, V5F flash 69.7 %, V3F code 36.6 %, V3F data 79.9 % | `size_budget` PASS |

SCPI lookup (12-17): `kCmds` (96 commands, 5.0 KB since 12-22) with its texts and `find`, `match`, `node`, `split`, `ScpiDev::fault` are `PA_HOT`, in RAM. From flash one query held the main loop up to 10 ms [V].

Auto-zero and SD test (12-17): `SharedDisp` holds the card's start log (`sd_rsp`, `sd_fg`, `sd_lines`) and `sd_test`, the address of the debug image's `SdTestRes` in V3F RAM; `SharedLive.out_frac` is the current's nA part. `zl[1][63]` and `zl[2][63]` of the calibration record hold the MID and HIGH no-load reference. The SD test uses the clip player's 240 KB ring, no buffer of its own.

`PA_COLD` (`include/pa_cold.h`, section `.text.cold`) marks code that is not an interrupt or per-frame work. Since
opt5 it runs from flash (`.flashcode`, rule 2). Logic and PanelLink `task()` and the link scheduler are hot again.
DMA2 ch1 display (V3F), ch2/ch3 panel UART, ch4 trigger, ch5 range trip (F20), ch6 its window of 4, ch7/ch8 logic lines in the
stream (`Logic`, only while listening; ch8 only for I2C). ch8 or ch4 also carries the USB-C receiver (`UsbPd`). None is free. DMA1 ch1-ch8 are all taken. TIM4 CC1 asks for each acquisition frame, CC2 and CC3 for the logic words.

### VSET ramp (V5F, added 12-16)

| Item | Where | Note |
|---|---|---|
| TIM2 | peripheral, update interrupt | one ramp step per 100 us, only while VSET moves. `Setpoints.cpp`, ITCM, no buffer |
| TIM5 | peripheral, update interrupt | every 25 us, always on: damping of CC mode (`Setpoints.cpp`, `CcDamp.h`, `Acq::outNewest`), all ITCM, no buffer, no divide (12-23) |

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
| `s_ring` | DTCM | 512 B | HCLK over 120 MHz: 256 samples of the CC port register, TIM6_UP asks DMA2 ch8 or ch4 at 3.33 MHz. An interrupt per half, 38 us, only while a USB-C plug is in (`PdSoftRx.h`) |
| `s_rx` | DTCM | 512 B | target of the chip's receiver up to 120 MHz: 510 B a packet at most (RM 24.1), no length limit register |
| `s_link`, `s_pd`, `s_soft`, `s_tx`, `s_gc` | DTCM | 1.0 KB | messages, policy with the 32-message trace (384 B), decoder. Constant data at the start (`__constinit`): no constructor runs on this core |
| code | ITCM | 4.3 KB | interrupts, decoder (1.6 KB), `task()`, `pump()`, `ccPoll()`, `probe()` |
| code + strings | flash | 9 KB | `PdPolicy.cpp`, console, plug in and out: every ms, through the I-cache |

DMA2 ch8 and ch4 are shared with `Logic`: ch8 is its own only while it listens to I2C, ch4 only while the trigger is in use.
`UsbPd::lendDma()` moves the receiver to the other one. Both wanted on USB power: the second is refused.

### Capacitor creep model (V5F, `board/CreepLogic.h`, 12-22)

60 fitted units since 12-22 14:44 (`CreepFit.h`, generated). State 364 B in DTCM (`CapModel` `s_c`), 92 B of it kept over a reset in `.dtcmkeep` (units of 2.5 s and slower, upper 16 bits each). `s_netRx` (16 KB, `.dtcmfirst`, not zeroed) is first in DTCM: it keeps the window of `__global_pointer$` (0x800 past .data) away from the end of `.highcode`, where the linker made addresses gp-relative and then moved them out of reach ("truncated to fit").

Reader `board/CapRead.h` (12-22 06:39): ring of the last 32 model steps in DTCM (`CapModel` `s_rd`), so a reading can take OUT+ from 4 ms on both sides of its ends. No filter on the current. The low-pass and the step tracker are gone. Build: ITCM 78.5 %, DTCM 88.2 %.
Disturbed state watch (12-23): `board/Disturb`, `s_l` in DTCM, 72 B, no buffer: it takes the difference of the running totals `Acq` already keeps per channel. `task()` runs every pass from ITCM, 0.8 KB; message and console part in flash.

### S14 calibration and settings (EEPROM BL24C32, 4 KB, I2C4 0x50)

| EEPROM address | Size | What |
|---|---|---|
| 0x100 and 0x500 | 612 B + 16 B header each | calibration, copy 0 and copy 1 (`board/Cal`, `Store`) |
| 0x980 and 0x9C0 | 16 B + 16 B header each | user settings, copy 0 and copy 1 (`board/Settings`) |
| 0x900 and 0x940 | 16 B + 16 B header each | panel settings: theme, LED brightness, buzzer, fan (`board/PanelLink`, 12-21) |
| 0xA00 and 0xC20 | 514 B + 16 B header each | output voltage table, one point per 256 DAC codes (`Cal::s_vt`, `cal vt`) |
| 0xE40 and 0xEE0 | 140 B + 16 B header each | slow ADC readback line and table, one point per 0.262 V (`Cal::s_at`, `cal at`) |
| 0x400 and 0x800 | 140 B + 16 B header each | fast ADC readback table, one point per 0.262 V (`Cal::s_lt`, `cal lt`) |
| 0x4A0 and 0x8A0 | 48 B + 16 B header each (to 0x4DF and 0x8DF) | output capacitor model: 8 soaking branches up and down in nF and the capacitor in 10 nF (`Cal::s_ct`, `cal cap`) |
| 0x380 and 0x780 | 112 B + 16 B header each (55 points, the slot is full) | LOW zero fine table: 1 nA per zero-load point, from long means of the shown current up and down (`Cal::s_zf`, `cal zf`) |
| 0x000 and 0x080 | 112 B + 16 B header each | LOW zero arch table: sag and skew of each segment between zero-load points, 4 nA units (`Cal::s_za`, `cal za`) |
| 0x920 and 0x960 | 16 B + 16 B header each (slot full) | set at the front panel: voltage, limits, range, sense, discharge, short guard, trigger (`v5f/PanelUi` `s_sv`, 12-23) |
| 0xF80 and 0xFC0 | 48 B + 16 B header each (slot full) | front panel sweep, 12 steps of 4 B (`v5f/PanelUi` `s_swImg`, 12-23) |
| 0x4E0-0x4FF | 32 B, one page | S19 test area (`eeprom test`), was 0xFD0 up to 12-23: older firmware's `eeprom test` writes into the sweep. Free page of 32 B: 0x8E0 |
| 0x9A0, 0x9E0 | 32 B each | limits set by the PC (`PanelUi` Limits: longest discharge, VOLT:MAX, CURR:MAX, CURR:PROT and its delay, software auto-range; last byte since 12-24 "at the limit" and its delay, 0 in older records = Hold), two copies, since 12-23 |

The seven calibration records are one set: the tables are written first, the calibration record last, with a mark in its `pad` (`Cal.cpp` `saveMark`). A save that was cut off is found at the next read and the whole old set is used.

RAM: `s_buf` 640 B (one record image), `Cal::s_d` 612 B, `Cal::s_vt` 514 B, `Cal::s_at` and `s_lt` 140 B each, `Cal::s_zf` 106 B, `Cal::s_za` 112 B, `Eeprom` and `Store` state about 200 B: DTCM about 1.5 KB.
Zero-load points: 43 of 64, closer from 2.4 to 5 V, 3.28 and 3.30 V on each side of the LOW jump (`zlPoints`, `cal pts`, 42 B cold table).

Code: about 2 KB hot (line maths, zero-load lookup, EEPROM and store steps) and about 8 KB cold (console, guided
steps, report text, boot load), marked `PA_COLD` (`include/pa_cold.h`): in flash since opt5 (rule 2).
### Web server: port 80, WebSockets, app update (net/Http, added 12-21)

| What | Where | Size | Note |
|---|---|---|---|
| `s_webRx` | V5FNET (shared SRAM) | 8 KB | 4 x 2 KB receive rings, one per port 80 connection (`CFG_WEB_SLOTS`, `CFG_WEB_RX`) |
| `s_webTx` | V5FNET | 16 KB | 4 x 4 KB send rings (`CFG_WEB_TX`) |
| `s_webWsTx` | V5FNET | 16 KB | lent to the one `/ws/stream` connection (`Net::setTx`), 2 PAS1 frames with their WebSocket headers |
| Connections, `/ws/scpi` sessions, update state | DTCM | +8.9 KB | 4 x connection (request line 128 B, frame decoder), 2 x SCPI session, WebUpdate (file list of 32, answer) |
| `s_io` (SharedSdIo) | V3F data | 8.1 KB | the request, the result and the 8 KB data buffer of one card operation (`CFG_WEB_IO_BYTES`); V5F reads and writes it by the turn rule (DUAL_CORE.md 0) |
| `s_work` | V3F data | 2.5 KB | FatW sector cache, 4 blocks and one zero block. On a 512 B line, so no block crosses a 64 KB line |
| `s_back` | V3F data | 0.5 KB | SdIo: a single block just written, read back to compare |
| lent send ring | V3F clip ring, last 64 KB (0x20155300) | 64 KB (`CFG_NET_LOAN`), borrowed | the app stream's bytes the PC has not confirmed, while no clip plays. V3F offers it in `SharedDisp.net_ring`, V5F says in `SharedLive.ring_used` that it has it; a clip waits until it is back (12-23) |
| upload pages | V3F clip ring | 2 x 64 KB, borrowed | file data taken from V5F and not yet on the card (`SdIo`, 12-23) |
| `s_away` | V3F data | 0.5 KB | SdCard: where the SD controller points between a transfer and a write. First in .bss. Never the buffer of a write: SdCard::write refuses its 64 KB page |
| HTTP, WebSocket, update, SHA-256 | ITCM | +12.9 KB | hot: called every pass. SHA-1, the request routes and the update steps that run once a request: `PA_COLD` |
| FatW, SdIo | V3F code | +9.8 KB | |

Review follow-up 12-21: ITCM +2.0 KB (block reads, store queue, stall
limits, card wait), DTCM +0.2 KB (per-connection wait and stall state, queue of 6), V3F code +0.2 KB, `s_io` the same
8256 B (the new fields use its padding). No new buffer.

Clip upload 12-22 (`PUT /api/file/<NAME>.PAV`): no new buffer, it streams through `s_webRx` and `s_io`. Whole image after it: ITCM
103,048 B (78.6 %), V5F flash 210,864 B (80.4 %), V3F code unchanged. With the read-back and the SD fix (FP.33): ITCM 103,272 B (78.8 %), V5F flash 211,188 B (80.6 %), V3F code 34,188 B (52.2 %). Intro at power-on (FP.38): no new buffer, images V3F 36,096 B, V5F 211,456 B.

V5FNET: the CPU only touches these rings (the Ethernet DMA reads `s_ethTx`), so the zero-wait DTCM is not needed, and
DTCM had 41 KB left. The V3F data region lost the same 40 KB (V3F RAM now ends at 0x20175D00).

### Front panel screens (v5f/PanelUi, display/PanelScreen, 12-22)

| What | Where | Size | Note |
|---|---|---|---|
| `SharedUi` (`include/shared_ui.hpp`) | V3F data | see `size_budget` | state from V5F to the display by seqlock, commands back through a ring of 8 |
| `s_win`, `s_full` (CapModel) | DTCM | 352 B | the 100 ms window being summed and the closed one |
| `PanelUi`, `takeWindow` | ITCM | about 4 KB | every pass. Key actions and console: `PA_COLD` |
| `s_fast`, `s_mid`, `s_slow` (PanelData) | V3F data | 8.4 KB | readings: 20 x 0.1 s, 100 x 0.2 s, 240 x 2.5 s, 24 B a point (12-27) |
| `s_curve`, `s_item`, `s_was`, `s_pool` | V3F data | 9.6 KB | what is drawn now, so only changes go to the display |
| `s_f200`, `s_f2s`, `s_f20s` (PanelData) | V3F data | 11.4 KB | graph windows 200 ms, 2 s, 20 s from the 1 ms steps: 200 x 1 ms, 250 x 8 ms, 200 x 100 ms, lowest and highest single reading and mean, 18 B a point (12-29). |
| `s_new` (PanelScreen) | V3F data | 1.1 KB | the new graph line, compared with the drawn one (12-23) |
| `SharedUi::ms`, `SharedUi::disp` | V3F data | 1 KB | 64 of the measurement's 1 ms steps from V5F, one writer, 16 B each: mean, lowest and highest single reading (12-29); frame times back, for `lcd te` (12-23) |
| `.flashcode` (V3F) | V3F flash | | new in the V3F script: `PA_COLD` code runs from flash without a cache, key presses and the start only |

Whole build 12-22 with it: ITCM 82.5 %, DTCM 88.8 %, V5F flash 83.9 %, V3F code 84.1 %, V3F data 97.0 % (12.5 KB free),
V3F flash 49.9 %. V3F data: the stack goes into the free space, its deepest call chain is 0.9 KB (from the code, 12-22). Need room there: `s_mid` first (7.2 KB).

Whole build 12-23, display at the panel's refresh (60 Hz): ITCM 101,540 B (77.5 %, +212 B), DTCM 92.6 %, V3F code 57,040 B (87.0 %, +1.5 KB),
V3F data 412,324 B (98.9 %, 4.4 KB free, +6.7 KB). Start-only SDK pin, bus and DMA setup code and the FAT32 volume check moved to `.flashcode`, on both cores.
V3F code over about 58.4 KB: the link fails with "relocation truncated to fit: R_RISCV_GPREL_I", long before the 92 % limit.
Before shortening the code is over 64 KB, so the linker takes its end for data near `gp`. Move start-only code to `PA_COLD`.

### V5F: S16 USB 3.0 (board/Usb)

| What | Where | Size | Note |
|---|---|---|---|
| ISRs, link handler, endpoint reset, stream task | ITCM | +2.5 KB (with Acq::view, Console::exec, dbgTee) | hot |
| Enumeration, descriptors, control requests, command channel, `usb`, init | flash (`PA_COLD`) | 3.9 KB | cold, from flash |
| `s_reply` | DTCM | 4 KB | 4 x 1 KB console text to the host, USBSS DMA reads |
| `s_hdr`, `s_cmdRx`, `s_ep0` | DTCM | 2.5 KB | frame header, one command packet, EP0 |
| Stream samples | none | 0 | the USB DMA reads `s_acqRx` and `s_acqFlags` in place |

Build 12-14 S16 against the S12 base: ITCM +2512 B, DTCM +6844 B, V5F flash image +6444 B.

### Space pass 12-23 (build on the tree of 12-23 05:11)

| Region | Before | After | Free after |
|---|---|---|---|
| ITCM, V5F code | 118,656 B (90.5 %) | 98,844 B (75.4 %) | 32,228 B |
| V5F flash image | 233,884 B (89.2 %) | 229,188 B (87.4 %) | 32,956 B |
| DTCM, V5F data | 233,876 B (89.5 %) | 241,540 B (92.4 %) | 19,836 B, the stack is in it |
| V3F code | 56,644 B (86.4 %) | 54,324 B (82.9 %) | 11,212 B |
| V3F data | 405,620 B (97.3 %) | the same | 11,148 B, the stack is in it |

With the CC mode and range change (TIM5) and the front panel code FP.47, tree of 12-23 07:58 (alone it is over the 92 % limit):

| Region | Before (CC mode, ranges) | With both | Free after |
|---|---|---|---|
| ITCM, V5F code | 120,784 B (92.2 %) | 101,328 B (77.3 %) | 29,744 B |
| V5F flash image | 236,864 B (90.4 %) | 234,008 B (89.3 %) | 28,136 B |
| DTCM, V5F data | 234,124 B (89.6 %) | 241,956 B (92.6 %) | 19,420 B, the stack is in it |
| V3F code | 56,644 B (86.4 %) | 55,516 B (84.7 %) | 10,020 B |
| V3F data | 405,620 B (97.3 %) | 405,644 B (97.3 %) | 11,124 B, the stack is in it |

Check of the page's site (net/HttpParse, in flash) and SD card taken out (v3f/SdCard), 12-23: ITCM 101,424 B (77.4 %), V5F flash 234,960 B (89.6 %), DTCM 242,100 B (92.6 %, 19,276 B for the stack), V3F code 55,852 B (85.2 %), V3F data unchanged.

Uploads written behind (v3f/SdIo, 12-23): no new buffer. Two pages of 64 KB, each a whole 64 KB of RAM, lie in the clip ring (`Play::ring()`) while no clip, panel file or card test has it. The page never holds the block `SdCard` parks its DMA on. V3F code 54,452 B (83.1 %, was 57,360 B: the FatW operations that run once per file are in flash), V3F data, ITCM and DTCM the same.

### V5F: logic lines in the sample stream (board/Logic, board/LogicTap.h, 12-23)

| What | Where | Size | Note |
|---|---|---|---|
| `s_raw[2]` | DTCM | 2 x 512 B | port words by DMA2 ch7, ch8: 256 frames, a half lands every 160 us |
| `s_lines` | ITCM, new section `.itcmdata` | 4 KB | four bits a pair for the 16384 frames of the acquisition ring. CPU only, written in 32-bit words, not zeroed. DTCM and V5FNET have no room |
| `s_logic` (`Usb`) | DTCM | 1 KB | the lines of the USB frame in flight: the USBSS DMA is only proven on DTCM |
| Interrupt, `Logic::task`, `Logic::stream` | ITCM | about 2.3 KB | 499 instructions a half for SPI and UART, 747 for I2C, no divide: every 160 us |
| `DIG:` commands, set-up, console | flash (`PA_COLD`) | about 0.8 KB | |

Cost: ITCM 6,460 B, DTCM 60 B (`log` holds 3 B a sample instead of 4, 2,048 B less), V5F flash 3,032 B. Whole build on the tree of 12-23 11:12 with the PC app's commands: ITCM 119,208 B (90.9 %), DTCM 14,620 B free, the stack is in it, V5F flash 260,768 B (66.3 % of 384 KB).

### V5F: logic port as a bus and as outputs (board/DigIo, net/ScpiDig, 12-28)

| What | Where | Size | Notes |
|---|---|---|---|
| Buffers | DTCM | none of its own | `s_raw` and `s_lines` of `Logic`: a bus and listening are never on together |
| DMA2 ch7, ch8 | | | SPI4, I2C2, USART6. ch8 is given back to USB-C at once when that asks |
| Code | flash | about 9 KB | commands, bus steps, UART queue: only while in use |
| Code | ITCM | about 100 B | `DigIo::task`: one look a pass, only while a bus is on |

### Space pass 12-27

| Region | Before | After |
|---|---|---|
| ITCM, V5F code | 120,844 B (92.2 %) | 116,008 B (88.5 %) |
| DTCM, V5F data | 254,460 B (97.4 %) | 251,476 B (96.2 %) |
| V5F flash image | 340,940 B (86.7 %) | 340316 B (86.5 %) |

Moved to flash: the panel's snapshot (`PanelUi` `state()`, `newReading()`, 10 a second), boot report, fault names, the slow converter's
values for `Sense`, start-only SDK calls, text tables of cold code. The screenshot's CRC table is 64 B on the V5F.

### Space pass 12-28

| Region | Before (0.1.15) | After |
|---|---|---|
| V3F image | 98,048 B | 91,648 B |
| V5F image | 357,632 B | 335,872 B |
| Update staging | 56 of 56 sectors | 53 of 56 |
| ITCM, V5F code | 124,068 B | 122,836 B |
| DTCM, V5F data | 260,008 B | 258,824 B |
| V3F code | 56,032 B | 51,564 B |
| V3F data | 415,708 B | 415,508 B |

- `.near` (both scripts): the variables most code uses, within one instruction of gp. `tools/near_data.py` writes the lists. Placement only.
- `tools/near_calls.py` runs between compiler and assembler. Cold code only: far calls to RAM go over one jump per function, register
  saves are a call, small tables nobody else reads lie in flash (V5F). RAM code stays as the compiler wrote it.
- V3F: `.text.unlikely` and the texts of `PanelScreen` are in flash. Nothing the update screen reaches: `tools/v3f_ram.py`, calls and data.

### Space pass 12-29

| Region | Before (0.1.75) | After |
|---|---|---|
| ITCM, V5F code | 127,076 B (97.0 %) | 120,700 B (92.1 %) |
| DTCM, V5F data | 260,776 B (99.8 %) | 258,576 B (98.9 %) |
| V5F image | 354,816 B | 355,072 B |

- Moved to flash, V5F: the panel's 10 ms step (`PanelUi` `step()`, `state()`, `newReading()`), the end of a 100 ms window (`CapModel` `windowOut()`),
  the poll of the Ethernet link (`phyPoll()`), the steps of the stream's waiting line that run once a chunk (`Spill`), the look at the USB-C lines
  (`ccPoll()`), the values for the display (`DisplayLink::publish()`), the capacitor model's start, a noisy block in `DisturbLogic`.
  All of it runs from the main loop, at most 1000 times a second, once the cache is on (`publish()` and `ccPoll()` also in the safe state of a failed start, without it). The checks on every pass are in ITCM.
- **What limits the flash is the update's staging area**: 56 sectors for both images. With V3F at 12 sectors the V5F image may have 360,448 B,
  before that its own 97 % limit of 357,580 B counts. Code moved from ITCM to flash does not make the image larger: it lies there either way.

### Space pass 01-01

| Region | Before (0.2.3) | After |
|---|---|---|
| V5F image | 357,364 B | 355,408 B, the guided calibration (about 11 KB) in it |
| ITCM, V5F code | 120,164 B | 122,056 B |
| Update staging | 56 of 56 sectors | 56 of 56. The display part must stay at 12: a unit on 0.2.1 takes no more |

- V5F: the printf texts lie folded in flash, the most common pairs of bytes as one. `tools/fmt_pack.py` does it between compiler and
  assembler, `Fmt::vformat` unfolds them as it reads. Written in the code as ever. Only a text that is a format and nothing else: a format
  that is no literal, or a literal that is not ASCII, stops the build. `test/fmt_pack_test.py`.
  `python tools/fmt_pack.py pairs <build dir>/main_v5f` writes the list of pairs anew when the texts have changed much.
- V5F: a run of instructions that cold code repeats stands once, `tools/outline.py`. Same instructions, order and registers, two jumps
  more. Each compile puts the runs back and compares with what the compiler wrote, `outline.py check` reads the image. 3.4 KB.
  After much new code: `PA_OUTLINE=<folder> pio run -e main_v5f`, then `python tools/outline.py learn <folder>`.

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
   Const data that code in ITCM reads (tables, switch tables) goes to DTCM, section `.dconst`, by itself (12-23): zero
   wait like ITCM (RM 1.2.1), and no table takes code room. A const array in a header is `inline constexpr`: plain
   `constexpr` gives every file that uses it a copy of its own.
   A request that runs only now and then but waits on every pass (`net/WebUpdate`): the request `PA_COLD`, its wait
   checked from ITCM (`waiting()`), so nothing in flash is polled (12-23).
   A `task()` that is idle nearly always keeps its check in ITCM and calls a `PA_COLD` function for the rest (12-24): the
   battery step, discharge, self-test, zero sweep, EEPROM and store steps, the start of the MCU's own ADCs, scans of the ADS1115,
   screenshot, panel link set-up and update, range holds by the comparators, a new connection, its request and its end, ARP,
   ping, UDP, and what is printed and logged after a protection has acted. Never moved: what runs with interrupts off.
   `python tools/irq_flash.py` finds flash code an interrupt or code with interrupts off can reach.
   `-msave-restore` (`tools/extra_flags.py`, list `SMALL`): only files without an interrupt, a sample, a range, a guard,
   a stream, USB, Ethernet or drawing.
3. **V5F data, DMA buffers, capture rings**: DTCM. Zero wait for the core, DMA can reach it.
   Exception (12-21): V5F buffers only the CPU touches and that are not timed may go to V5FNET (shared SRAM, 40 KB,
   `__attribute__((section(".v5fnet")))`), now the port 80 rings.
4. **V3F code and data**: the shared 512 KB. The V3F only runs the display.
   <!-- opt-v3f --> No screen copy: the display draws in bands into `s_band` (`CFG_LCD_BAND_PX`) and DMA sends
   them. A new screen is a scene function for `Frame::show`, never a buffer of its own.
5. **Data both cores touch**: the mailbox only (`include/shared_mailbox.hpp`, `DATA/DUAL_CORE.md` section 0).
6. **Fonts, images, help text**: the SD card, never an image. The battery types too: `BATT.TXT`,
   written by the app's card build, read into the clip ring when the battery page opens (68 B a type kept in V3F RAM).
7. **Calibration, settings, logs kept over power-off**: the EEPROM. No flash is free since 12-26: from 0x7A000 (`BOOT_APP_END`) on it is the
   firmware update's.
   Two copies of each record with a CRC32, map in section 2.
8. **A RAM buffer over 16 KB or a const table over 1 KB** needs an entry with its reason in `tools/size_budget.py`.
   The build fails without one.
9. **Limits**: the build fails over 97 % (owner 12-28, 94 and 92 before) of code RAM or an image's flash range on either core.
10. If code outgrows ITCM: first cold code to flash (rule 2), then DTCM as code (RM 1.2.1), never a bigger image
    without checking this table.

## 4. Open items

| # | What | Why it matters |
|---|---|---|
| 1 | <!-- opt-v3f --> Done in code 12-15: band drawing, two 30 KB buffers, no screen copy (`display/Frame`). [HW] `lcd screen anim`, `shot` | Frees 240 KB. `shot` sends one band per request; `tools/shot_rx.py` stitches |
| 2 | Done: I-cache on for flash, cold code in `.flashcode` | An update erases and writes flash while both images run: `flashOp` and the waits are in RAM, no interrupt reads the flash (`tools/isr_flash.py`, `irq_flash.py`, `v3f_ram.py`) |
| 3 | DBMODE: console `fw` prints it. The staged update needs DBMODE = 1 | Sets flash size (960 or 480 KB), speed and erase page size |
| 4 | V3F: 2 KB reserved plus what is free after .bss, 3.7 KB in all, 1.2 KB used by the deepest call chain (12-27, from the code). V5F: 2 KB, never measured | A stack overflow corrupts data silently. Needs a high-water check |
| 5 | <!-- opt-v3f --> Done 12-15: font pack 48 KB for the 46.6 KB file | A bigger FONTS.BIN loads as "file too big": raise `CFG_FONT_PACK_MAX` with it |

### Battery, sequence and the PC app's commands (V5F, added 12-22)

| What | Where | Size | Note |
|---|---|---|---|
| `s_items` (SourceMode) | DTCM | 5 KB | 256 sequence steps of 20 B (`CFG_SEQ_STEPS`), read by the ramp interrupt |
| `SourceMode::task` 0.2 KB (its step once per ms is `PA_COLD`, 12-24), `seqTick` 0.5 KB, the setpoint, stream and guard additions | ITCM | 2.9 KB | every pass, and TIM2 every 100 us while a sequence runs |
| `SeqLogic::kWave` | ITCM | 66 B | the sine, read in the interrupt: not cold data |
| `kCmds` | ITCM, `.itcm.const` | 2.5 KB, 2.9 KB less in DTCM | data RAM is short; read from RAM as before |
| SCPI line, module state | DTCM | 1.6 KB | `CFG_SCPI_LINE` 384: the 21 value curve |
| Handlers, `kPars`, clock and calibration text | flash, cold | +13 KB | run once a command |
| `net/CardOps`, restart, factory reset, fault log, limit count, supply (12-23) | flash, cold | +3 KB | the only parts on every pass: one test of `CardOps::active()` and of the restart flags, and `LimitCount` per current reading |
| `CcMark`, `CcTrim`: damping and limit correction in both modes (12-23) | ITCM, DTCM | 0.3 KB, 16 B | TIM5 every 25 us |
| Whole build 12-23, tree of 10:31 | | ITCM 85.5 %, DTCM 94.4 % (14,760 B free with the stack in it), V5F flash 65.4 % (limit 92 %) | worst single command 0.4 ms of a loop pass, a battery step 15 us once per ms [counted, not measured] |

`tools/extra_flags.py`: the files in `TEXT` keep their texts without padding (`-malign-data=natural`). A byte buffer that
DMA uses in one of them needs `alignas(4)`. The files in `SMALL` have their switches as compares (`-fno-jump-tables`).

### Firmware update (12-26)

| What | Where | Size | Note |
|---|---|---|---|
| `s_f`, `s_h`, `s_flag`, SHA-256, state (net/FwUpdate) | DTCM | 1.3 KB | head of FW.PAF, head of the state sector |
| answer of GET /api/fw | DTCM | 560 B | `CFG_FW_STATUS` |
| `s_table`, page buffer `s_page` (board/FwBoard) | ITCM, `.itcmdata` | 768 B | CPU only, whole words |
| `flashOp`, `FwUpdate::task`, waits | ITCM | 0.9 KB | nothing reads the flash during an erase or a page program: the V5F waits here, interrupts on |
| jobs, status, console | flash (`PA_COLD`) | about 9 KB | |
| `UpdateScreen::scene`, `updating()` | V3F code (RAM) | 0.8 KB | never `PA_COLD`: drawn while the V5F programs the flash |
| card buffer | V3F data, `s_io` | 0 | the web server's 8 KB, one flash sector |

### Graph, statistics and setup pages as in the app (V3F, 12-27)

| What | Where | Size | Note |
|---|---|---|---|
| `s_store` (PanelScreen) | V3F data | 5.8 KB | the drawn lines of three lanes and the one being made; `take()` swaps them, no copy |
| scale of a lane `axis()`, `part()`, statistics, setup rows and their tables | V3F flash (`PA_COLD_SEC`, `PA_COLD_DATA`) | | 10 a second. The scale of the next lane at every reading, in a frame of its own, or at once when a newest point leaves it. Never of all lanes in one frame: 2 ms each |
| `UiShare::Set`, the settings of the setup pages | SharedUi (V3F data) and DTCM | 0.1 KB each | |

Whole build after the size and speed pass (12-27): V3F code 54,752 B (83.5 %), V3F image 89,344 B, V3F data 414,676 B with the 2 KB stack in it, 2,092 B
free (`size_budget`). Stack: 3,744 B from .bss to its top, deepest call chain 1,184 B (disassembly of the image, all calls), 2.5 KB left.
**The update's staging area takes 56 sectors of 8 KB since 12-28 (53 before): V3F image up to 90,112 B with a V5F image up to 344,064 B** (`tools/image_pack.py` warns).
What keeps the V3F image small: no 64-bit library division (`div64.h`, 3 KB), no `Fmt` (1 KB), settings and names of the setup pages as tables
(`kPlain_`, `Rows`), nothing in `.data` that a start can set.
`display/Frame`: rectangles on the same panel rows go out side by side in pieces of 96 rows, so a frame follows the scan once. A list is made only
when the last band is on its way.
The byte loops of the toolchain's `memcpy` and `memset` run in V3F (9 and 6 cycles a byte): nothing big through them in a frame.

### The stream's waiting line (12-29)

| What | Where | Size | Note |
|---|---|---|---|
| spare chunk (`Services` `spare()`) | DTCM, `s_netStreamTx` | 0 | port 5026's own send ring, lent while nobody is on that port. CPU only: the card's DMA never gets it. The port takes it back first (`Spill::spareBack()`) |
| `s_at`, the place of each chunk on the card | DTCM | 256 B | |
| `SdTest`, console `fonts test` | V3F flash (cold), V3F data | 1.0 KB, 0.1 KB | writes only the line's part of the card, holds the clip ring meanwhile |

### The knob (V3F, added 12-27)

| What | Where | Size | Note |
|---|---|---|---|
| frame, questions, push, speed (`display/PanelScreen`) | V3F flash (`PA_COLD`, `PA_COLD_SEC`) | +6.5 KB | a key, a turn or a new list only (10 a second), never every pass or every frame |
| `put()`, `key()`, `faultName()` | moved from V3F code to V3F flash | | keys, a trip, a log row; makes room: V3F code 58,188 B, was 58,048 B |
| state | V3F data | under 0.1 KB | |
| `kOut`, `kBatt`, `battery()` in `v5f/PanelUi`, `ui hold` | V5F flash (cold) | 0.4 KB | ITCM +36 B, DTCM +24 B |

`PA_COLD_SEC` (`include/pa_cold.h`): in flash like `PA_COLD`, without the attribute "cold". A cold call on the only path of a hot function makes the compiler take the whole function for rare: slower code.
