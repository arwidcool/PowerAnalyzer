# OPT-V5F: memory pass on the main core

Branch `opt5-work` on base 0bf1378, merged with main 32b6b4e (S16 USB 3.0) before the work. Build only, not flashed.
`[V]` verified, `[I]` inferred, `[HW]` needs the board.

## Result

| Region | Before (32b6b4e) | After | Target |
|---|---|---|---|
| V5F ITCM | 95060 B, 72.5 % | **43336 B, 33.1 %** | at most 50 % |
| V5F DTCM | 117596 B, 44.9 % | **117596 B, 44.9 %** | at most 45 % |
| V5F flash image | 99752 B, 38.1 % | 102748 B, 39.2 % (58652 B of it runs there) | at most 60 % |
| V3F code RAM | 16492 B, 25.2 % | unchanged | not in scope |
| V3F data RAM | 380076 B, 83.0 % | unchanged | V3F agent (screen copy) |
| Shared SRAM | 397620 B, 75.8 % | unchanged | V3F agent (screen copy) |
| V3F flash image | 17376 B, 13.3 % | unchanged | |

ITCM frees 51.7 KB. Build: both cores SUCCESS, `fw_rules: clean`, `Memory: PASS, both cores`, zero warnings.
Host tests PASS. `test_soak_v5f` (same V5F linker script) links. [V]

Over 60 %: V3F data and shared SRAM (the 300 KB screen copy, V3F agent), and the fixed 768 B mailbox + retain block
(564 B, sized by hand).

## What moved where

| Step | Commit | ITCM after |
|---|---|---|
| `.flashcode` output section, I-cache on, one `PA_COLD` | f9244c0 | 80472 B |
| Console handlers, begin/verify, report/print code cold, console tables and all strings to flash | b7aa38c | 48448 B |
| haltSafe, recheck, Ladder::kSteps, console-only library code to flash | 6ca1603 | 43336 B |
| Shorter help lines | 82b9837 | 43336 B (flash -176 B) |
| MEMORY_MAP | 2d26933 | |

- **Linker** (`ldscripts/CH32H417_v5f_shared.ld`, block "opt5"): `.flashcode` in FLASH, VMA = LMA, before `.highcode`
  so it wins the match. It takes `.text.cold*`, `.text.unlikely*`, `.rodata.cold*`, every string literal
  (`.rodata.str1.*`, `.rodata.*.str1.*`), libgcc `_udivdi3`/`_umoddi3`, newlib `strtol`/`strtoul`/`atoi`/`_ctype_`,
  `SystemAndCoreClockUpdate`, `RCC_GetClocksFreq`. S16's `.flashtext`/`.flashrodata` lines are gone.
- **One cold macro**: `include/pa_cold.h` has `PA_COLD` (noinline, cold, `.text.cold`) and `PA_COLD_DATA`
  (`.rodata.cold.data`), empty on MSVC. `include/sections.h` removed (Usb.cpp includes pa_cold.h). UsbPd `PD_COLD`
  replaced. No `__attribute__((cold))` was left in S14 code.
- **Marked cold** (81 + 6 definitions): every `cmd*` console handler, every rung `begin()`/`verify()`, report, print,
  help, ladder header/footer and recheck, `App::haltSafe`, `Console::add`, `Fault::begin`, debug UART begin.
  Console `Cmd` tables and `Ladder::kSteps` are `PA_COLD_DATA`.
- **Mis-marking fixed** (they were `PA_COLD` but run on every main-loop pass): `Logic::task`, `PanelLink::task`,
  `schedule`, `txIdle`, `Store::task`, Cal `capTask`, `Eeprom::consoleTask`, UsbPd `ccPoll` (1 ms), `timers`,
  `ppsKeepAlive`. Back in ITCM.
- **Guard**: `tools/size_budget.py` prints the `.flashcode` size and fails the build if an IRQ handler or a
  `task()` is in flash.
- **Kept hot**: all ISRs, every `task()`, Acq, RangeCmp, Protect, OutCurrent, Ovp, Spi2/I2c4/DMA paths, Fault::raise,
  fault table, `Debug::printf`, Fmt, fixmath, `__divdi3` (Acq::takeCurrent), UsbPd interrupt side and `header()`.
- **Not touched**: `src/v3f/`, `src/display/`, `src/shared/`, `Vio.cpp`, `Fmt.cpp` (all in the V3F image too),
  `ldscripts/CH32H417_v3f_shared.ld`.

Calls from ITCM into flash, from the disassembly after the last build [V]: only boot (`main`, `loop` to
`App::begin`/`haltSafe`, `Ladder::start`), console dispatch, and event branches (UsbPd attach/detach/messages,
PanelLink frame parse and send, Store record steps, Usb `coldTask` on an event, Logic pulse end, ADC console
callbacks). None per frame, none from an interrupt.

## I-cache decision: on, flash range only

