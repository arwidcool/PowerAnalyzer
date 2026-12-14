# F26 display fonts: Barlow and JetBrains Mono, 4-bit anti-aliased, tuned for the panel pixels

2026-12-14. Build and PC render only. Nothing flashed, no board, no COM port, no commit.
Marks: [V] verified here, [I] inferred, [HW] needs the board.

## What was built

| File | What |
|---|---|
| `tools/gen_lcd_font.py` | Generator. Unpacks the brand woff2 files, rasterises with FreeType (light autohint), writes `src/display/Fonts.cpp`. Venv: `D:/BetterSPICE-temp/agents/fonts/venv` (freetype-py 2.5, fonttools, brotli) |
| `src/display/Fonts.{h,cpp}` | `Fonts::Font` (glyph table, code points, 4-bit RLE data, asc/desc, cap, digit advance, tracking). Six Barlow/mono fonts plus `kSmallT` (same bitmaps, 1 px tracking). Generated, never edited |
| `src/display/Gfx.{h,cpp}` | `num(x,y,s,Font,fg,bg)` and `numW` draw UTF-8 text with alpha blended over the frame buffer; `text()` / `textW()` keep their API and now draw `kMono` (scale = pixel replication); `pixelA()` added. Portable, no board headers |
| `src/display/TestScreens.{h,cpp}` | `home` rebuilt one for one from `pc/board/home-v2.src.html`; `font` (every font, one line each); `font-xl`, `font-value`, `font-label`, `font-small`, `font-tiny`, `font-mono` (full glyph set, tabular digits, confusable pairs) |
| `pc/FontMetrics.*`, `pc/GfxShim.cpp`, `pc/GfxLog.h`, `pc/GfxLogged.cpp`, `pc/render_main.cpp` | Follow the new Font type (text log carries the font name, metrics for every font) |
| `licenses/LICENSE-Barlow.txt`, `licenses/LICENSE-JetBrainsMono.txt` | The OFL texts of the two families, copied from the font folders |

Not touched: `LcdBus.h`, the H417 bus driver, `Shot`.

## 1. Sources and licence

| Family | Files read in place (BetterSPICE Branding/assets/fonts) | Version |
|---|---|---|
| Barlow | `barlow/barlow-latin-600-normal.woff2`, `barlow/barlow-latin-700-normal.woff2` | 1.408, (c) 2017 The Barlow Project Authors |
| JetBrains Mono | `jetbrains-mono/jetbrains-mono-latin-500-normal.woff2` | 2.211, (c) 2020 The JetBrains Mono Project Authors |

- Both are SIL OFL 1.1. Neither licence header names a Reserved Font Name [V, read]. The generated bitmaps are modified versions of the Font Software; `Fonts.cpp` carries the credit and licence line, the licence texts are in `licenses/`.
- No brand document was copied. Only the two licence files.
- Missing from the Latin subsets: Delta, Omega and the right arrow (Barlow), the same three in JetBrains Mono. The generator builds them as outlines from the font's own stem width and bar thickness (Delta: triangle ring, Omega: ring with legs and feet, arrow: bar and head). Every other glyph is the font's own. The installed Barlow Regular and Bold were checked and not used: their Omega and Delta have different point counts, so they cannot be interpolated to 600.
- Brand weights used: Barlow 600 and 700 (the home mockup v2 uses nothing else), JetBrains Mono 500. 500 and 800 are in the generator table but no screen uses them, so they are not in the build.

## 2. Size set

Sizes follow the owner's home mockup v2 (CSS px = em) and the F25 minimums (`reports/F25-legibility-report.md`, rule block). Cap = 0.70 em, x-height = 0.51 em. The generator searches the em within 1.5 percent below the CSS size for the value where the hinted cap and x-height are both whole and equal the design values (32 px becomes 31.5: at 32.0 the autohinter rounds the cap to 23 and x-height to 17).

