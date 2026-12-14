# F23 / F24 PC side: lcdsim, shot_rx, lcd_compare, screen board

The real `src/display/` code (Ili9488, Gfx, TestScreens, Shot) runs on the PC through `LcdBus_pc` into a
software ILI9488 and renders exact PNGs. Board shots come back over the console port and compare pixel for pixel.
No board, no COM port, no flash, no commit was used.

## Files (all new, `firmware/main-h417/`)

| File | What |
|---|---|
| `pc/Ili9488Model.{h,cpp}` | software ILI9488, 8080 8-bit write-only |
| `pc/LcdBus_pc.cpp`, `pc/LcdBusPc.h` | PC backend of `include/LcdBus.h` (data completes at once, reset and TE simulated) |
| `pc/png_write.{h,cpp}` | PNG writer, stored deflate, CRC-32 and Adler-32 |
| `pc/render_main.cpp` | `lcdsim.exe` |
| `pc/build.bat` | MSVC build to `D:/pio-build/PowerAnalyzer-lcdsim/` |
| `pc/tests/model_tests.cpp` | model and PNG unit tests (`lcdtests.exe`) |
| `tools/shot_rx.py`, `tools/shot_fake.py`, `tools/lcd_compare.py`, `tools/lcd_png.py` | board shot receiver, fake stream, compare, PNG glue |
| `tools/lcd_selftest.py` | whole loop self-test |
| `tools/lcd_board.py`, `pc/board/` | screen board |

## Model rules ([V] datasheet, [I] inferred, not measured on a panel)

- Commands: SWRESET, SLPIN/OUT, NORON, INVON/OFF, DISPON/OFF, CASET, PASET, RAMWR, RAMWRC, TEON/OFF, MADCTL, COLMOD.
  Anything else (gamma, power, B1h frame rate) is counted and logged, not modelled. Only B1h occurs in the init.
- COLMOD 0x66: 3 bytes per pixel, top 6 bits used. 0x55: 2 bytes, high byte first; 565 to 666 repeats the top bit [I]. 0x77 as 0x66 [I].
- Pixel pointer runs along the logical x, wraps inside CASET/PASET, wraps to the window start at the end [V].
- MADCTL: MV transposes, then MX and MY mirror the GRAM address [I]. ML and MH change refresh order only, no visible effect [I].
- BGR swaps R and B in the chip; the picture is right when the bit matches the glass. Glass defaults to the board config BGR [I].
- Display off or sleep shows black [I]. SWRESET resets registers and keeps GRAM [I]. Power-up GRAM is black here (random on silicon).
- Reset: bus bytes are ignored while RESET is asserted; release restarts the model.
- Byte-stream log: `lcdsim --log FILE`.

## ACCEPTANCE