**Superseded on the bench (F28, 12-15):** both CSRs below trap as illegal instructions on the V5F (mcause 2,
mtval 0xbd079073 then 0xbc279073), which locked the core up and reset the chip in a loop. `icacheOn()` is removed;
cold code runs from flash uncached. Boot 23 rungs PASS in 38.9 ms at 400/200. The table below is history.

| Fact | Source |
|---|---|
| CSR 0xBC2 CACHE_STRTG_CTLR, reset 0x0F000003: bit 1 `ic_disable` = 1 (off), bits 27:24 range enables | RM 4.2.3.9 [V] |
| bit 24 `ic_code_strtg` = 0x00000000-0x1FFFFFFF (the flash), bit 25 `ic_sram_strtg` = 0x2xxxxxxx | RM 4.2.3.9 [V] |
| CSR 0xBD0 OPCACHE_CTLR: opcode 00 = I-cache invalidate, bit 2 index or address mode | RM 4.2.3.15 [V] |
| 32 KB, 2 ways (MEMINFO 0x12220030) | RM 4.2.3.16, DS 1.4.1 [V] |
| No D-cache on V5F | RM 4.2.3.9, DUAL_CORE.md [V] |
| PMP cache override 0 at reset, the startup sets no PMP | RM 4.2.3.10, startup source [V] |
| WCH's V5F startup writes 0xBC0, 0xBC1, 0x804, never 0xBC2 or 0xBD0 | `startup_ch32h417_v5f.S` [V] |
| Flash wait states: V3F SystemInit sets SCK_CFG = 01 (HCLK/2) at HCLK 100 MHz, RM: 01 for HCLK <= 150 MHz | system_ch32h417.c (v3f), RM 46.4.1 [V] |
| No flash erase or program in either image (settings and cal in the BL24C32 EEPROM) | source grep [V] |

`main()` (src/system/Arduino_h417.cpp, block "opt5") first invalidates by index over 16 KB in 32-byte steps, then
writes 0xBC2 = 0x01000000 (flash range only, cache on), then `fence.i`. ITCM, DTCM and shared SRAM stay uncached,
so nothing DMA or the V3F writes can be stale. V5F does not touch the flash wait states (the V3F owns them; the
setting is right).

Open points:
- The RM does not say whether reset clears the cache, nor the exact index format of 0xBD0. [I] The index loop
  covers the 32-byte-line reading. If a stale line ever survived a reflash, cold code would misbehave after a flash:
  the bench check below covers it.
- Enhanced read mode (FLASH_ACTLR EHMOD, RM 46.3) is left off: it must be exited before any erase and before stop
  mode, and the cache makes it unneeded.
- S16's risk "cold code stalls during a flash erase": nothing erases the internal flash today [V]. A future flash
  log must not run flash code during an erase (MEMORY_MAP open item 2).

## Acquisition rings: kept

`s_acqRx`/`s_acqTx` stay 16384 frames (32 KB each); acquisition code unchanged.
- Reader: skips ahead past 16384 - 512 - 4 - 2048 = 13820 frames behind = 17.3 ms at 800 kSPS. At 8192 frames:
  5628 frames = 7.0 ms.
- USB stream (S16) sends 2048-frame blocks straight from the rings and arms one only with 4096 frames (5.1 ms)
  left before overwrite. At 16384: a block can be armed up to 10240 frames (12.8 ms) after it was written.
  At 8192: only 2048 frames (2.6 ms). A host stall over that loses frames.
- `s_acqTx` cannot shrink alone: the reader reads each frame's channel back from it (Acq.cpp `chOf(s_acqTx[...])`).
DTCM stays 44.9 %, with 141 KB free for an Ethernet stack. Moving console buffers (`s_acqLog`, `s_reply`) to the
shared SRAM would need the V3F script: not done.

## Room for Ethernet + TCP/IP + HTTP

ITCM 86 KB free: the hot part of a MAC driver and the IP fast path. Stack, HTTP and page code go `PA_COLD` (flash,
156 KB free in the image range). Buffers and descriptors in DTCM (141 KB free).

## Checks

| Item | State |
|---|---|
| Both cores build, fw_rules clean, Memory PASS, no warnings | [V] |
| Host tests | [V] PASS |
| No IRQ handler or `task()` in flash | [V] build guard |
| Hot-to-flash calls only on boot, console and events | [V] disassembly |
| No DMA reads a string literal (all DMA sources are RAM buffers) | [V] source grep |
| Console command names and arguments unchanged, faults and protection unchanged | [V] source diff |
| I-cache actually on, cold code runs | [HW] |

## Bench checks after the first flash

1. Boot: `BOOT PASS` within 15 s, boot table time no worse than F27.
2. `ver`, `help`, `check`, `faults`: same output, quick.
3. Flash a second build with a different git hash, then `ver`: shows the new hash (no stale cache lines).
4. Optional: read CSR 0xBC2 with the debugger, expect 0x01000001.
5. `acq start`, `acq stats` for a few seconds: no slips, no gaps, same as before.
6. `pd`, `panel`, `usb`: same states as before the pass.

STATUS: DONE
