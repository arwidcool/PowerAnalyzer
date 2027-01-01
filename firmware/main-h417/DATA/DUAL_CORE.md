# CH32H417: two cores, two images

The CH32H417 has two independent RISC-V cores. Each runs an image of its own, built by a PlatformIO environment of its own.

| | Core 0, V3F | Core 1, V5F |
|---|---|---|
| Role | Boots first, always | Held until V3F wakes it |
| Clock here | 200 MHz | 400 MHz |
| `mhartid` | 0 | 1 |
| Interrupt nesting | 2 levels | 8 levels |
| Memory of its own | None, it uses the shared SRAM | 128 KB ITCM, 256 KB DTCM |
| Image in flash | 0x02100 to 0x1FFFF, behind the update loader and its record | 0x20000 to 0x79FFF |

RM is the CH32H417 reference manual, DS its datasheet, both from WCH. `[V]` verified, `[I]` inferred.
Sizes and placement: [MEMORY_MAP.md](MEMORY_MAP.md). Building and programming: [README](../README.md).

## 0. How this project uses the cores

| Core | Clock | Image | Owns |
|---|---|---|---|
| V5F, main | 400 MHz (SYSCLK through HPRE) | `src/v5f/`, `src/board/`, `src/system/`, flash 0x20000, code in ITCM | boot ladder, every board module, protection, OVP, setpoints, source enable, ranges, ADC, DAC, charge pump, pump monitor, faults, console (UART7), Retain, SelfTest |
| V3F | 200 MHz (HCLK) | `src/v3f/`, `src/display/`, flash 0x02100, code at 0x20100000 | SystemInit and the clock tree, VIO18, the wake, then the display (Panel, LcdBus FMC DMA) and the SD font load (SdCard, Fat32, SdFonts) |

All peripherals and DMA run on HCLK, 200 MHz (RM 3.3.1 Figure 3-2). The envs `main_v3f_100` and `main_v5f_100` build it with 100 MHz. On V5F `SystemCoreClock` is 400 MHz, so every
peripheral divider uses `CFG_HCLK_HZ`, never `SystemCoreClock`. The `clock` rung fails if either is wrong.

**Boot order.** V3F: `__libc_init_array`, `SystemInit`, VIO18, mailbox cleared, TIM7 tick, panel and SD pins,
`magic`, `NVIC_WakeUp_V5F`. Then V3F starts the panel and the font load and runs its display loop, one pass per
1 ms tick with `__WFI()` between. V5F: its tick (SysTick0 at HCLK), console, then the ladder. The `v3f` rung checks
the mailbox magic and that the V3F beat moves.

**Shared registers.** RCC, GPIO CFGxR, AFIO and EXTI are read-modify-write registers both cores can reach. V3F
does all its writes to them before the wake. After the wake V3F writes only its own peripherals (FMC, SDMMC, TIM7,
DMA2 channel 1) and atomic registers (BSHR, BCR, write-1-to-clear flags).

**Interrupts.** The first core that enables a line owns it (PFIC_IALLOCR, section 3.3). V3F enables TIM7,
DMA2_Channel1 (the display) and SDMMC, all before the wake. V5F enables everything else. EXTI15_8 carries both TE (PD8, line 8,
display) and RDY_AD (PA9, line 9, ADC), plus the range trip on `MCU_OVERWRITE_MOS` (PA11, line 11), so V5F owns it and counts TE into `g_mailbox.te`.

**Mailbox** (`include/shared_mailbox.hpp`, 256 B at 0x2017FF00, NOLOAD in both scripts). Every field has one writer.

| Part | Writer | What |
|---|---|---|
| `magic`, `v3f_wake_ms` | V3F, before the wake | V5F refuses a mailbox without `CFG_MBOX_MAGIC` |
| `v5f_ready`, `v5f_hclk_hz`, `te` | V5F | ready flag, clock, TE edge count |
| `live` | V5F, every 16 ms | output, current, setpoint, limit, input, faults, range. Seqlock |
| `req` | V5F | display requests from the console (`lcd`, `shot`) |
| `disp` | V3F | beat, font status, SD state, panel state, frame buffer address, screen list, request ack |
| `keys` | V5F | panel link state and a ring of 8 key, encoder and power-key events (`wr` counts up, V3F keeps its own read count). |
| `disp.sd_io` | V3F, at start | address of `SharedSdIo` in V3F RAM: the web server's card operations and their queue |