| # | Item | Result | Evidence |
|---|---|---|---|
| 1 | lcdsim builds with MSVC /W4, zero warnings from pc/ | PASS | `pc\build.bat`: `cl /std:c++17 /W4 /EHsc` over `pc\*.cpp` and `src\display\*.cpp`. Full build log has 0 lines containing "warning". Last line `BUILD OK`. Log: `D:/BetterSPICE-temp/agents/lcd-pc/build.txt` |
| 2 | Model unit tests | PASS | `lcdtests.exe`: `110 checks, 0 wrong` / `TESTS PASS`. Covers COLMOD 0x66 and 0x55 fills, all 8 MY/MX/MV combinations (two logical corners each, exactly one lit pixel, logical round trip), BGR on RGB and BGR glass, CASET/PASET window with wrap (including single-row), RAMWRC continue and RAMWR restart, SWRESET and hardware reset clearing state, INV, display off and sleep, unmodelled commands, bad window refused |
| 3 | PNG writer output decodes, CRC and Adler valid | PASS | Test PNGs (7x5 and 320x480, which needs several stored blocks) checked with Python: every chunk CRC, `zlib.decompress` (checks Adler), PIL decode equals the raw rows. Known values CRC-32("123456789") = 0xCBF43926 and Adler-32("Wikipedia") = 0x11E60398 checked in `lcdtests`. Screens also read back by `lcd_png.read_png` in the self-test |
| 4 | lcdsim renders every TestScreens screen from the real code | PASS | `lcdsim --list` gives bars, font, grid, home. PNGs in `D:/pio-build/PowerAnalyzer-lcdsim/screens/` (480x320, rotation 1 from `board_config.h`), each looked at with Read, see below. Run: 0.4 s simulated per screen, 0 model warnings |
| 5 | shot_rx decodes RGB565 and RGB666 to the same PNG as lcdsim, rejects a bad CRC | PASS | `tools/lcd_selftest.py`: lcdsim writes SHOT streams (framing by the board's own `Shot::header` and `Shot::crc32`; RGB565 = frame buffer little-endian), shot_rx decodes, lcd_compare: 0 differing pixels for bars, font, grid, home in both formats (8 of 8). Flipped payload bit: `bad CRC rejected`. Output: `D:/BetterSPICE-temp/agents/lcd-pc/selftest.txt` |
| 6 | Screens on a ui-mockup board | PASS | `pc/board/` has 4 screens (page, snap spec, preview) taken with `snap.mjs`. Served on 127.0.0.1:5197 and checked headless: list page, `home.html` 200 with the notes overlay, then stopped. Start command in section "How to" |
| 7 | How-to for the owner | PASS | Section "How to" below |

### What each screen shows (Read of the PNG)

- `bars`: top row eight bars, white, yellow, cyan, green, magenta, red, blue, black, label "BARS: W Y C G M R B K"; below four ramps, R (black to red), G, B, and grey, each labelled. Matches the intent: R/B order and byte order readable. The colours come out as labelled with glass = board BGR setting.
- `font`: the 8x16 ASCII sheet at 1x (three rows, 0x21 to 0x7E), "Ag 2x" at 2x in orange, "0.1 mV" on a grey box, readout digits big (44 px) in white and mid (23 px) in green, then two caption lines. Matches a font sheet.
- `grid`: 40 px grid, thin border, diagonals, an orange centre cross, "480 x 320" at the centre, corner labels TL red, TR green, BL blue, BR orange. Matches the alignment and rotation screen. Landscape and the corner order are as drawn.
- `home`: SCREEN-01. Top bar (OUT ON, CV, HOME, REC, USB3, 34 C), VOLTAGE tile 3.3002 V with SET/ERROR/RANGE, CURRENT tile 12.462 mA with LIMIT/RANGE/RES, POWER, CHARGE, ENERGY tiles, side buttons RANGE, RESET Q, HOLD, bottom tabs HOME, GRAPH, STATS, LOG, SETUP with HOME selected. Matches the home layout.

## Findings for the board side

- No portability error: `src/display/*.cpp` and `Shot.cpp` build unchanged with MSVC /W4.
- `lcdsim` runs `Ili9488::task(now)` and `Gfx::task()` once per simulated ms until `Ili9488::ready()`, then until the dirty rectangle is flushed; each screen is a full flush.
- Colour: the driver widens 565 to 8 bits and the panel keeps the top 6, which equals the model's 565 to 666 rule, so board shot and PC render agree.
- Bench checks (cannot be settled on the PC): `CFG_LCD_BGR` against the real glass, MX/MY direction of rotation 1 (the model's order of transpose and mirror is [I]), RGB565 byte order of the board's `shot` (assumed little-endian as `Shot.h` states; `shot_rx.py --be` reads the other order).

## How to

Build (about 15 s):

    pc\build.bat

Render:

    D:\pio-build\PowerAnalyzer-lcdsim\lcdsim.exe --list
    D:\pio-build\PowerAnalyzer-lcdsim\lcdsim.exe --screen home --out home.png
    D:\pio-build\PowerAnalyzer-lcdsim\lcdsim.exe --all --outdir D:\pio-build\PowerAnalyzer-lcdsim\screens

Options: `--view physical` (the 320x480 glass), `--rot N`, `--glass rgb|bgr`, `--log FILE`.

View on the board:

    python tools\lcd_board.py
    node C:\Users\CIA\.claude\tools\ui-notes\server.mjs --name powera-lcd --dir "<main-h417>\pc\board" --port 5197

Then http://localhost:5197/ . After a code change: render again, then `python tools\lcd_board.py --why "Your note N: ..."`.

Take a board shot and compare (board on the console port):

    python tools\shot_rx.py COM7 921600 board.png
    python tools\lcd_compare.py D:\pio-build\PowerAnalyzer-lcdsim\screens\home.png board.png diff.png

`lcd_compare` prints the differing pixel count and writes `diff.png`; exit 0 only when identical. Self-test without a board:

    python tools\lcd_selftest.py

STATUS: SOLVED
