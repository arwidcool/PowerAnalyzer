# Front panel firmware

For the CH32V203C8T6 on the front panel board: 22 keys and POWER, the knob, the RGB lights, buzzer, backlight, clock, and the headers for a case fan and a temperature sensor. The display itself is driven by the [main board](../main-h417/README.md).

The panel is powered whenever the unit has input power. It switches the main board on and off with the POWER key.

## Folders

| Path | What |
|---|---|
| `src/panel/` | `main.cpp`, the app and the boot order |
| `src/board/` | One module per part: keys, encoder, lights, buzzer, backlight, clock, POWER key, link to the main board |
| `src/system/` | Shared layer, copied from the main board firmware, with the CH32V203 back end |
| `src/loader/` | Update loader in the first 8 KB of flash. The main board sends new panel firmware over the link |
| `include/` | `board_config.h` holds every constant, `board_pins.h` every pin |
| `ldscripts/` | Memory layout behind the loader |
| `DATA/` | Chip manuals as text and the [memory map](DATA/MEMORY_MAP.md) |
| `test/` | Tests of keys, encoder, lights, loader and resets, run on a PC |
| `tools/` | Build checks, loader packing, programming, serial console |

The [link protocol](../main-h417/DATA/PANEL_LINK.md) describes what the two boards say to each other.

## Build

```
cd firmware/front-panel-v203
pio run -e panel_v203
```

C++17 with `-Wall -Wextra`. The build writes `panel_full.hex` (loader and firmware, for a blank board) and `panel_app.bin` (firmware alone, for an update). Set `PLATFORMIO_BUILD_DIR` to the folder for the build output.

## Put it on a board

A unit that runs gets the panel firmware from the same `.pafw` file as the main board, see [Update a unit](../README.md#update-a-unit).

A blank panel needs a WCH-LinkE programmer on header H3: SWDIO pin 1, GND pin 2, SWCLK pin 3, RST pin 6. Program `panel_full.hex`, not the ELF file: the ELF has no loader. The debug serial port is on H3 pins 5 (TX) and 7 (RX) at 115200 baud.