| Font | Face, weight | em px (CSS) | Cap px | Cap mm | Cap arcmin at 70 cm | x-height px | Class and F25 minimum | Meets F25 |
|---|---|---|---|---|---|---|---|---|
| `kXL` | Barlow 700 | 54.0 (54) | 38 | 5.81 | 28.6 | 28 | primary readout: min 30 px, target 40 | min yes, target no (38) |
| `kValue` | Barlow 600 | 31.5 (32) | 22 | 3.37 | 16.5 | 16 | secondary value: min 22 (caps, digits); mixed case needs x-height 16 for the label class | yes, both |
| `kLabel` | Barlow 600, tracking 1 px | 23.0 (23) | 16 | 2.45 | 12.0 | 12 | label, unit, status: min 16 (caps, digits) | yes for caps and digits; lower case x-height 12 is under 16 |
| `kSmall` / `kSmallT` | Barlow 600 | 19.0 (19) | 13 | 1.99 | 9.8 | 10 | owner mockup v2: pills, key names, tabs | below F25 label min 16 (owner size) |
| `kTiny` | Barlow 600 | 17.0 (17) | 12 | 1.84 | 9.0 | 9 | owner mockup v2: key sub-lines | below F25 label min 16 (owner size) |
| `kMono` | JetBrains Mono 500, 18 px cell | 30.0 | 22 | 3.37 | 16.5 | 17 | identifiers, console: label min 16 for lower case x-height | yes |

