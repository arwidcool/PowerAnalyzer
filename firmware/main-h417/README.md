# Main board firmware

For the CH32H417QEU6 on the main board. Two images, one for each core.

| Core | Clock | Does |
|---|---|---|
| V5F | 400 MHz | Set points, sampling, ranges, protection, USB 3.0, Ethernet, the link to the front panel |
| V3F | 200 MHz | Boots first and wakes the V5F, then runs the display and the microSD card |

The front panel has its own firmware in [`../front-panel-v203`](../front-panel-v203/README.md). The computer side is in [`../../app`](../../app/README.md) and [`../../python`](../../python/README.md).

## Folders

| Path | What |
|---|---|
| `src/v5f/` | Main program of the V5F: boot order, console, the panel pages, the card for the web server |
| `src/v3f/` | Main program of the V3F: display bus, SD card, FAT32, clips |
| `src/board/` | One module per part of the board: converters, ranges, set points, protection, calibration, USB, Ethernet |
| `src/net/` | IPv4 stack, SCPI, HiSLIP, web server, firmware and web app update |
| `src/display/` | Screens of the 3.5 inch display, drawing, fonts |
| `src/loader/` | Update loader at the start of flash |
| `src/system/` | Shared layer: interrupts, DMA, console, formatting, fault record, boot order |
| `src/shared/`, `src/boot/` | Code and start-up that both cores use |
| `src/test/` | Small test images for clocks and the two cores |
| `include/` | `board_config.h` holds every constant, `board_pins.h` every pin, `boot_map.h` the flash layout |
| `ldscripts/` | Memory layout of each core |
| `DATA/` | Netlist, [memory map](DATA/MEMORY_MAP.md), [panel link protocol](DATA/PANEL_LINK.md) |
| `test/` | Tests of the portable code, run on a PC |
| `pc/` | Display model and screen renderer for a PC |
| `tools/` | Build checks, update file, programming, serial console |
| `sdcard/` | `FONTS.BIN`, goes in the top folder of the microSD card (FAT32) |
| `licenses/` | Licences of the fonts, the WCH chip library and newlib |

## Build

You need [PlatformIO](https://platformio.org/), the [CH32V platform](https://github.com/Community-PIO-CH32V/platform-ch32v) and Python 3. Set `PLATFORMIO_BUILD_DIR` to the folder for the build output.

```
cd firmware/main-h417
pio run
```

This builds both cores and the loader. The end of the log lists how full each memory region is.

## Put it on a board

A unit that runs takes a `.pafw` file through the app, see [Update a unit](../README.md#update-a-unit).

A blank board needs a WCH-LinkE programmer on the debug header and PlatformIO's upload target of `main_v3f`. It writes the loader and both images. Keep one programmer connected while you do it.