**Seqlock.** V5F writes `seq` odd, fence, the fields, fence, `seq` even. V3F copies once per frame and keeps the copy
only if `seq` was even and unchanged. A torn copy is dropped; the next frame reads again. No retry loop.

**Requests.** V5F writes the request, fences, then bumps `req.seq`. V3F answers with `ack` then `ack_seq = seq`.
V5F checks the ack on its task pass and gives up after `CFG_REQ_TIMEOUT_MS`.

**Web card I/O** (`v3f/SdIo`, `v5f/WebCard`, `net/WebStore`). The card stays V3F's: it owns SDMMC, its
interrupt and its DMA, the fonts, the clips and the panel file, and moving that to V5F would split one controller
between two cores. V5F's web server posts one file operation at a time (stat, read, create, append, remove, move,
mkdir, rmdir, list; root or `UPD`) in `SharedSdIo`. Turns: while `ack == seq` the request fields and the 8 KB `buf` are
V5F's; it writes them, fences, bumps `seq`. Then they are V3F's until it writes `res`, `size`, `got`, fences and sets
`ack = seq`. V3F runs the operation with `v3f/FatW` once per loop pass (a block transfer per step, the SDMMC
interrupt wakes the loop), and only while no other card user runs (fonts loaded, no clip, no panel file, no card
test); those refuse to start while `SdIo::busy()`, and a panel file request that comes then waits (no busy answer)
and goes first after it. While a request waits, V3F sets `state` = queued and `why` = the card user (clip, fonts,
panel file, test, card not ready); running: `state` = running. V5F looks at most every `CFG_WEB_IO_POLL_US` (200 us).
Waiting is no error: V5F gives up only when V3F never even queues it (`CFG_WEB_IO_TIMEOUT_MS`, 5 s) or one operation
runs `CFG_WEB_IO_RUN_MS` (20 s); the next request then waits for the late ack. V5F may take back a queued request
(`cancel` = its `seq`); V3F answers it Cancelled without running it. `cards` counts card arrivals (the web update
boot check runs again).  A V3F restart clears the block; V5F takes over its `ack`.
An append with `off` != 0 (bytes of the file still to come) may be answered before it is on the card: V3F copies it into
a page and writes the pages in order. Any other request, and an append with `off` 0, is answered after all pages are on the
card. A page that fails is the answer of the next append.

**Front panel screens** (`include/shared_ui.hpp`, `v5f/PanelUi`, `display/PanelScreen`). `SharedUi` lies in V3F's
RAM, its address in `disp.ui`. `st` (V5F to V3F, seqlock): readings, totals, faults, settings. `cmd` (V3F to V5F, ring of 8):
what a key press asks for. V5F takes commands every `CFG_UI_STEP_MS` and runs them through the same `ScpiDev` functions as the
PC, so both follow one set of limits; the reason of a refused one comes back in `st.note`. A reading is the plain mean of all
samples of 100 ms (`CapModel::takeWindow`). V3F only averages and draws them.

**No waits on shared SRAM.** Neither core polls the mailbox in a loop. V3F reads it once per tick, V5F at most every
`CFG_DISPLAY_POLL_MS`. A tight poll here starved the other core and the debugger once.

**V5F is locked out of 0x60000000 to 0xDFFFFFFF**. That range
is the external memory controller (FMC); only V3F uses it, for the display at 0x60000000. V5F reached into it on its own while
it ran the capacitor model, whose registers hold 0x80000000: the unused NAND bank, at its reset timing 0xFCFCFCFC (RM 40.6).
Each hit held the display's bus for 15.8 us and took 2 bytes out of its transfer, 1 pixel per model step, so the picture leaned.
Counted at the WRX pin [V]: 28 to 48 of 30720 pulses lost, 0 with the range blocked, the same count and stall from one
deliberate read of 0x80000000. A read of 0xC0000000 (unused SDRAM bank) freezes the chip until a rescue [V]. How the core gets
there, a speculative load or fetch, is not known [I]. The block is PMP, locked, set in the start-up call in
`v5f/runctl_v5f.S`; `ver` prints it as read back (PMP 008F888F). A real access from V5F is now a logged fault. Never use FMC, QSPI
or any other device in that range from V5F. Checked by `tools/fw_rules.py` ([pmp]).

