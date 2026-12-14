# AGENTS - working on PowerAnalyzer

The whole project lives in this repository: firmware, docs, and later the hardware files.
`CLAUDE.md` points here. Project design notes stay in the parent SMU folder (`CURRENT-SPEC.md` first).

## MAIN RULE: hardware peripherals, zero blocking, zero bit-banging (owner, 2026-12-13)

- **Zero blocking code.** No busy-wait on a flag, no `delay()`, no spin loop, no polling a status bit in a loop.
  Start the transfer, return, finish in the interrupt or DMA complete handler, or poll once per `task()` pass.
- **Zero bit-banging.** Every bus and waveform uses its peripheral: SPI, I2C, USART, timers, DAC, ADC.
  A GPIO is only a level (enable, chip select framing done by the driver, relay), never a protocol.
- **Hardware registers and DMA wherever possible.** DMA for every multi-byte transfer and every stream.
- **Highest quality, no shortcuts.** No stopgap "until the real driver exists": write the real driver first.
- Enforced by `tools/fw_rules.py`: a pre-build step (the build fails), and the hook
  `SMU/tools/fw_rules_hook.py` after every edit. A waiver needs `fw-rules: allow(<rule>) <reason>` on the line
  or the line above, and the owner's OK. Test images in `src/test/` and WCH startup code are not checked.

## Layout

Same structure as the Water Meter firmware projects:

| Path (per firmware project) | What |
|---|---|
| `src/system/` | shared layer: Ladder, LadderRunner, Debug, Fault, Console, Hal.h. Copied from the Water Meter CH32X035 project |
| `src/system/*_h417.*` | the H417 backend: Arduino-style GPIO and tick, Hal |
| `src/board/` | one module per rung: `begin()`, `verify()` that reads the hardware back, console commands |
| `src/v3f/Ladder.cpp` | THE ORDER: the boot rungs on one screen. Append only |
| `include/board_config.h` | every constant. A number in a .cpp is a bug |
| `include/board_pins.h` | GENERATED: `PIN_<NET>` for every MCU net |
| `include/board_pinmap.h` | GENERATED: every GPIO, its QFN pin, net and expected level. Both from `python tools/gen_board_pins.py DATA/<netlist>.tel` after every new netlist |
| `DATA/pin_expect.json` | expected level per net for the first-contact test, with the reason |
| `src/test/min_v3f.cpp` | first-contact test, env `test_min`: V3F only, UART7 report, full pin table |
| `DATA/` | datasheet and reference manual (Markdown), dual-core notes |
| `ldscripts/` | per-core linker scripts. V3F flash 0x00000, V5F flash 0x20000, mailbox 0x2017FF00 |

## Rules

- **Never flash without the owner's OK.** Build only, unless told.
- **The programmer drives reset.** Net `RST` is on H1 pin 6, so the WCH-LinkE resets the board: OpenOCD `init` + `reset run`.
  Never ask the owner to press reset.
- **Lock-out rescue.** If OpenOCD says `WCH-Link failed to connect with riscvchip` after a flash, run
  `bash tools/h417_rescue.sh` at once (18 s): it erases all code flash through the RST pin (`tools/wch_erase_rst.ps1`,
  same as WCH-LinkUtility "Clear All Code Flash-By Pin NRST"), flashes `D:/pio-build/known-good/main_*.elf` and checks
  for `BOOT  PASS`. Connect-under-reset and retry loops do not recover it. Never wrap OpenOCD in `timeout`.
  Copy every new good main build to `D:/pio-build/known-good/`.
- **No blind waits on the board (owner rule).** After every flash or reset, read the first serial lines within
  15 s and confirm the image started before waiting on anything longer. Long captures use
  `tools/serlive.py PORT SECONDS FILE` (writes each line as it arrives) and the log is read at every report
  interval. A dead or silent board is reported at once, never discovered at the end of the run. The hook
  `SMU/tools/hw_run_guard.py` refuses end-only serial captures over 30 s.
- Both cores are built and flashed together. V3F wakes V5F at `Core_V5F_StartAddr` (0x00020000).
  The default env `main_v3f` builds `main_v5f` too and its upload writes both images in one OpenOCD session
  (`tools/dual_core_upload.py`), so PIO's Upload and Upload and Monitor are all it takes.
- `main()` calls `__libc_init_array()` first. WCH's startup is C only and never runs C++ global constructors:
  without the call every global object (DebugSerial) is zero and the firmware hangs silently.
- After any reset that is not power-on, V5F starts at address 0, in the V3F image. `src/boot/reset_v3f.S` parks
  every hart but 0 until V3F writes its start address. Keep it in every V3F env (`+<boot/>`).
- Memory map follows WCH's EVT `Link_v3f.ld` (code 64 KB at 0x20100000, data from 0x20110100) plus the mailbox.
  `firmware/evt-dualcore` is WCH's own dual-core example on our console: flash it to prove the toolchain.
- VIO18 is set in `main()` before any pin. The board hard-ties VIO18 to VDDIO, so the LDO goes off (111b).
- `MOS_CTR1` (PA12) and `MOS_CTR2` (PA10) have no pull resistor: held low by the `pins safe` rung.
- The two 0 R links from USB 2.0 to SWD (PB8, PB9) are not fitted, so USB-B and SWD can be used together.
- Cite nets, not designators. Designators get renumbered.
- No warnings from our own code: `build_src_flags = -Wall -Wextra` stays.
- Say what was not verified: `[V]` verified, `[I]` inferred, `[HW]` needs a board measurement.
- Never rename or move the GitHub repository: its URL is printed as a QR code on the boards.