Arcmin = mm / 700 x 3437.75. Readout M of the brief is `kValue` (the mockup's tile value). Nav/tab and small are `kSmall`/`kSmallT`, the sizes the owner set in the mockup; F25's own nav minimum (22) does not fit five 92 px cells and was overruled by the mockup. `tools/lcd_legibility.py` on the new `home`: 37 texts, 6 PASS, 13 MIN, 18 CHANGE. Those rows are the 19 and 17 px text of the mockup and the 23 px lower-case units; the font set offers the compliant sizes (`kValue`, `kLabel`) where the layout has room.

## 3. Anti-aliased rendering and tabular figures

- Glyph = w x h pixels of 4-bit alpha, run-length tokens `(alpha << 4) | (run - 1)`, run 1 to 16. Coverage is bent by a curve (exponent 0.85 for 30 px and up, 0.70 below) so light text on the dark ground has the weight of the browser mockup [V by ink totals, section 6].
- `Gfx::draw` blends each non-zero alpha over the frame-buffer pixel: alpha 15 writes the colour, 1 to 14 mixes in 5/6/5 bit channels (`mixA`). Works with `kNone` or an explicit background. No H417 header in `Gfx.cpp`; both builds compile it [V].
- Both builds: `lcdsim` renders through the real `Gfx.cpp` (PNG viewed); `pio run -e main_v3f` compiles the same file for the V3F [V].
- Tabular figures: the font's own `tnum` glyphs (Barlow substitution table read from the GSUB lookup), each centred in one advance. Measured from the generated tables [V]:

| Font | Advance of 0 to 9 (all ten equal) | Ink width of 0 | Ink width of O |
|---|---|---|---|
| `kXL` | 29 | 26 | none (digits only) |
| `kValue` | 17 | 15 | 18 |
| `kLabel` | 12 | 11 | 13 |
| `kSmall` | 10 | 8 | 9 |
| `kTiny` | 9 | 8 | 9 |
| `kMono` | 18 (every glyph) | 13 | 12 |

  The `font-*` screens draw `1111111111` over `0000000000`: both end at the same x (looked at, section 5).
- Glyphs: ASCII 32 to 126, micro, degree, plus-minus, middle dot, multiplication, minus U+2212, en dash, Delta, Omega (U+2126 maps to it), arrow. `kXL` has only `0-9 . , : + - U+2212 degree` and space; `kMono` has ASCII, micro, degree, plus-minus, middle dot, minus (no Delta, Omega, arrow).

## 4. Pixel tuning (measured from the generated tables)

Method per size: em chosen so the hinted cap and x-height are whole; per glyph the outline is stretched horizontally so its width is whole pixels, with a stem-based factor (whole-pixel `H` stem) and the left edge moved to a pixel boundary.

| Font | Cap rows (hinted) | x-height rows | Baseline | Stem of H, px | Edge pixels of the stem |
|---|---|---|---|---|---|
| `kXL` | 38 | 28 | whole | 7.87 (digit 1) | 13/15, then full: 0.13 px soft |
| `kValue` | 22 | 16 | whole | 4.00 | full, full, full, full |
| `kLabel` | 16 | 12 | whole | 3.07 | full x3, 1/15 |
| `kSmall` | 13 | 10 | whole | 2.20 | full x2, 3/15 |
| `kTiny` | 12 | 9 | whole | 2.20 | full x2, 3/15 |
| `kMono` | 22 | 17 | whole | 3.00 | full x3 |

Top row of T and H at alpha 15 and bottom row of H at alpha 15 in every font: flat tops and feet sit on pixel rows, no half-lit row [V]. The stems of `kSmall` and `kTiny` carry a faint third pixel (3/15, 20 percent); the rest are whole or within 0.1 px.

Confusable pairs, looked at on 4x nearest-neighbour crops of `font-value` (`cv.png`) and `font-mono`:

| Pair | Result |
|---|---|
| 0 and O | Barlow: 0 is 15 px wide, O is 18 (value); same ratio in every size. JetBrains Mono: 0 is 13 wide with its inner mark, O is 12 |
| 1, l, I, bar | 1 has the flag, I is a plain bar, l is taller than I by the ascender, bar is longer and descends |
| 5 and S, 8 and B | 5 has the flat top and vertical stroke, S none; 8 is two bowls, B has the straight stem |
| Minus, hyphen, en dash | Three widths: hyphen (short), minus U+2212 (as wide as plus and digit), en dash (longer). Readouts use U+2212 |
| Decimal point and units | Point is a round dot of the stem width in every size; `mA`, `mWh`, `µA` read at 1x in the `home` crops |

## 5. Review rounds (render, look, change)

Each round: `lcdsim --all`, PNGs read with the Read tool, crops enlarged 4x or 8x nearest-neighbour. Files in `D:/BetterSPICE-temp/agents/fonts/r1 ... r13`.

| Round | What was looked at | Found | Changed |
|---|---|---|---|
| 1 (`r1`) | `home`, `font`, `font-text` crop | Fonts render; layout overflows at the F25 sizes (tabs 94 px in 92 px cells, side-key text over the border, tile units over the captions); Delta read as a solid triangle | F25 sizes applied; Delta stroke thinned and widened |
| 2 to 7 (`r2` to `r7`) | `home` after each change | Row labels and values collided; tile unit and caption overlapped three times | Row columns moved; unit and caption joined on one line |
| 8 (`r8`) | `home` against the owner's `home-v2` 1x browser shot, side by side | Layout matches; ink 5 to 8 percent lighter than the browser; eyebrows 1 px low | Coverage curve added (0.85 / 0.70) |
| 9 to 10 | ink totals per region (`ink.py`) | big digits 0.95, keys 0.95, tabs 0.96 of the browser | Small fonts curve 0.70 |
| 11 (`r11`) | cap analysis from the tables | Cap measured 23 and a half-lit top row at 32 px: FreeType skips the autohinter once a transform is set | Outline hinted first, then stretched with `FT_Outline_Transform`; em search so cap and x-height are both whole |
| 12 to 13 (`r12`, `r13`) | `home` bounding boxes against the browser | baselines 1 px low | Baselines moved up 1 px; final render, bounding boxes within 1 px |

## 6. Home screen against the mockup (one for one)

Reference: `pc/board/home-v2.html` loaded in headless Chrome at 480 x 320, 1x, device scale 1, scale mode "1x" (`ref/home-v2-1x.png`). Firmware: `lcdsim` render of `home` (`r13/home.png`). Side by side: `D:/BetterSPICE-temp/agents/fonts/sbs13.png` (left firmware, right browser).

Structure taken from the HTML: status pills y 0 to 24 (capsules, 7 px dots); VOLTAGE (orange border) and CURRENT cards 402 x 84 at x4, y28 and y116; readout bottom-left (Barlow 700, 54 px, 38 px digits), unit 32 px muted, divider at x250, SET / LIMIT eyebrow above a 32 px value; POWER and ENERGY tiles 199 x 82 at y204; right keys 66 x 84 at x410 (RANGE / AUTO / 30 mA, RESET / ENERGY, HOLD / OFF; 19 and 17 px); bottom keys five 92 x 28 at y290, active #222 with a 2 px orange underline. Colours ground #0D0D0D, surface #1A1A1A, rule #2A2A2A, muted #888, accent #FF6B00, 2 px radius. Baselines are box top + 0.9 em (line-height 1).

Bounding boxes of the ink, firmware against browser (x0, y0, x1, y1):

| Item | Firmware | Browser |
|---|---|---|
| VOLTAGE | 14, 39, 115, 54 | 14, 39, 108, 54 |
| 3.3002 | 13, 64, 196, 101 | 12, 64, 196, 101 |
| V unit | 180, 80, 196, 101 | 180, 80, 196, 101 |
| SET | 268, 47, 310, 62 | 268, 47, 307, 62 |
| 3.3000 V | 268, 72, 381, 93 | 268, 71, 379, 93 |
| POWER | 15, 217, 93, 232 | 14, 217, 89, 232 |
| 41.12 mW | 14, 250, 119, 271 | 13, 249, 119, 271 |
| AVG | 150, 217, 192, 232 | 151, 217, 191, 232 |
| RANGE | 412, 42, 472, 54 | 412, 42, 473, 54 |
| AUTO | 423, 66, 463, 77 | 423, 66, 462, 77 |
| 30 mA | 421, 89, 465, 100 | 420, 89, 465, 100 |
| HOME | 6, 299, 89, 315 | 6, 299, 89, 315 |
| OUT ON | 30, 7, 84, 19 | 30, 7, 85, 19 |
| 34 °C | 436, 4, 465, 19 | 436, 4, 466, 19 |

- Every box is within 1 px in y and within 3 px in x, except the 23 px eyebrows (VOLTAGE, POWER), 7 and 4 px wider: the browser letter-spacing is 0.69 px, the font tracks 1 px, and the 23 px glyphs are stretched 12 percent so the stem is 3 whole pixels [V].
- Pixels that differ by more than 48 grey levels: 8,459 of 153,600 (5.5 percent): text anti-aliasing and the capsule rings.
- Ink totals (firmware / browser): eyebrow 1.06, big readout 0.99, value 0.94, tiles 0.98, keys 0.92, tabs 0.93, status 0.85. The browser draws slightly heavier small text and capsule borders.
- The mockup CSS paints `30 mA` muted (`.ks` after `.o`), so the firmware draws it muted too.
- Edits to the mockup layout: none.

## 7. Memory

Generated data, bytes (token data + glyph table at 8 B + code point table at 2 B), all `LCD_DATA` (`.data.lcd_fonts`):

| Font | Glyphs | Data | Glyph table | Code points | Font object | Total |
|---|---|---|---|---|---|---|
| `kXL` | 18 | 2,638 | 144 | 36 | 24 | 2,842 |
| `kValue` | 105 | 10,403 | 840 | 210 | 24 | 11,477 |
| `kLabel` | 105 | 7,525 | 840 | 210 | 24 | 8,599 |
| `kSmall` (+ `kSmallT`, 24 B) | 105 | 5,529 | 840 | 210 | 48 | 6,627 |
| `kTiny` | 105 | 5,165 | 840 | 210 | 24 | 6,239 |
| `kMono` | 100 | 9,763 | 800 | 200 | 24 | 10,787 |
| Total (plus `kAll`, 24 B) | | | | | | 46,595 |

Where they live: the same 512 KB shared SRAM as `.data` (copied from flash by the startup), not in the full 64 KB RAM_CODE region; reason as in the F23/F24 report: zero-wait fetch and load, and RAM_CODE has no room. Flash holds the initial image, so every byte counts twice (flash and SRAM).

Sizes after `pio run -e main_v3f` (`size -A` and PIO) [V]:

| Item | Before F26 (F23/F24 report) | Now | Limit |
|---|---|---|---|
| V3F RAM (PIO) | 394,984 | 442,332 | 524,032 |
| V3F flash (PIO) | 69,900 | 117,136 | 131,072 |
| V3F `.highcode` (RAM_CODE) | 57,024 | 59,532 | 65,536 |
| V3F `.data` | 12,332 | 57,060 | |
| V3F `.bss` | 323,032 | 323,144 | |
| V5F RAM / flash | 3,436 / 1,468 | 3,436 / 1,468 | 392,704 / 262,144 |

Notes [V from `nm` and `objdump -h`]: V3F flash headroom is 13,936 B. RAM_CODE headroom fell from about 8.5 KB to 6.0 KB: about 1.8 KB of string literals and tables of `TestScreens.o` and `Fonts.o` land in `.rodata` (the linker script puts all `.rodata` in RAM_CODE) plus the inline `Gfx::clear`; the glyph data and all display code are outside it. Moving the strings needs a linker change, which this item did not make.

## 8. Build

- `pio run -e main_v3f`: `fw_rules: clean` (V3F and V5F pre-gate), `main_v5f SUCCESS`, `main_v3f SUCCESS`, no `warning` line in the log (`D:/BetterSPICE-temp/agents/fonts/pio5.log`) [V].
- `pc\build.bat`: `lcdtests` and `lcdsim` at `/W4`, no warning, `BUILD OK` [V].

## ACCEPTANCE

| # | Item | Result | Evidence |
|---|---|---|---|
| 1 | Fonts from the brand Barlow and JetBrains Mono files, licence handled | PASS | Section 1: files `barlow-latin-600/700-normal.woff2` (Barlow 1.408) and `jetbrains-mono-latin-500-normal.woff2` (2.211) read in place from the branding folder, no brand document copied; OFL texts in `licenses/`, credit and licence line in `Fonts.cpp`; neither family names a Reserved Font Name. Delta, Omega and arrow are built by the generator because the Latin subsets lack them |
| 2 | Size set table with class minimums | PASS | Section 2: name, face, weight, px, cap px / mm / arcmin at 70 cm for all six fonts. `kXL`, `kValue`, `kLabel`, `kMono` meet their F25 class minimum; `kSmall` (13 px cap) and `kTiny` (12 px cap) are the sizes the owner set in home mockup v2 and are below the F25 label minimum of 16 px, stated in the table |
| 3 | 4-bit anti-aliased rendering on both builds, tabular figures | PASS | Section 3: `Gfx::draw` blends 4-bit alpha over the frame buffer, compiled by MSVC (`lcdsim` PNGs) and by the V3F toolchain (`main_v3f SUCCESS`); width table: digits 0 to 9 have one advance in every font (29, 17, 12, 10, 9, 18); `1111111111` and `0000000000` end at the same x on the `font-*` screens |
| 4 | Pixel tuning table and confusable pairs | PASS | Section 4: cap rows 38, 22, 16, 13, 12, 22 and x-heights 28, 16, 12, 10, 9, 17 whole, flat tops and feet at alpha 15; H stems 4.00, 3.07, 3.00 (value, label, mono), 2.20 (small, tiny), digit 1 stem 7.87 (xl); crops of 0/O, 1/l/I, 5/S, 8/B, minus / hyphen / en dash described |
| 5 | `font` and `home` updated, rendered, looked at, three or more review rounds | PASS | Sections 5 and 6: 13 rounds logged, `home` built one for one from `pc/board/home-v2.src.html` and compared with a 1x headless Chrome shot (bounding boxes within 1 px in y, 8,459 of 153,600 pixels differ by more than 48 grey levels); `font` plus six `font-*` glyph-set screens rendered and read |
| 6 | Memory per font, total, where, map sizes of both cores | PASS | Section 7: bytes per font, 46,595 B in all, in `.data.lcd_fonts` (shared SRAM); V3F RAM 442,332 of 524,032, flash 117,136 of 131,072, `.highcode` 59,532 of 65,536; V5F RAM 3,436 and flash 1,468, unchanged |
| 7 | `pio run -e main_v3f` passes, fw_rules clean, no new warnings; `pc/build.bat` clean at /W4 | PASS | Section 8: `main_v5f SUCCESS`, `main_v3f SUCCESS`, `fw_rules: clean` twice, zero warning lines; `pc\build.bat` `BUILD OK` with no warning at `/W4` |

STATUS: SOLVED
