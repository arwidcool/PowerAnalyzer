# CH32H417 Dual-Core Guide (V3F + V5F, C++)

This project targets the **WCH CH32H417** (package `QEU6`), an interconnect
MCU built around **two independent RISC-V cores on one die**:

| | Core 0 - "V3F" | Core 1 - "V5F" |
|---|---|---|
| ISA name | QingKe RISC-V3F | QingKe RISC-V5F |
| Pipeline | in-order, single-issue, 3-stage | out-of-order, dual-issue superscalar |
| Max clock | 80-100 MHz class | up to 128 MHz (400 MHz PLL config in this project) |
| Role in silicon | **always boots first** | **held until released by the other core** |
| `mhartid` | `0` | `1` |
| Interrupt nesting | 2 levels | 8 levels |
| Private tightly-coupled RAM | none (uses shared SRAM) | 128 KB ITCM + 256 KB DTCM |
| Own flash region | `0x00002100` - `0x0001FFFF` (update loader and image record below it) | `0x00020000` - `0x0007FFFF` (384 KB) |
| Zero-wait code+rodata ceiling | 128 KB (`RAM_CODE`, carved from its own SRAM share) | 128 KB (`RAM_CODE` = ITCM, physical hardware max) |

Both cores run **completely separate firmware images** built from **separate
PlatformIO environments**. There is no single "the firmware" for this chip -
there are two, and normally both must be programmed for the board to behave
correctly.

Everything below was derived directly from `datasheets/CH32H417RM.md`
(chapters 1 and 4, and the PFIC/HSEM register descriptions) and the
WCH-maintained PlatformIO `ch32v` platform (`~/.platformio/platforms/ch32v`
and `~/.platformio/packages/framework-wch-noneos-sdk`), which ships CH32H417
board definitions and a working dual-core example
(`examples/blinky-none-os-h41x-dual`). An earlier pass through this doc also
drew on WCH's own vendor example firmware, which used to sit in this
project's `EVT/EXAM/` folder; that folder has since been deleted from the
project (not by anything in this repo's build or tooling), so those
examples are no longer available locally to re-check against - the PFIC/HSEM/
RCC claims below are instead cited directly against the RM and against the
still-installed PlatformIO framework package, which is what actually gets
compiled anyway.

## 0. How this project uses the cores (owner, 2026-12-14)

The rest of this guide is the general study of the chip. This section is what the PowerAnalyzer firmware does.

| Core | Clock | Image | Owns |
|---|---|---|---|
| V5F, main | 400 MHz (SYSCLK through HPRE) | `src/v5f/`, `src/board/`, `src/system/`, flash 0x20000, code in ITCM | boot ladder, every board module, protection, OVP, setpoints, source enable, ranges, ADC, DAC, charge pump, pump monitor, faults, console (UART7), Retain, SelfTest |
| V3F | 100 MHz (HCLK, FPRE /4) | `src/v3f/`, `src/display/`, flash 0x00000, code at 0x20100000 | SystemInit and the clock tree, VIO18, the wake, then the display (Panel, LcdBus FMC DMA) and the SD font load (SdCard, Fat32, SdFonts) |

All peripherals and DMA run on HCLK 100 MHz (RM 3.3.1 Figure 3-2). On V5F `SystemCoreClock` is 400 MHz, so every
peripheral divider uses `CFG_HCLK_HZ`, never `SystemCoreClock`. The `clock` rung fails if either is wrong.

**Boot order.** V3F: `__libc_init_array`, `SystemInit`, VIO18, mailbox cleared, TIM7 tick, panel and SD pins,
`magic`, `NVIC_WakeUp_V5F`. Then V3F starts the panel and the font load and runs its display loop, one pass per
1 ms tick with `__WFI()` between. V5F: its tick (SysTick0 at HCLK), console, then the ladder. The `v3f` rung checks
the mailbox magic and that the V3F beat moves.

**Shared registers.** RCC, GPIO CFGxR, AFIO and EXTI are read-modify-write registers both cores can reach. V3F
does all its writes to them before the wake. After the wake V3F writes only its own peripherals (FMC, SDMMC, TIM7,
DMA2 channel 1) and atomic registers (BSHR, BCR, write-1-to-clear flags).

**Interrupts.** The first core that enables a line owns it (PFIC_IALLOCR, section 3.3). V3F enables TIM7,
DMA2_Channel1 (the display, own controller since F27) and SDMMC, all before the wake. V5F enables everything else. EXTI15_8 carries both TE (PD8, line 8,
display) and RDY_AD (PA9, line 9, ADC), plus the range trip on `MCU_OVERWRITE_MOS` (PA11, line 11, F20), so V5F owns it and counts TE into `g_mailbox.te`.

**Mailbox** (`include/shared_mailbox.hpp`, 256 B at 0x2017FF00, NOLOAD in both scripts). Every field has one writer.

| Part | Writer | What |
|---|---|---|
| `magic`, `v3f_wake_ms` | V3F, before the wake | V5F refuses a mailbox without `CFG_MBOX_MAGIC` |
| `v5f_ready`, `v5f_hclk_hz`, `te` | V5F | ready flag, clock, TE edge count |
| `live` | V5F, every 16 ms | output, current, setpoint, limit, input, faults, range. Seqlock |
| `req` | V5F | display requests from the console (`lcd`, `shot`) |
| `disp` | V3F | beat, font status, SD state, panel state, frame buffer address, screen list, request ack |
| `keys` | V5F | S17: panel link state and a ring of 8 key, encoder and power-key events (`wr` counts up, V3F keeps its own read count). Layout version "PA55" |
| `disp.sd_io` | V3F, at start | address of `SharedSdIo` in V3F RAM: the web server's card operations (12-21, layout "PA59": queue state, cancel, card count) |

**Seqlock.** V5F writes `seq` odd, fence, the fields, fence, `seq` even. V3F copies once per frame and keeps the copy
only if `seq` was even and unchanged. A torn copy is dropped; the next frame reads again. No retry loop.

**Requests.** V5F writes the request, fences, then bumps `req.seq`. V3F answers with `ack` then `ack_seq = seq`.
V5F checks the ack on its task pass and gives up after `CFG_REQ_TIMEOUT_MS`.

**Web card I/O** (12-21, `v3f/SdIo`, `v5f/WebCard`, `net/WebStore`). The card stays V3F's: it owns SDMMC, its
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
boot check runs again). Layout "PA59". A V3F restart clears the block; V5F takes over its `ack`.
An append with `off` != 0 (bytes of the file still to come) may be answered before it is on the card (12-23): V3F copies it into
a page and writes the pages in order. Any other request, and an append with `off` 0, is answered after all pages are on the
card. A page that fails is the answer of the next append.

