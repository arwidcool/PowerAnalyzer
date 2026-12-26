# AGENTS - working on PowerAnalyzer

The whole project lives in this repository: firmware, docs, and later the hardware files.
`CLAUDE.md` points here. Project design notes stay in the parent SMU folder (`CURRENT-SPEC.md` first).

## MAIN RULE: hardware peripherals, zero blocking, zero bit-banging (owner, 2026-12-13)

- **Zero blocking code.** No busy-wait on a flag, no `delay()`, no spin loop, no polling a status bit in a loop.
  Start the transfer, return, finish in the interrupt or DMA complete handler, or poll once per `task()` pass.
- **Zero bit-banging.** Every bus and waveform uses its peripheral: SPI, I2C, USART, timers, DAC, ADC.
  A GPIO is only a level (enable, chip select framing done by the driver, relay), never a protocol.
- **Hardware registers and DMA wherever possible.** DMA for every multi-byte transfer and every stream.
- **Data is used the moment it lands (owner, 2026-12-16).** DMA moves it and hardware or its completion event acts on it.
  No check interval on data that is already in RAM, for anything. A slower rate needs a physical reason written beside it.
- **Nothing that runs on every loop pass is `PA_COLD`.** Flash code holds interrupts back up to 2.5 us [V]. The build checks `...task()`.
- **Ages use `include/pa_age.h`.** It reads the stamp first, then the clock. The other order gives a huge age when an interrupt lands between.
- **A current sample of 65535 always fires the range trip**, whatever the limit. Force the pin (`RangeTrip::force`) while blanked or in HIGH.
- **Highest quality, no shortcuts.** No stopgap "until the real driver exists": write the real driver first.
- Enforced by `tools/fw_rules.py`: a pre-build step (the build fails), and the hook
  `SMU/tools/fw_rules_hook.py` after every edit. A waiver needs `fw-rules: allow(<rule>) <reason>` on the line
  or the line above, and the owner's OK. Test images in `src/test/` and WCH startup code are not checked.

## Memory map: every byte placed on purpose (owner, 2026-12-14)

- **Read `firmware/main-h417/DATA/MEMORY_MAP.md` before any firmware change that adds code, a buffer, a table or
  saved data.** It holds the chip's real memory (from the RM and datasheet, cited), what each core uses now, what is
  free, and the placement rules: hot V5F code in ITCM, V5F data and DMA buffers in DTCM, V3F in the shared 512 KB,
  assets on the SD card, saved data in the unassigned flash from 0x60000.
- Flash is slow (about 25 MHz): code runs from RAM. The real code limits are ITCM 128 KB (V5F) and the V3F code
  region, not the 960 KB flash.
- A RAM buffer over 16 KB needs a reason in `tools/size_budget.py` `ALLOW_RAM`; the build fails without one.
- A change to a region, a placement rule or a big buffer updates MEMORY_MAP.md the same turn.
- Enforced: `tools/size_budget.py` on every build; the hook `SMU/tools/memory_map_hook.py` puts the map in front of
  every agent and every first firmware edit of a session.

## Flash and code RAM budget (owner, 2026-12-14)

- **Images hold code and safety data only**: protection limits, calibration, defaults, faults. Fonts, images,
  help text and the like live on the SD card (`firmware/main-h417/sdcard/`, card root, FAT32). With no card the
  unit still sources, measures and protects; the display shows the fault colour.
- **No const table over 1 KB** without an allow-list entry and a reason in `tools/size_budget.py`.
- **No printf family**: the console uses `system/Fmt` and `Debug::fixed`.
- **No 64-bit division** where 32 bits fit: `include/fixmath.h` (exact, proven by `test/fixmath_test.cpp`).
- **Test screens and debug-only code behind a build flag**: `PA_TEST_SCREENS` (env `main_v3f_debug`).
- Enforced by `tools/size_budget.py` after every main build: per core code RAM, data RAM, flash and the 10 biggest
  symbols. The build fails over 92 % code RAM or flash on either core.
- Host tests: `test/host_tests.bat` (MSVC) after any change to `fixmath.h`, `Fmt`, `Fat32`, `FontPack` or `ProtectLogic`.

## Layout

Same structure as the Water Meter firmware projects:

| Path (per firmware project) | What |
|---|---|
| `src/system/` | V5F shared layer: Ladder, LadderRunner, Debug, Fmt, Fault, Console, Hal.h. Copied from the Water Meter CH32X035 project |
| `src/system/*_h417.*` | the V5F H417 backend: tick, Hal, DMA, debug UART |
| `src/board/` | V5F: one module per rung: `begin()`, `verify()` that reads the hardware back, console commands |
| `src/v5f/` | V5F, the main core: `main.cpp`, `App`, `DisplayLink` (mailbox side), `board_faults.cpp` |
| `src/v5f/Ladder.cpp` | THE ORDER: the boot rungs on one screen. Append only |
| `src/v3f/` | V3F: boot, wake V5F, then the display (`Panel`, `LcdBus_h417`) and the SD font load (`SdCard`, `Fat32`, `SdFonts`) and SD clips (`Play`) |
| `src/net/` | V5F network stack, portable: TCP/IP, SCPI, HiSLIP, services. Board driver `src/board/Eth`. Test `test/net/run.sh` (WSL) after every change |
| `src/display/` | portable display code (also built by `pc/`): Gfx, Ili9488, FontPack, Home, TestScreens |
| `src/shared/` | in both images: the mailbox, GPIO helpers |
| `include/shared_mailbox.hpp` | the cross-core interface. `DATA/DUAL_CORE.md` section 0 |
| `sdcard/FONTS.BIN` | the font pack for the SD card root, from `tools/gen_lcd_font.py` |
| `include/board_config.h` | every constant. A number in a .cpp is a bug |
| `include/board_pins.h` | GENERATED: `PIN_<NET>` for every MCU net |
| `include/board_pinmap.h` | GENERATED: every GPIO, its QFN pin, net and expected level. Both from `python tools/gen_board_pins.py DATA/<netlist>.tel` after every new netlist |
| `DATA/pin_expect.json` | expected level per net for the first-contact test, with the reason |
| `src/test/min_v3f.cpp` | first-contact test, env `test_min`: V3F only, UART7 report, full pin table |
| `DATA/` | datasheet and reference manual (Markdown), dual-core notes |
| `src/loader/` | the update loader at flash 0: runs first, checks and starts the images, puts a staged firmware in and the old one back (`Swap.h`), progress on the display (`Lcd.h`), USB 2.0. PC side `tools/usb_update.py`, numbers `include/boot_map.h`, `fw_state.h`. After any change: raise `BOOT_LDR_VERSION` |
| `src/net/FwUpdate`, `src/board/FwBoard` | firmware updates from the SD card (`include/fw_file.h`, made by `tools/fw_file.py`), console `fw`. Page: `app/ui/src/update/firmware.ts`, contract `app/docs/DEVICE-WEB.md` |
| `ldscripts/` | per-core linker scripts. V3F flash 0x02100, V5F flash 0x20000, RETAIN 0x2017FD00, mailbox 0x2017FF00 |
| `test/` | host tests: `host_tests.bat` |

## Front panel firmware: `firmware/front-panel-v203` (owner, 2026-12-19)

- CH32V203C8T6, one core, env `panel_v203`. Same layout and rules as main-h417: `src/system` shared layer,
  `src/board` rung modules, `src/panel` main/App/Ladder, every constant in `include/board_config.h`.
- Same gates: `tools/fw_rules.py` before the build, `tools/size_budget.py` after (64 KB / 20 KB, fail over 92 %).
  Read `DATA/MEMORY_MAP.md` there before adding code or buffers.
- Plan and order: `FIRMWARE-LIST.md`. Flash: `bash tools/flash_run.sh build COMx`.

## Rules

- **Flash without asking once the build passes its tests and the unit is idle** (owner, 2026-12-23). Say "don't touch it" before, "it's yours again" after.
- **Two WCH-LinkEs, both plugged in (12-21).** Every flash, rescue and reset script picks its board's link by USB
  serial (`firmware/tools/wlink.sh`, table `firmware/tools/wlink_serials.txt`) and checks the core (misa) before
  writing. WCH's OpenOCD ignores `wlink_set_index` past 0, so the scripts use the copy in `D:/pio-build/openocd-wlink`
  with our `WCHLinkDll.dll` (`firmware/tools/wlink_shim/`, rebuild with its `build.bat` after a PlatformIO update).
  Never call OpenOCD or the WCH DLL scripts by hand with a guessed index.
- **The programmer drives reset.** Net `RST` is on H1 pin 6, so the WCH-LinkE resets the board: OpenOCD `init` + `reset run`.
  Never ask the owner to press reset.
- **Lock-out rescue.** If OpenOCD says `WCH-Link failed to connect with riscvchip` after a flash, run
  `bash tools/h417_rescue.sh` at once (18 s): it erases all code flash through the RST pin (`tools/wch_erase_rst.ps1`,
  same as WCH-LinkUtility "Clear All Code Flash-By Pin NRST"), flashes `D:/pio-build/known-good/main_*.elf` and checks
  for `BOOT  PASS`. Connect-under-reset and retry loops do not recover it. Never wrap OpenOCD in `timeout`.
  Copy every new good main build to `D:/pio-build/known-good/`.
- **Lock-up watch (owner, 2026-12-16).** One unexplained lock-up (run 26.35), not seen since. Every bench run stops at the first silence and logs
  the build, the last commands and the last output, and reads the V5F PC if the debugger attaches, before any reset or rescue.
- **Tests: 5 minutes at most (owner, 2026-12-16).** 10 only if really needed. Longer ones (drift, soak) wait for the wrap-up, when all
  other work is done. Enforced by `SMU/tools/hw_run_guard.py` and the stop in `docs/bringup/HW26-data/calvolt.py`.
