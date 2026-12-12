# AGENTS - working on PowerAnalyzer

The whole project lives in this repository: firmware, docs, and later the hardware files.
`CLAUDE.md` points here. Project design notes stay in the parent SMU folder (`CURRENT-SPEC.md` first).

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
- Both cores are built and flashed together. V3F wakes V5F at `Core_V5F_StartAddr` (0x00020000).
  The default env `main_v3f` builds `main_v5f` too and its upload writes both images in one OpenOCD session
  (`tools/dual_core_upload.py`), so PIO's Upload and Upload and Monitor are all it takes.
- VIO18 is set in `main()` before any pin. The board hard-ties VIO18 to VDDIO, so the LDO goes off (111b).
- `MOS_CTR1` (PA12) and `MOS_CTR2` (PA10) have no pull resistor: held low by the `pins safe` rung.
- The two 0 R links from USB 2.0 to SWD (PB8, PB9) are not fitted, so USB-B and SWD can be used together.
- Cite nets, not designators. Designators get renumbered.
- No warnings from our own code: `build_src_flags = -Wall -Wextra` stays.
- Say what was not verified: `[V]` verified, `[I]` inferred, `[HW]` needs a board measurement.
- Never rename or move the GitHub repository: its URL is printed as a QR code on the boards.