**Front panel screens** (12-22, `include/shared_ui.hpp`, `v5f/PanelUi`, `display/PanelScreen`). `SharedUi` lies in V3F's
RAM, its address in `disp.ui`. `st` (V5F to V3F, seqlock): readings, totals, faults, settings. `cmd` (V3F to V5F, ring of 8):
what a key press asks for. V5F takes commands every `CFG_UI_STEP_MS` and runs them through the same `ScpiDev` functions as the
PC, so both follow one set of limits; the reason of a refused one comes back in `st.note`. A reading is the plain mean of all
samples of 100 ms (`CapModel::takeWindow`). V3F only averages and draws them.

**No waits on shared SRAM.** Neither core polls the mailbox in a loop. V3F reads it once per tick, V5F at most every
`CFG_DISPLAY_POLL_MS`. A tight poll here starved the other core and the debugger once.

**V5F is locked out of 0x60000000 to 0xDFFFFFFF** (owner 12-22: "The display needs to always run correctly."). That range
is the external memory controller (FMC); only V3F uses it, for the display at 0x60000000. V5F reached into it on its own while
it ran the capacitor model, whose registers hold 0x80000000: the unused NAND bank, at its reset timing 0xFCFCFCFC (RM 40.6).
Each hit held the display's bus for 15.8 us and took 2 bytes out of its transfer, 1 pixel per model step, so the picture leaned.
Counted at the WRX pin [V]: 28 to 48 of 30720 pulses lost, 0 with the range blocked, the same count and stall from one
deliberate read of 0x80000000. A read of 0xC0000000 (unused SDRAM bank) freezes the chip until a rescue [V]. How the core gets
there, a speculative load or fetch, is not known [I]. The block is PMP, locked, set in the start-up call in
`v5f/runctl_v5f.S`; `ver` prints it as read back (PMP 008F888F). A real access from V5F is now a logged fault. Never use FMC, QSPI
or any other device in that range from V5F. Checked by `tools/fw_rules.py` ([pmp]).
The model's own copy moved from RETAIN to DTCM (`.dtcmkeep`) the same day; that was not the cause. Every new V5F build still gets
a look at the display (`lcd screen home`, straight lines, model on) before it counts as good.

**Lost core.** V5F raises `FAULT_V3F_LOST` when the beat stops for `CFG_V3F_LOST_MS`, and `FAULT_FONTS` when the
font load fails. The output keeps working: protection never depends on V3F.

**Watchdog (12-24, `board/Watchdog`).** V5F alone feeds the chip's independent watchdog, once per ms at the end of a main loop
pass. Its reset is a system reset (RM 3.2.2): both cores start in the loader, so no core ever runs the other's image. V3F never
feeds it and is not watched by it: a held V3F leaves the output on and raises `FAULT_V3F_LOST`. V3F alone cannot be started again: its
reset entry is the loader, which switches the output off, and the RM names no reset of one core. A `reboot` brings it back. Both cores set
IWDG_STOP in CSR 0x7C0, so the debugger can halt either one.

**Memory.** No D-cache on V5F (RM 4.2.3.9), so the fence is all the ordering needed. RETAIN (0x2017FD00, 496 B) is
`.noinit` in the V5F script and reserved in the V3F script. The V3F frame buffer and the 64 KB font buffer are in
V3F data RAM, which DMA reaches.

**Update loader.** The chip boots `src/loader` at flash 0. It checks both images against the record at 0x2000 and
jumps to the V3F image at 0x2100 (`include/boot_map.h`). V5F waits in an ITCM loop until V3F wakes it at 0x20000.
Report: `reports/USB2-loader-report.md`.

## 1. Can V5F be made the master and V3F the slave?

**Short answer: not for who boots first - that's fixed in silicon. But yes
for everything that actually matters, and that's what this project does.**

### What is actually fixed by hardware

At power-on / reset, **only V3F starts executing**. V5F is held in a locked
state until a running core:

1. writes the desired start PC into `NVIC->WAKEIP[1]` (the `PFIC_WAKEIP1`
   register, RM §4.7.5.52), and