**Lost core.** V5F raises `FAULT_V3F_LOST` when the beat stops for `CFG_V3F_LOST_MS`, and `FAULT_FONTS` when the
font load fails. The output keeps working: protection never depends on V3F.

**Watchdog** (`board/Watchdog`). V5F alone feeds the chip's independent watchdog, once per ms at the end of a main loop
pass. Its reset is a system reset (RM 3.2.2): both cores start in the loader, so no core ever runs the other's image. V3F never
feeds it and is not watched by it: a held V3F leaves the output on and raises `FAULT_V3F_LOST`. V3F alone cannot be started again: its
reset entry is the loader, which switches the output off, and the RM names no reset of one core. A `reboot` brings it back. Both cores set
IWDG_STOP in CSR 0x7C0, so the debugger can halt either one.

**Memory.** No D-cache on V5F (RM 4.2.3.9), so the fence is all the ordering needed. RETAIN (0x2017FD00, 496 B) is
`.noinit` in the V5F script and reserved in the V3F script. The V3F frame buffer and the 64 KB font buffer are in
V3F data RAM, which DMA reaches.

**Update loader.** The chip boots `src/loader` at flash 0. It checks both images against the record at 0x2000 and
jumps to the V3F image at 0x2100 (`include/boot_map.h`). V5F waits in an ITCM loop until V3F wakes it at 0x20000.

## 1. Which core boots

At reset only V3F runs. V5F waits until a running core writes its start address to `PFIC_WAKEIP1` (RM 4.7.5.52) and sets the wake
bit in `NVIC->SCTLR`. `NVIC_WakeUp_V5F(addr)` does both. No option byte or register turns this round. So V3F starts the clocks and
wakes V5F. Which core decides what after that is up to the software: here it is V5F.

## 2. Memory both cores reach

```
CODE   0x00000000   960 KB   flash, slow: code is copied to RAM and runs there
ITCM   0x200A0000   128 KB   V5F code, no wait
DTCM   0x200C0000   256 KB   V5F data, no wait
SRAM   0x20100000   512 KB   shared, no wait at HCLK for both cores
```

- V3F reaches ITCM and DTCM with 2 HCLK cycles (RM 4.1.1), DMA too. V5F can close them in its CSR `MEMARY_CFGR` (0xBC5, RM 4.2.3.12).
  It stays at its reset value, all open.
- A variable is shared only when both linker scripts place it at the same address. `g_mailbox` is the only one: section `.mailbox`,
  0x2017FF00, in both scripts.
- PlatformIO's RAM and flash bars do not know the two cores. `board_upload.maximum_size` and `maximum_ram_size` in `platformio.ini`
  hold what each script gives its core.

## 3. Peripherals and interrupts

**Registers.** Every peripheral sits on one bus that both cores reach (RM 1, Figure 1-1-1). Nothing in the chip stops two cores from
writing the same register. The firmware keeps one owner for each, see section 0. The chip's semaphores (HSEM) and its message
channels (IPC) are not used.

**Interrupts.** IRQ 0 to 31 exist once in each core: SysTick, IPC, HSEM, faults. IRQ 32 and up are single lines. The core that enables
one first gets it, and `PFIC_IALLOCRx` notes that (RM 4.7.5.45). The other core never sees it, and the chip gives no warning. Priorities,
enable and pending bits are separate in each core.

## 4. C++ on both cores

C++17 without RTTI, exceptions, thread-safe statics and `atexit` (`-fno-rtti -fno-exceptions -fno-threadsafe-statics
-fno-use-cxa-atexit`). Interrupt handlers in a `.cpp` file are `extern "C"`: the start-up code names them by their C name.
