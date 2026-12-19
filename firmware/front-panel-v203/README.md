# Front panel firmware (CH32V203C8T6)

Same layout, tools and rules as `../main-h417`. Plan and bring-up order: `FIRMWARE-LIST.md`.

| Path | What |
|---|---|
| `src/system/` | shared layer copied from main-h417: Ladder, LadderRunner, Debug, Fmt, Fault, Console, Hal.h |
| `src/system/*_v203.*` | V203 backend: tick and GPIO (`Arduino_v203`), Hal, DMA, debug UART |
| `src/board/` | one module per rung: `begin()`, `verify()`, console commands |
| `src/panel/` | `main.cpp`, `App`, `Ladder.cpp` (the boot order, append only) |
| `include/board_config.h` | every constant |
| `include/board_pins.h` | `PIN_<NET>`, by hand from netlist 11-26b until `gen_board_pins.py` is ported |
| `DATA/MEMORY_MAP.md` | flash and RAM, read before adding code or buffers |
| `tools/` | `fw_rules.py` (pre-build gate), `size_budget.py` (post-build, fails over 92 %), `flash_run.sh`, `serlive.py` |

## Build

PlatformIO, env `panel_v203` (C++17, `-Wall -Wextra`). Output in `D:/pio-build/PowerAnalyzer-front-panel-v203`.

    pio run -e panel_v203

## Flash (owner's OK first)

WCH-LinkE on `[H3]`: SWDIO pin 1, GND pin 2, SWCLK pin 3, RST pin 6. Debug UART on H3 pins 5 (TX) and 7 (RX), 115200.

    bash tools/flash_run.sh build COMx

## Now (P1)

Rungs: `pins safe` (every pin at its safe level, PWR_HOLD kept over a software or watchdog reset), `clock`
(HSE 25 MHz x5 = 125 MHz, no waits). Console commands: `pins`, `clock`, plus the shared `?`, `boot`, `check`,
`faults`, `ver`, `reboot`. Built, not flashed.