2. sets bit 4 of `NVIC->SCTLR` to fire the wake event.

The core-agnostic helper for this in `core_riscv.h` is:

```c
NVIC_WakeUp_V5F(addr);   // NVIC->WAKEIP[1] = addr; NVIC->SCTLR |= 1<<5;
NVIC_WakeUp_V3F(addr);   // NVIC->WAKEIP[0] = addr; NVIC->SCTLR |= 1<<5;
```

Both functions exist and are symmetric *in the API*. But of the ~125
dual-core example projects that used to ship in this project's (now
deleted) `EVT/EXAM/` folder, every single one had V3F's `main()` call
`NVIC_WakeUp_V5F()`; `NVIC_WakeUp_V3F()` was never called anywhere in that
vendor tree. The reference manual gives no option byte, fuse, or register to
reverse this. The PlatformIO board definitions for this chip make the same
convention explicit in their names:

- `genericCH32H417QEU6_V3F.json` -> `"name": "Generic CH32H417QEU6 (V3F Master)"`
- `genericCH32H417QEU6_V5F.json` -> `"name": "Generic CH32H417QEU6 (V5F Slave)"`

So: **V3F is unavoidably the boot core.** It is the one that must run first,
initialize the clock tree, and physically wake V5F. This cannot be swapped
without redesigning the silicon.

### What is *not* fixed, and is what "master/slave" usually means for an app

Which core makes the *decisions* is entirely a software/architecture choice.
Nothing requires the core that boots first to also be the one driving the
application. In this project:

- **V3F** does the absolute minimum: bring up the clock tree
  (`SystemInit()`), wake V5F, and then sit in a loop that only ever *obeys*
  commands - it never decides anything on its own. See
  `src/main_v3f_slave.cpp`.
- **V5F** is woken, completes a handshake, and then owns 100% of the
  application logic: it decides what the "slave" core's LED should do and
  *tells* V3F what to do via a shared mailbox. See
  `src/main_v5f_master.cpp`.

That is the practical, honest version of "V5F master, V3F slave": V3F keeps
the one job silicon forces on it (boot + wake), and gives up everything
else. If your application doesn't need V3F to make any decisions at all,
this is as close to "V5F is the master" as this chip allows.

## 2. Memory map (why cross-core data sharing needs care)

From RM chapter 1 and §4.1.1 (Table 4-2):

```
CODE   0x00000000 - 0x1FFFFFFF   (flash, split into two independently
                                   linked images - see below)
ITCM   0x200A0000 - 0x200BFFFF   (128 KB, V5F's private zero-wait code TCM)
DTCM   0x200C0000 - 0x200FFFFF   (256 KB, V5F's private zero-wait data TCM)
SRAM   0x20100000 - 0x2017FFFF   (512 KB "shared" SRAM - both cores reach
                                   it with ZERO wait states)
```

Key facts from the RM:
- V3F's linker script (`RAM_CODE`/`RAM`/`RAM_LOAD`) lives entirely inside
  the 512 KB shared SRAM window (`0x20100000-0x2017FFFF`).
- V5F's linker script instead uses its *private* ITCM/DTCM
  (`0x200A0000-0x200FFFFF`) for code and data.
- Both cores can address **all** of it (RM §4.1.1: "RISC-V5F and RISC-V3F
  can access the 512KB shared region with zero HCLK clock cycles" and
  "RISC-V3F can access ITCM or DTCM with 2 HCLK clock cycles").

The practical consequence: a variable is only *actually* shared between the
two independently-linked firmware images if both linker scripts place it at
the **identical fixed physical address**. Ordinary globals are not
guaranteed to line up, because each core's `.data`/`.bss` is laid out by its
own, independent linker script.

### Why the reported RAM/flash sizes look small

`pio run`'s size report (and the raw PlatformIO board files) can make it
look like this chip has far less memory than the datasheet claims. It
doesn't - the datasheet is right, the *report* was wrong before this project
pinned it down. Specifically, for your exact part number:

`datasheets/CH32H417DS0.md` has a per-part-number resource table (lines
182-193) with a `QEU6` column (this chip):

| | QEU6 |
|---|---|
| Code FLASH | 960 KB |
| ITCM (V5F private) | 128 KB |
| DTCM (V5F private) | 256 KB |
| Shared code/data SRAM | 512 KB |
| **Total SRAM** | **896 KB** (matches RM §1.2.1: *"Built-in SRAM with a total capacity of 896K bytes"*) |

Flash is 960 KB user area + 56 KB boot ROM = up to ~1016 KB, i.e. "almost
1 MB" - that's where that figure in the datasheets comes from.

But `~/.platformio/platforms/ch32v/boards/genericCH32H417QEU6_V3F.json` and
`..._V5F.json` both ship `"maximum_ram_size": 131072` (128 KB) and
`"maximum_size": 983040` (960 KB) - **identical values in both files**.
Those fields only feed PlatformIO's cosmetic post-build percentage bar; they
were never split per-core, so summing what the two environments each report
(128 KB + 128 KB) gives a meaningless "256 KB total" that has nothing to do
with the chip's real 896 KB of SRAM.

This project overrides that with `board_upload.maximum_size` /
`board_upload.maximum_ram_size` in `platformio.ini`, set to what
`ldscripts/CH32H417_v3f_shared.ld` / `_v5f_shared.ld` actually grant each
core:

| | V3F env override | V5F env override | Derivation |
|---|---|---|---|
| `maximum_size` (flash) | 122624 (119.75 KB) | 393216 (384 KB) | matches each linker script's `FLASH` region length |
| `maximum_ram_size` | 524032 (≈512 KB) | 392704 (≈384 KB) | 512 KB shared SRAM minus the 256 B `MAILBOX` carve-out (V3F); 128 KB ITCM + 256 KB DTCM minus the vendor's 512 B reserved gap at the start of DTCM (V5F) |

That's still not "896 KB" per environment, and that's correct, not another
bug: each firmware image is linked against only the slice of flash/RAM this
project's linker scripts actually hand that core (see §2 above and §3.2 for
why V3F, DMA, and V5F don't all default to fighting over the same TCM). The
chip's true total (896 KB SRAM, ~1016 KB flash) is real and available -
960 KB of flash (512 KB used by the two `FLASH` regions above, 448 KB free
starting at `0x00080000`) and the rest of the 896 KB of SRAM are simply
headroom neither linker script currently claims.

**Flash size and "how much code can actually run" are two different
numbers on this chip - widening `FLASH` alone does nothing.** Both linker
scripts' `.highcode` output section (holding `.vector`/`.text`/`.rodata` -
effectively all code and constant data) is placed with its *load* address
(LMA) in `FLASH` but its *execution* address (VMA) in `RAM_CODE`:

```
.highcode : { *(.vector) *(.text) *(.text.*) *(.rodata) *(.rodata*) ... }
	>RAM_CODE AT>FLASH
```

The startup code copies that whole block out of flash into `RAM_CODE`
(SRAM) at boot, before running it, because - per RM §1.2.1 - flash on this
chip is explicitly **"960K-byte NON-zero-wait program flash"** (~25 MHz
equivalent access speed at `DBMODE=1`); `RAM_CODE` is what gets you
zero-wait-state execution. So **`RAM_CODE`, not `FLASH` length, is the real
ceiling on how much code+constant-data a core can run**, and this project
sizes both together, not flash alone:

- **V3F**: `RAM_CODE` was doubled from the vendor default's 64 KB to
  128 KB - one of RM §1.2.1's own suggested "128KB increments" - taken out
  of V3F's own 512 KB shared-SRAM budget (so `RAM`, V3F's data region,
  shrank by the same 64 KB to compensate; nothing was double-counted).
  `FLASH` was widened to 128 KB to match, with slack for the `.data`
  initializer image.
- **V5F**: `RAM_CODE` (backed by ITCM) was **deliberately left at 128 KB**.
  That's not an oversight - RM §1.2.1 gives ITCM's *total physical size* as
  exactly 128 KB, so 128 KB is V5F's hardware maximum for ITCM-only code,
  not a convention. RM §1.2.1 does document a way past it: *"both the
  128KB ITCM and 256KB DTCM can be configured as the RISC-V5F code segment,
  totaling 384KB"* - i.e. DTCM (currently V5F's 256 KB data RAM) can be
  repurposed as extra zero-wait code space, at the cost of losing that
  256 KB of data RAM entirely and adding "an additional clock wait during
  jumps" (RM §1.2.1's own words). That's a real, opt-in tradeoff for an
  application that genuinely needs a bigger V5F program and can live
  without much heap/stack/buffer space - it isn't applied here by default.
  `FLASH` was still widened, to 384 KB (12-23), purely for extra non-volatile
  storage/initializer headroom - not because V5F can execute more than
  128 KB of it at zero-wait speed.

If you need more than 128 KB (V3F) or 128-384 KB (V5F) of zero-wait code,
the remaining lever - beyond the DTCM-as-code tradeoff above - is to stop
routing everything through `.highcode`/`RAM_CODE` and instead execute some
code directly out of flash (XIP) at the ~25 MHz-equivalent flash access
rate: split cold/rarely-used routines into their own output section placed
`>FLASH AT>FLASH` instead of `>RAM_CODE AT>FLASH` in the relevant
`ldscripts/*.ld` file. That's a genuine architecture change (mixed
zero-wait/flash-speed execution), not a one-line tweak, so it isn't done
here either - flagging it as the next lever if 128 KB (or 384 KB on V5F)
ever isn't enough.

To grow flash storage further without touching either `RAM_CODE`: widen the
`FLASH` `LENGTH` in the relevant `ldscripts/*.ld` file, keeping both cores'
`FLASH` regions non-overlapping (V3F: `0x00000000-0x0001FFFF`; V5F starts
right after at `0x00020000`) and inside the 960 KB user flash ceiling
(`0x00000000-0x000EFFFF`, RM Table 46-1). If you ever move V5F's `FLASH`
`ORIGIN`, update the matching `-DCore_V5F_StartAddr=...` in `platformio.ini`
to the same value (must stay a multiple of 1024, per RM's `PFIC_WAKEIP1`
register description) - `main_v3f_slave.cpp`'s `NVIC_WakeUp_V5F(Core_V5F_StartAddr)`
call uses it as V5F's post-wake program counter, so a mismatch there means
V5F wakes up executing garbage. (Verified end to end for the current
128 KB/384 KB split: the compiled V3F firmware disassembles to `lui
a4,0x20` / `sw a4,1828(a5)` writing `0x00020000` straight into
`PFIC_WAKEIP1` at `0xE000E724`.)

### How this project shares data across cores