- **Raw samples first (owner, 2026-12-17, again 12-22).** Every measurement, test and conclusion about noise, drift, zero or steps
  starts from every raw sample of the Ethernet stream (400 kSPS per channel), recorded to disk (`S19-data/rawcap2.py`) and then
  processed. `MEAS?`, the live page and `acq stats` are averages with the corrections already in: quick checks only, never the basis
  of a result.
- **The capacitor model only subtracts (HARD RULE, owner, 2026-12-22).** A reading is the mean of every raw sample in its own window,
  less the zero and the capacitor's current over that window. Never a filter, delay or hold on the measured current. The stream stays raw.
- **No blind waits on the board (owner rule).** After every flash or reset, read the first serial lines within
  15 s and confirm the image started before waiting on anything longer. Long captures use
  `tools/serlive.py PORT SECONDS FILE` (writes each line as it arrives) and the log is read at every report
  interval. A dead or silent board is reported at once, never discovered at the end of the run. The hook
  `SMU/tools/hw_run_guard.py` refuses end-only serial captures over 30 s.
- **V5F is the main core (owner, 2026-12-14).** V3F boots, wakes V5F and runs the display only. Never put
  protection, measurement or the console on V3F. Rules for shared registers, IRQs and the mailbox:
  `DATA/DUAL_CORE.md` section 0.
- Both cores are built and flashed together. V3F wakes V5F at `Core_V5F_StartAddr` (0x00020000).
  The default env `main_v3f` builds `main_v5f` too and its upload writes both images in one OpenOCD session
  (`tools/dual_core_upload.py`), so PIO's Upload and Upload and Monitor are all it takes.
- **Update loader** (`src/loader`, report `firmware/main-h417/reports/USB2-loader-report.md`): every build packs loader, record
  and both images (`tools/image_pack.py`). Never flash one image alone: the record no longer matches and the
  loader stays, output off. The same happens after F5 in the debugger. A normal flash repairs it.
  After any change to `src/loader` or `include/boot_map.h`: `bash tools/loader_test.sh`.
- While the loader runs with the USB-B cable in, the debug port is off. To use the programmer: unplug USB-B (the loader resets itself).
- Both `main()`s call `__libc_init_array()` first. WCH's startup is C only and never runs C++ global constructors:
  without the call every global object (DebugSerial) is zero and the firmware hangs silently.
- After any reset that is not power-on, V5F starts at address 0. The loader (`src/loader/start.S`) and `src/boot/reset_v3f.S` park
  every hart but 0 until V3F writes its start address. Keep it in every V3F env (`+<boot/>`).
- Memory map follows WCH's EVT `Link_v3f.ld` (code 64 KB at 0x20100000, data from 0x20110100) plus the mailbox.
  `firmware/evt-dualcore` is WCH's own dual-core example on our console: flash it to prove the toolchain.
- VIO18 is set in the V3F `main()` before any pin. The board hard-ties VIO18 to VDDIO, so the LDO goes off (111b).
- `MOS_CTR1` (PA12) and `MOS_CTR2` (PA10) have no pull resistor: held low by the `pins safe` rung.
- The two 0 R links from USB 2.0 to SWD (PB8, PB9) are not fitted yet (HW-27: fitted last). Once fitted, unplug USB-B
  to use SWD.
- Cite nets, not designators. Designators get renumbered.
- No warnings from our own code: `build_src_flags = -Wall -Wextra` stays.
- Say what was not verified: `[V]` verified, `[I]` inferred, `[HW]` needs a board measurement.
- Never rename or move the GitHub repository: its URL is printed as a QR code on the boards.

## Past work first (owner, 2026-12-14)

- Before any test, fix or conclusion: read `docs/bringup/RESULTS.md` and the run log of the topic (`*-run-log.md`).
  Past runs record the right method and the known traps (S9: the KP184 in CR mode fights the CC loop, use CC or CV).
- When a result shows a problem, look it up in the past runs before deciding its cause or the next test.
- Enforced by `SMU/tools/past_work_hook.py`: matching past rows on every request and every problem output, and a
  block before the first bench action of a session until a run log was read.

## One master record, no stale notes (owner, 2026-12-14)

- The master record of what is done, open and fixed: `docs/bringup/RESULTS.md`, the run logs (`*-run-log.md`)
  and `SMU/WORKLOG.md`. Memory notes, `SMU/notes/`, reports and plans are history and must agree with it.
- Every fix or result goes into the master the same turn, and every other note on that topic is updated in the
  same turn: memory notes and their MEMORY.md line, notes, plans, the run log's own "Open" lines.
- Every status, progress or next-steps answer comes from the master only. Check each item called open against
  its run log row first.
- A line that is really still open while the master looks closed gets `status-ok` on it.
- Enforced by `SMU/tools/status_sync.py`: on every status question it injects the master and any stale notes; on
  the first prompt of a session it runs the audit; at Stop it blocks once when the master changed and a note on
  the same topic still says open. Audit by hand: `python tools/status_sync.py audit` (run from SMU).