`ldscripts/CH32H417_v3f_shared.ld` and `ldscripts/CH32H417_v5f_shared.ld`
are copies of the vendor/PlatformIO link scripts for this chip
(`Link_CH32H417_v3f.ld` / `_v5f.ld`) with one addition each: a `MAILBOX`
memory region pinned at `0x2017FF00` (the last 256 bytes of the 512 KB
shared SRAM), holding a `.mailbox` output section.

- V3F's script shrinks its own `RAM` region by 256 bytes so it never
  encroaches on that address.
- V5F's script adds the region as a pure addition - V5F's own memory
  (ITCM/DTCM) never overlaps `0x2017FF00`, so nothing needs to shrink there.

`include/shared_mailbox.hpp` declares `g_mailbox`, and
`src/shared_mailbox.cpp` defines it with
`__attribute__((section(".mailbox")))`. That translation unit is compiled
into **both** firmware images; each core links its own copy of the object,
but because both scripts map `.mailbox` to the same physical address, both
copies alias the same 20 bytes of physical RAM. Verified after building:

```
$ riscv-wch-elf-nm firmware.elf | grep g_mailbox
# V3F build: 2017ff00 B g_mailbox
# V5F build: 2017ff00 B g_mailbox   <- identical address
```

Access is arbitrated with the chip's **HSEM** (hardware semaphore)
peripheral (RM §4.7 vector table entry `HSEM_IRQn`=28, and the
`ch32h417_hsem.h` API - `HSEM_Take`/`HSEM_FastTake`/`HSEM_ReleaseOneSem`/
etc.), which is the same mechanism WCH's own vendor dual-core examples use
for cross-core sync:

- `HSEM_ID0` - reserved for the one-time boot handshake (V3F waits in STOP
  mode until V5F takes+releases it - the exact sequence in
  `WakeV5FAndWaitForHandshake()`/`CompleteBootHandshake()` in this
  project's `src/main_v3f_slave.cpp` / `src/main_v5f_master.cpp` was copied
  from that pattern).
- `HSEM_ID1` - guards all reads/writes of `g_mailbox` so a command can never
  be read half-written.

If you need higher throughput or multiple independent channels instead of a
single mailbox + mutex, look at the **IPC** peripheral instead
(4 hardware channels with their own interrupts, RM §4.7.2 vector table
entries `IPC_CH0`-`IPC_CH3`) - HSEM here is used purely because it matches
the existing boot-handshake pattern and is enough for a simple command
mailbox.

## 3. Which core can access which peripheral, and how

This is the part people usually assume works like two separate MCUs talking
over a bus - it doesn't. Every citation below is to `datasheets/CH32H417RM.md`
so you can check it against your own copy. Three different, independent
access questions are answered separately, because the chip answers them
separately: **(a)** can a core touch a peripheral's registers at all,
**(b)** can a core's DMA/CPU touch the *other* core's private memory, and
**(c)** which core actually receives a peripheral's *interrupt*.

### 3.1 Register access: (almost) everything is on one shared bus

RM chapter 1 (`Figure 1-1-1 CH32H417 System block diagram`, RM lines
100-260) shows a single **System Bus**, reached by both V3F and V5F through
a bus `MUX`, that every general peripheral hangs off: all of `TIM1-TIM12`,
`SPI1-4`, `USART*8`, `I2C1-4`, `I3C`, `CAN1-3`, `ADC1/2`, `DAC1/2`, `HSADC`,
`GPIOA-F`, `EXTI`, `PWR`, `USBFS/HS/SS`, `SDIO`, `SDMMC`, `QSPI*2`, `SAI`,
`LPTIM*2`, `DVP`, `ETH`, `FMC`, `LTDC`, `RNG`, `DFSDM`, `WWDG`, `IWDG`, and
both `DMA1`/`DMA2` (8 channels each) - i.e. essentially the entire
peripheral set this MCU has.

**There is no hardware ownership or lock on any of those registers.**
Either core can read or write, say, `GPIOC->OUTDR` or `USART1->DATAR`, at
any time, with no bus-level arbitration beyond ordinary multi-master bus
muxing (whoever's request lands first goes first - the same as any
multi-master bus). This is exactly why the vendor's own
`HSEM_ResourceSharing` example exists (both cores optionally toggling the
same GPIO pin): the chip does nothing to stop two cores from racing on the
same register, so **if two cores touch the same peripheral, your firmware
is responsible for the mutual exclusion**, normally with HSEM (see §2
above) - the silicon provides the lock primitive, not automatic protection.

In this project, every peripheral access is single-owner by construction to
avoid needing any lock at all:

- `src/main_v3f_slave.cpp` is the **only** file that ever touches `GPIOC`
  pin 0 (`kSlaveLedPin`) - V5F never writes to it directly, it only *asks*
  V3F to, through the mailbox.
- `src/main_v5f_master.cpp` is the **only** file that ever touches `GPIOC`
  pin 1 (`kMasterLedPin`).
- `RCC_HB2PeriphClockCmd(RCC_HB2Periph_GPIOC, ENABLE)` is called by **both**
  files. That's safe and intentional, not an oversight: it's a plain shared
  RW bit in the RCC peripheral clock-enable register (no per-core gating
  documented anywhere in RM chapter 8/RCC), so both cores enabling the same
  peripheral clock is idempotent - whichever core runs the line second just
  finds the bit already set.
- The only thing actually contended between the two firmwares is
  `g_mailbox`, which is why it's the only thing wrapped in `HSEM_ID1`
  take/release calls (`PollMailbox()` in `main_v3f_slave.cpp`,
  `PostCommand()`/`ReadSlaveHeartbeat()` in `main_v5f_master.cpp`).

If you extend this project and have both cores touch the *same* peripheral
(not just the same peripheral *type* on different pins, like GPIOC here),
you must add your own HSEM-guarded critical section around it - the same
way `g_mailbox` is guarded.

### 3.2 Memory access: who can reach V5F's private ITCM/DTCM

V5F's 128 KB ITCM and 256 KB DTCM (`0x200A0000-0x200FFFFF`) are physically
wired to V5F, but three other requesters can be *permitted* to read/write
into them: V3F's instruction-fetch unit, V3F's load-store unit, and the
shared DMA controllers. This is controlled by a **V5F-side custom CSR**,
`MEMARY_CFGR` (CSR address `0xBC5`, RM §4.2.3.12, part of §4.2.3 "RISC-V5F
Core Custom Register" - i.e. this knob belongs to V5F, not V3F):

| Field | Bits | Controls |
|---|---|---|
| `C0_ifu_dtcm_mode` | `[11:10]` | V3F instruction-fetch -> V5F's DTCM (bit1=read, bit0=write) |
| `C0_ifu_itcm_mode` | `[9:8]` | V3F instruction-fetch -> V5F's ITCM |
| `C0_lsu_dtcm_mode` | `[7:6]` | V3F load/store -> V5F's DTCM |
| `C0_lsu_itcm_mode` | `[5:4]` | V3F load/store -> V5F's ITCM |
| `DMA_dtcm_mode` | `[3:2]` | DMA1/DMA2 -> V5F's DTCM |
| `DMA_itcm_mode` | `[1:0]` | DMA1/DMA2 -> V5F's ITCM |

All six fields reset to `0x3` (read **and** write enabled) - RM §4.2.3.12.
So by default V3F (and DMA) can freely read and write V5F's private TCMs at
a 2-HCLK-cycle penalty (RM §4.1.1, quoted in §2 above); V5F can lock any of
that down at runtime by clearing bits in its own `MEMARY_CFGR`, and nothing
in the current firmware touches this register, so the default (fully open)
applies. The same CSR also has `dtcm_rr_mode`/`itcm_rr_mode` fields (RM
lines 5856-5901) that pick how contested accesses between V3F, DMA, and V5F
itself are prioritized (fixed-priority-to-V5F, fixed-priority-to-others, or
round-robin) - relevant if you start DMA'ing into V5F's TCM while V5F is
also actively running code out of it.

The reverse direction needs no permission bit at all: **V3F has no private
RAM of its own** - everything V3F's linker script places in `RAM`/`RAM_CODE`
already lives in the 512 KB shared SRAM (`0x20100000-0x2017FFFF`, RM Table
4-2), which both cores reach at zero wait states unconditionally (RM
§4.1.1). That's also *why* the cross-core mailbox in this project
(`g_mailbox`, §2 above) is anchored inside that shared SRAM rather than in
either core's TCM - it's the one range with no permission register standing
between the two cores.

### 3.3 Interrupt routing: which core's PFIC actually fires

Every peripheral has exactly one physical interrupt line, and RM §4.7
(intro, RM line 7118-7121) is explicit: *"RISC-V3F and RISC-V5F manage 32
private interrupts and share other interrupts... an interrupt can only
generate an interrupt request to one core."* Concretely, from RM Table 4-11
(the vector table, RM lines 7139-7248+) and `ch32h417.h`'s `IRQn_Type`:

- **IRQ 0-31 are private - duplicated per core, never shared.** Each core
  has its own independent `SysTick0_IRQn`(12)/`SysTick1_IRQn`(13) timer,
  `IPC_CH0_IRQn`(16)-`IPC_CH3_IRQn`(19), and `HSEM_IRQn`(28), plus its own
  `NMI`/`HardFault`/`Ecall`/`BreakPoint`. There is nothing to "allocate"
  here - `PFIC_IAUTR1`'s reset value is `0xFFFFFFFF` (RM §4.7.5.46,
  RM line 9008): every low interrupt already belongs to whichever core
  reads it.
- **IRQ 32-255 (every actual peripheral - `WWDG`, `EXTI`, `SPI1`, all
  `DMA1_CHx`/`DMA2_CHx`, every `USARTn`, `I2Cn`, `TIMn`, `ADC1_2`, `USBHS`,
  `ETH`, ...) are shared, single-instance interrupt lines whose target
  core is decided in software** by `PFIC_IALLOCRx` (RM §4.7.5.45, RM lines
  8945-8988). The mechanism is a claim, not a manual write: *"When the ENA
  bit for this interrupt is enabled by either core, this register
  automatically updates to reflect the core ID that set the ENA register."*
  In practice: **whichever core calls `NVIC_EnableIRQ(SomePeripheral_IRQn)`
  first wins that interrupt**, and the other core will never see it fire,
  even though both cores can still read/write that peripheral's registers
  directly (poll it, in the sense of §3.1 above). Each core's own
  `PFIC_IAUTRx` bank (RM §4.7.5.46-50, all explicitly marked "core-private
  register... cannot be accessed or modified by other cores" - e.g. RM line
  9010) then reads back `1` for exactly the shared interrupts *that core*
  currently owns.
- The PFIC itself - priorities, enable state, pending state, nesting depth
  (2 levels max on V3F, 8 on V5F per RM §4.1) - is a **complete, separate
  instance per core** (RM repeats "this register is a core-private
  register" across essentially every `PFIC_*` register description, e.g.
  RM lines 7688, 7712, 7735...). There's no shared NVIC state to corrupt
  between the two firmwares.

None of the peripherals used in this project's `main_v3f_slave.cpp` /
`main_v5f_master.cpp` currently enable any peripheral interrupt (everything
is polled: `GPIO_WriteBit`, `HSEM_FastTake`/`HSEM_ReleaseOneSem`,
`Delay_Ms`), so `PFIC_IALLOCRx` claiming never comes into play yet. If you
add an interrupt-driven peripheral to either core later, be aware that
**the first core whose firmware runs `NVIC_EnableIRQ()` for that peripheral
during boot silently claims it** - if both `main_v3f_slave.cpp` and
`main_v5f_master.cpp` end up enabling the same peripheral's IRQ (e.g. both
trying to use `USART2`'s interrupt), only whichever core's boot path gets
there first will ever see it fire, with no error or warning from the
hardware.

## 4. Project layout

```
platformio.ini                        two envs: *_V3F and *_V5F
ldscripts/
  CH32H417_v3f_shared.ld              V3F linker script + MAILBOX region
  CH32H417_v5f_shared.ld              V5F linker script + MAILBOX region
include/
  shared_mailbox.hpp                  cross-core mailbox struct/protocol
src/
  shared_mailbox.cpp                  defines g_mailbox in the .mailbox section
                                       (compiled into BOTH firmwares)
  main_v3f_slave.cpp                  V3F: boot, wake V5F, then obey commands
  main_v5f_master.cpp                 V5F: application logic, issues commands
lib/
  ArduinoCompat/                      shared Print/Stream base + GPIO/RCC pin
                                       helpers backing the three libs below
  HardwareSerial/                     Arduino-compatible UART - see ARDUINO_LIBS.md
  Wire/                               Arduino-compatible I2C (master) - see ARDUINO_LIBS.md
  SPI/                                Arduino-compatible SPI (master) - see ARDUINO_LIBS.md
ref/                                  WCH vendor reference examples + a second
                                       copy of the peripheral driver source, for
                                       browsing only - never on the build path
                                       (see §3 above); not the same directory
                                       as the framework package the build
                                       actually compiles against (§5 below)
datasheets/
  CH32H417RM.md, CH32H417DS0.md       reference manual / datasheet
```

See `ARDUINO_LIBS.md` for how to declare and use the `HardwareSerial`/
`Wire`/`SPI` instances in your own application code.

`build_src_filter` in `platformio.ini` makes sure the `*_V3F` environment
never compiles `main_v5f_master.cpp` and vice versa, while
`shared_mailbox.cpp` is compiled into both.

## 5. Why this is C++ (and what that changes)

The `ch32v` PlatformIO platform's `noneos-sdk` framework already has C++
support built in and enabled by default (see
`~/.platformio/platforms/ch32v/builder/frameworks/noneos_sdk.py`, the
`cpp_support` flag, and `_bare.py`'s `CXXFLAGS`):

- `-std=gnu++17`
- `-fno-rtti -fno-exceptions -fno-threadsafe-statics -fno-use-cxa-atexit`
  (standard embedded-friendly restrictions - no dynamic_cast/RTTI, no C++
  exceptions, no exception-safety overhead for statics)
- empty `_init()`/`_fini()` stubs are auto-compiled in
  (`FrameworkInitFini`/`CPP_Support`) so the C++ runtime startup sequence
  has something to call.

All CH32H417 peripheral headers (`ch32h417_*.h`) already wrap their
declarations in `extern "C" { ... }`, so they can be included directly from
`.cpp` files with no shims. This project uses plain functions plus small
namespaces/`constexpr`/structs for the mailbox protocol - nothing exotic
(no heap allocation, no exceptions, no RTTI), which matches the flags above
and keeps behavior identical to the equivalent C code.

If you add interrupt handlers in a `.cpp` file, declare them
`extern "C"` (see `~/.platformio/platforms/ch32v/examples/blinky-cpp-none-os/src/main.cpp`
for the pattern with `NMI_Handler`/`HardFault_Handler`) so their names
aren't C++-mangled - the startup assembly branches to them by their plain C
symbol name.

## 6. Building

```powershell
# from the project root
C:\Users\CIA\.platformio\penv\Scripts\pio.exe run                      # builds BOTH envs (default_envs)
C:\Users\CIA\.platformio\penv\Scripts\pio.exe run -e genericCH32H417QEU6_V3F
C:\Users\CIA\.platformio\penv\Scripts\pio.exe run -e genericCH32H417QEU6_V5F
```

Or, if PlatformIO's `pio` is on your `PATH` (VS Code's PlatformIO extension
adds it automatically):

```shell
pio run
```

Expect two outputs:

```
.pio/build/genericCH32H417QEU6_V3F/firmware.elf  (entry point 0x00000000)
.pio/build/genericCH32H417QEU6_V5F/firmware.elf  (entry point 0x00020000)
```

The two entry points are exactly `Core_V3F_StartAddr` (`framework-wch-noneos-sdk/Debug/ch32h417/debug.h`'s
default, 0x00000000, unchanged) and `Core_V5F_StartAddr` (overridden to
`0x00020000` via `build_flags` in `platformio.ini`, since this project
widened V3F's flash to 128 KB and moved V5F's flash to start right after
it - see DUAL_CORE.md §2 "Why the reported RAM/flash sizes look small"),
and match the `FLASH` origins in each linker script - this is what lets
V3F's `NVIC_WakeUp_V5F(Core_V5F_StartAddr)` call land exactly on V5F's
reset vector.

## 7. Uploading

**Both firmwares must be flashed.** They live in different flash regions
(`0x0-0xFFFF` for V3F, `0x10000-0x2FFFF` for V5F) so flashing one does not
overwrite the other, but a fresh chip (or a chip that only ever had one core
programmed) will hang forever in V3F's `WakeV5FAndWaitForHandshake()` if the
V5F image was never written.

```powershell
C:\Users\CIA\.platformio\penv\Scripts\pio.exe run -e genericCH32H417QEU6_V3F --target upload
C:\Users\CIA\.platformio\penv\Scripts\pio.exe run -e genericCH32H417QEU6_V5F --target upload
```

In VS Code with the PlatformIO extension: select the **Default** multi-env
target in the project environment switcher, then run project task
**"Upload All"** to flash both in one action.

By default this uses the on-board WCH-Link (SWD-like 1/2-wire debug
interface). To upload via the USB bootloader instead, uncomment
`upload_protocol = isp` in `platformio.ini`.

## 8. Watching it run

Each core has its **own, separate** debug UART:

- V3F -> `DEBUG_UART1`, TX on `PA9`
- V5F -> `DEBUG_UART8`, TX on `PB4`

Open two serial monitors (one per USB-UART adapter wired to each pin) at
115200-8-N-1, or use two terminals:

```powershell
C:\Users\CIA\.platformio\penv\Scripts\pio.exe device monitor -e genericCH32H417QEU6_V3F --baud 115200
C:\Users\CIA\.platformio\penv\Scripts\pio.exe device monitor -e genericCH32H417QEU6_V5F --baud 115200
```

Expected V3F output:
```
SystemClk:400000000
V3F (slave) SystemCoreClk:100000000
V3F: waking V5F (master)...
V3F: V5F is up, entering slave service loop
```

Expected V5F output:
```
V5F (master) SystemCoreClk:400000000
V5F: handshake complete, driving V3F (slave)
V5F: slave heartbeat=5 (step=0)
V5F: slave heartbeat=10 (step=0)
...
```

On hardware: PC0 (driven by V3F, the slave) will visibly follow the pattern
V5F is commanding (fast blink -> slow blink -> solid on -> solid off ->
repeat), while PC1 (driven by V5F, the master) blinks on its own fixed
200 ms cadence the whole time, independent of what it's telling V3F to do.

> The `PC0`/`PC1` pins are the same ones the vendor's own dual-core example
> (`~/.platformio/platforms/ch32v/examples/blinky-none-os-h41x-dual`) uses,
> since this repo doesn't include a project-specific schematic for your
> actual board. Change `kSlaveLedPin` / `kMasterLedPin` in
> `src/main_v3f_slave.cpp` / `src/main_v5f_master.cpp` to match your actual
> board.

## 9. Debugging

Board debug config already points at the dual-core OpenOCD script shipped
with the platform's OpenOCD package
(`tool-openocd-riscv-wch/bin/wch-dual-core.cfg`), which exposes both harts.
From VS Code + PlatformIO's debug panel, pick the `*_V3F` or `*_V5F`
environment to attach to that specific hart (hart 0 / hart 1 respectively -
`NVIC_GetCurrentCoreID()` at runtime returns the same 0/1 split, see
`core_riscv.h`).

## 10. Extending the mailbox protocol

`include/shared_mailbox.hpp` is intentionally tiny (one command, one
argument, a sequence number, an ack, and a heartbeat). To add a new
master -> slave command:

1. Add a value to `mbox::Command` in `shared_mailbox.hpp`.
2. Handle it in `PollMailbox()` in `src/main_v3f_slave.cpp`.
3. Call `PostCommand(...)` with the new command from
   `src/main_v5f_master.cpp`.

If you need slave -> master data (not just a heartbeat), add fields to
`SharedMailbox` the same way - just remember every field must be written
and read while holding `HSEM_ID1`, exactly like `slave_heartbeat` is now,
or torn reads become possible.

## 11. Caveats

- The mailbox handshake here is a simple mutex-guarded struct, adequate for
  a low-rate command channel. It is **not** a queue - posting a second
  command before the slave has applied the first one overwrites it. For
  anything higher-throughput or requiring guaranteed delivery of every
  message, use the **IPC** peripheral's hardware FIFOs instead
  (`ch32h417_ipc.h`/`ch32h417_ipc.c`, 4 channels, RM §4.7.2 vector table
  entries `IPC_CH0`-`IPC_CH3`).
- `PostCommand()` busy-waits for `HSEM_ID1`; in this design the slave only
  ever holds it for a few instructions per 10 ms loop iteration, so it
  resolves quickly, but this is not a fair or bounded-latency lock.
- Clock configuration (`SystemInit()`) is only ever done once, by V3F,
  before V5F is released - V5F's `main()` deliberately does **not** call
  `SystemInit()` (see the comment in the vendor dual-core example and in
  `main_v5f_master.cpp`); it only calls `SystemAndCoreClockUpdate()` to
  resync its own clock-rate globals.
