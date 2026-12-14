# F25 legibility: is the UI big enough to read on the panel

Panel ER-TFT035-6: 480 x 320 visible, 73.44 x 48.96 mm, so 0.153 mm per pixel. Read at 70 cm (design) and 50 cm.
Every text the UI draws is measured: size in px and mm, visual angle in arc minutes, contrast, stroke width, a verdict
and the smallest size that passes. Result in one line: at 70 cm only the two big readouts of the current home screen meet the
standard; the UI spec mockups reach the floor on three texts only; most labels and values are about half the angle they need.

No board, no flash, no COM port, no commit. Nothing in `src/display/`, `src/board/` or `include/` was edited.

## Files (new, `firmware/main-h417/`)

| File | What |
|---|---|
| `pc/GfxLogged.cpp`, `pc/GfxShim.cpp`, `pc/GfxLog.h` | draw log, PC build only: the unchanged `src/display/Gfx.cpp` is compiled inside `GfxLogged.cpp` with `text` and `num` renamed; `GfxShim.cpp` defines the real `Gfx::text` and `Gfx::num`, records font, scale, string, box, fg and background, then calls the real code. No hook is needed in `Gfx` |
| `pc/FontMetrics.{h,cpp}` | cap height, x-height, stem and bar width measured from the real bitmaps in `Fonts.cpp` (mono bits and the run-length readout fonts) |
| `pc/render_main.cpp` | `lcdsim --textlog FILE` writes the text runs and font metrics as JSON |
| `tools/lcd_legibility.py` | light glue: reads the JSON and the 8 SVG mockups, writes `legibility.json`, `items.csv`, `tables.md` |
| `tools/lcd_real_template.html`, `tools/lcd_board.py` | true-size board pages with the overlay, plus the 8 mockups on the board |
| `reports/F25-items.csv` | every text item (465 rows), all columns |

Background of a text with no explicit background colour is the commonest pixel in its box before drawing. Colours are taken after RGB666 quantisation (top 6 bits, widened as the panel does). SVG metrics come from the Barlow TTFs (cap 0.700 em, x-height 0.506 to 0.514 em, weights interpolated); SVG text boxes use the TTF advance widths. JetBrains Mono is not installed on this PC: mockup text in Mono uses 0.73 / 0.55 em cap / x-height [I].

## Thresholds and sources

Character height is measured as the standard defines it: the x-height for text with lower case, and the capital or digit height for text with none (that is larger than the x-height, so it is lenient) [I]. Visual angle = 2 atan(h / 2d).

| Rule | Value | Source |
|---|---|---|
| Minimum character height, body text | 16 arcmin (x-height) | BSR/HFES 100-2026 public-review draft, 4.9.1 [V] (text read from the HFES PDF) |
| Comfortable reading | at least 22 arcmin; keep body text below 30 | same, 4.9.1 [V] |
| Speed of recognition unimportant (footnotes) | as low as 12 arcmin; warnings and essential information larger | same, 4.9.1 [V] |
| Text with contrast below 3:1 | 30 arcmin or more | same, 4.9.1 [V] |
| Display luminance contrast | at least 3:1 (max / min luminance) | same, 4.8.3 [V] |
| Stroke width | 10 to 16 percent of character height, at least 1 px | same, 4.9.3 [V] |
| Viewing distance note | 16 arcmin = 2.3 mm at 500 mm; 20 to 22 arcmin improves readability | same, Note 2 on viewing distance [V] |
| Text contrast, normal text | 4.5:1 (large text 3:1; large = 18 pt or 14 pt bold, about 24 or 18.5 px) | WCAG 2.1 SC 1.4.3 [V] (read at w3.org) |
| Contrast formula | WCAG relative luminance, sRGB, ratio (L1 + 0.05) / (L2 + 0.05) | WCAG 2.1 definition [V] |
| ISO 9241-303:2011, ANSI/HFES 100-2007 | 16 arcmin minimum, 20 to 22 arcmin preferred | not read: the standards are paid. The HFES draft above carries the same numbers; a 2024 ophthalmology paper cites both standards (abstract only) [I] |
| MIL-STD-1472 | not read, not used | [I] |

The HFES text read is the 2026 public-review draft, not the published 2007 edition; the numbers may change before publication.

Classes and the angle each needs (class mapping and the 30 arcmin primary target are our choice from the 4.9.1 text [I]):

| Class | Floor (arcmin) | Target (arcmin) | Floor px / mm at 70 cm | Target px / mm at 70 cm | Floor px / mm at 50 cm |
|---|---|---|---|---|---|
| primary readout (V, I) | 22 | 30 | 29.3 / 4.48 | 39.9 / 6.11 | 20.9 / 3.20 |
| secondary value (tiles, set values, stats) | 16 | 22 | 21.3 / 3.26 | 29.3 / 4.48 | 15.2 / 2.33 |
| nav/tab (soft-key labels) | 16 | 22 | 21.3 / 3.26 | 29.3 / 4.48 | 15.2 / 2.33 |
| label (captions, units, status text) | 12 | 16 | 16.0 / 2.44 | 21.3 / 3.26 | 11.4 / 1.75 |

Contrast: floor 3:1, target 4.5:1; below 3:1 the text must reach 30 arcmin. Verdict per text: PASS (size and contrast at target), MIN (at the floor, below target), CHANGE (below the floor). Class rule: font `big` or SVG size 40 px and up is primary; text on the bottom band (y 292 and down) or the right soft-key column is nav/tab; `mid` font or text with digits and no capitalised word of three letters or more is a secondary value; the rest is a label.

Fonts in `Fonts.cpp`, measured (character height px, angle at 70 cm / 50 cm, stroke):

| Font | Height px | Arcmin 70 / 50 cm | Stroke px (percent) | Meets (70 cm) |
|---|---|---|---|---|
| small x1 (8x16 mono) | cap 9, x 7 | 6.8 / 9.5, x 5.3 / 7.4 | 1 (11 %) | no class |
| small x2 | cap 18, x 14 | 13.5 / 18.9, x 10.5 / 14.7 | 2 (11 %) | label floor for capitals and digits only |
| small x3 | cap 27, x 21 | 20.3 / 28.4, x 15.8 / 22.1 | 3 (11 %) | secondary and nav floor for capitals and digits; label target; lower case 0.2 arcmin short of the 16 floor |
| small x4 | cap 36, x 28 | 27.1 / 37.9, x 21.0 / 29.5 | 4 (11 %) | secondary and nav target for capitals and digits, label target; lower case at the secondary floor |
| mid (Barlow Bold digits) | digit 21 | 15.8 / 22.1 | 4 (19 %) | secondary floor missed by 0.2 arcmin (needs 22 px) |
| big (Barlow Bold digits) | digit 40 | 30.1 / 42.1 | 7 (18 %) | primary target |

### Summary (verdict counts)

| screen | texts | 70 cm: PASS / MIN / CHANGE | 50 cm: PASS / MIN / CHANGE |
|---|---|---|---|
| lcd-bars | 5 | 0 / 0 / 5 | 0 / 0 / 5 |
| lcd-font | 9 | 1 / 0 / 8 | 2 / 0 / 7 |
| lcd-grid | 5 | 0 / 0 / 5 | 0 / 0 / 5 |
| lcd-home | 49 | 2 / 1 / 46 | 6 / 1 / 42 |
| mock-01-home | 49 | 0 / 3 / 46 | 3 / 4 / 42 |
| mock-02-graph | 37 | 0 / 0 / 37 | 0 / 0 / 37 |
| mock-03-stats | 58 | 0 / 0 / 58 | 2 / 0 / 56 |
| mock-04-source | 47 | 0 / 0 / 47 | 0 / 3 / 44 |
| mock-05-sweep | 65 | 0 / 0 / 65 | 0 / 0 / 65 |
| mock-06-limits | 53 | 0 / 0 / 53 | 0 / 0 / 53 |
| mock-07-io | 51 | 0 / 0 / 51 | 0 / 0 / 51 |
| mock-08-system | 37 | 0 / 0 / 37 | 0 / 0 / 37 |


### Too small: current size and proposed size

| source | class | now | metric | texts | arcmin 70 cm | proposed (floor / target) | e.g. |
|---|---|---|---|---|---|---|---|
| LCD code | secondary value | mid | digit | 4 | 15.8 | digits 22 px high / digits 30 px high | 0123456789.-+; 41.12; 1.080; 3.564 |
| LCD code | secondary value | small x1 | cap | 7 | 6.8 | small x3 / small x4 |  !"#$%&'()*+,-./0123456789:;<=>?; 34 C; 3.3000 V; 15 V |
| LCD code | secondary value | small x1 | x-height | 7 | 5.3 | small x4 / small x5 | small 8x16  big 44 px  mid 23 px; JetBrains Mono 500 / Barlow Bold, 1 bit; 480 x 320; +0.2 mV |
| LCD code | secondary value | small x2 | x-height | 2 | 10.5 | small x4 / small x5 | Ag 2x; 0.1 mV |
| LCD code | nav/tab | small x1 | cap | 10 | 6.8 | small x3 / small x4 | RANGE; AUTO; RESET Q; C J |
| LCD code | nav/tab | small x1 | x-height | 1 | 5.3 | small x4 / small x5 | off |
| LCD code | label | small x1 | cap | 24 | 6.8 | small x2 / small x3 | R; G; B; GREY |
| LCD code | label | small x1 | x-height | 8 | 5.3 | small x3 / small x4 | `abcdefghijklmnopqrstuvwxyz{/}~; TL red; TR green; BL blue |
| LCD code | label | small x2 | cap | 1 | 13.5 | small x2 / small x3 | V |
| LCD code | label | small x2 | x-height | 1 | 10.5 | small x3 / small x4 | mA |
| mockups | primary readout | Barlow 52/600 | cap | 2 | 27.4 | font-size 42 px / font-size 58 px | 3.3002; 12.462 |
| mockups | secondary value | Barlow 11/400 | x-height | 21 | 4.2 | font-size 43 px / font-size 58 px | avg 100 ms; 100 nA; 1 mA; 10 mA |
| mockups | secondary value | Barlow 11/400 | cap | 14 | 5.8 | font-size 31 px / font-size 42 px | 3.888 C · 05:12; 12.83 J · 05:12; 1 µA; 10 µA |
| mockups | secondary value | Barlow 11/600 | cap | 8 | 5.8 | font-size 31 px / font-size 42 px | 34 °C |
| mockups | secondary value | Barlow 12/400 | x-height | 24 | 4.6 | font-size 43 px / font-size 58 px | 1.132 mA; 15.81 mA; 4.4 mV; 3.74 mW |
| mockups | secondary value | Barlow 12/400 | cap | 28 | 6.3 | font-size 31 px / font-size 42 px | 1.98 µA; 3.2997 V; 3.2961 V; 3.3005 V |
| mockups | secondary value | Barlow 12/500 | cap | 4 | 6.3 | font-size 31 px / font-size 42 px | 2; 3.300; 4.200; 1.50 A |
| mockups | secondary value | Barlow 12/500 | x-height | 1 | 4.6 | font-size 42 px / font-size 58 px | 5.0 s |
| mockups | secondary value | Barlow 12/600 | x-height | 1 | 4.6 | font-size 42 px / font-size 58 px | 100 ms |
| mockups | secondary value | Barlow 12/600 | cap | 6 | 6.3 | font-size 31 px / font-size 42 px | 16.0 V; 3.20 A; 1.500 A; 85 °C |
| mockups | secondary value | Barlow 13/400 | cap | 6 | 6.8 | font-size 31 px / font-size 42 px | 3.3000 V; 15 V; 1.5000 A; 1 µA |
| mockups | secondary value | Barlow 13/400 | x-height | 3 | 4.9 | font-size 43 px / font-size 58 px | +0.2 mV; 30 mA; 4-wire |
| mockups | secondary value | Barlow 13/600 | x-height | 3 | 5.0 | font-size 42 px / font-size 58 px | 1 s; 10 s; 60 s |
| mockups | secondary value | Barlow 16/600 | cap | 4 | 8.4 | font-size 31 px / font-size 42 px | 1.5000; 16.0; 100; 4.95 W |
| mockups | secondary value | Barlow 22/600 | cap | 2 | 11.6 | font-size 31 px / font-size 42 px | 3.3000; 1.5000 |
| mockups | secondary value | Barlow 24/600 | cap | 3 | 12.6 | font-size 31 px / font-size 42 px | 41.12; 1.080; 3.564 |
| mockups | secondary value | Barlow 28/600 | cap | 1 | 14.7 | font-size 31 px / font-size 42 px | 3.3000 |
| mockups | secondary value | Barlow 30/600 | cap | 2 | 15.8 | font-size 31 px / font-size 42 px | 1.080; 3.564 |
| mockups | secondary value | Mono 11/400 | cap | 16 | 6.0 | font-size 30 px / font-size 41 px | D0; D1; D2; D3 |
| mockups | secondary value | Mono 12/400 | cap | 3 | 6.6 | font-size 30 px / font-size 41 px | 14:22:08; 13:41:52; 13:02:17 |
| mockups | nav/tab | Barlow 11/500 | cap | 6 | 5.8 | font-size 31 px / font-size 42 px | AUTO; C · J; I; LOG |
| mockups | nav/tab | Barlow 11/500 | x-height | 12 | 4.2 | font-size 42 px / font-size 58 px | off; 10 s; 100 ms; stats+Q |
| mockups | nav/tab | Barlow 13/600 | cap | 64 | 6.8 | font-size 31 px / font-size 42 px | HOME; GRAPH; STATS; LOG |
| mockups | label | Barlow 11/400 | x-height | 6 | 4.2 | font-size 32 px / font-size 43 px | 10 s window · 400 kSPS; RMS I  3.51 mA; min/max per sample; Knob: ± digit under cursor |
| mockups | label | Barlow 11/400 | cap | 2 | 5.8 | font-size 23 px / font-size 31 px | V; A |
| mockups | label | Barlow 11/500 | cap | 96 | 5.8 | font-size 23 px / font-size 31 px | OUT ON; CV; REC; USB3 |
| mockups | label | Barlow 11/600 | cap | 10 | 5.8 | font-size 23 px / font-size 31 px | HOME; GRAPH; A; B |
| mockups | label | Barlow 12/400 | x-height | 18 | 4.6 | font-size 32 px / font-size 43 px | mW; mAh; mWh; SINE 5 Hz |
| mockups | label | Barlow 12/400 | cap | 5 | 6.3 | font-size 23 px / font-size 31 px | HOLD; STEP; —; RAMP |
| mockups | label | Barlow 12/500 | cap | 1 | 6.3 | font-size 23 px / font-size 31 px | RAMP |
| mockups | label | Barlow 12/600 | x-height | 1 | 4.6 | font-size 32 px / font-size 42 px | blocked |
| mockups | label | Barlow 12/600 | cap | 11 | 6.3 | font-size 23 px / font-size 31 px | OCP; OTP; OVP; H |
| mockups | label | Barlow 13/400 | cap | 2 | 6.8 | font-size 23 px / font-size 31 px | A; V |
| mockups | label | Barlow 13/400 | x-height | 2 | 4.9 | font-size 32 px / font-size 43 px | mV/ms; Source V |
| mockups | label | Barlow 13/600 | cap | 1 | 6.8 | font-size 23 px / font-size 31 px | RUN |
| mockups | label | Barlow 14/600 | cap | 3 | 7.4 | font-size 23 px / font-size 31 px | I; V; P |
| mockups | label | Barlow 15/400 | x-height | 2 | 5.7 | font-size 32 px / font-size 43 px | mAh; mWh |
| mockups | label | Barlow 16/400 | cap | 1 | 8.4 | font-size 23 px / font-size 31 px | V |
| mockups | label | Barlow 26/400 | cap | 1 | 13.7 | font-size 23 px / font-size 31 px | V |
| mockups | label | Barlow 26/400 | x-height | 1 | 9.9 | font-size 32 px / font-size 43 px | mA |



Reading the table: at 70 cm the floor for a label is a 16 px capital (small x2 gives 18), for a secondary value or nav label 21 px (small x3 gives 27), for a primary readout 30 px with 40 px as target. The label and value text of the home screen, drawn at 9 px caps, is 6.8 arcmin: 57 percent of the label floor and 42 percent of the secondary floor. In the mockups the 11 to 13 px Barlow text has 5.8 to 6.8 arcmin at 70 cm. At 50 cm every angle is 1.4 times larger and still not enough for text below 12 px caps.

## Per-screen tables

Items with the same class, font, colours and metric are grouped in one row; `n` counts them and `texts` lists them (long lists are cut; every item is in `reports/F25-items.csv`). The four LCD screens are the real drawing code through `lcdsim`; `bars`, `font` and `grid` are bring-up screens and are judged by the same rules. The mockups are `SMU/front-panel/08-display-ui/SCREEN-0N-*.svg`, 480 x 320.

#### lcd-bars: 5 texts, PASS 0, MIN 0, CHANGE 5

##### lcd-bars

| class | font | n | texts | char h px | mm | arcmin 70 cm (50 cm) | contrast | stroke px (%) | verdict | smallest size: floor / target |
|---|---|---|---|---|---|---|---|---|---|---|
| label | small x1 | 3 | R; G; B | 9.0 cap | 1.38 | 6.8 (9.5) | 21.0:1 #FFFFFF on #000000 | 1.0 (11%) | CHANGE | small x2 / small x3 |
| label | small x1 | 1 | GREY | 9.0 cap | 1.38 | 6.8 (9.5) | 5.2:1 #FF0000 on #000400 | 1.0 (11%) | CHANGE | small x2 / small x3 |
| label | small x1 | 1 | BARS: W Y C G M R B K | 9.0 cap | 1.38 | 6.8 (9.5) | 21.0:1 #000000 on #FFFFFF | 1.0 (11%) | CHANGE | small x2 / small x3 |

#### lcd-font: 9 texts, PASS 1, MIN 0, CHANGE 8

##### lcd-font

| class | font | n | texts | char h px | mm | arcmin 70 cm (50 cm) | contrast | stroke px (%) | verdict | smallest size: floor / target |
|---|---|---|---|---|---|---|---|---|---|---|
| primary readout | big | 1 | 0123456789.-+ | 40.0 digit | 6.12 | 30.1 (42.1) | 19.7:1 #FFFFFF on #080C08 | 7.0 (18%) | PASS | digits 30 px high / digits 40 px high |
| secondary value | mid | 1 | 0123456789.-+ | 21.0 digit | 3.21 | 15.8 (22.1) | 8.8:1 #20C759 on #080C08 | 4.0 (19%) | CHANGE | digits 22 px high / digits 30 px high |
| secondary value | small x2 | 1 | Ag 2x | 14.0 x-height | 2.14 | 10.5 (14.7) | 6.8:1 #FF6900 on #080C08 | 2.0 (14%) | CHANGE | small x4 / small x5 |
| secondary value | small x2 | 1 | 0.1 mV | 14.0 x-height | 2.14 | 10.5 (14.7) | 17.8:1 #FFFFFF on #181818 | 2.0 (14%) | CHANGE | small x4 / small x5 |
| secondary value | small x1 | 1 |  !"#$%&'()*+,-./0123456789:;<=>? | 9.0 cap | 1.38 | 6.8 (9.5) | 19.7:1 #FFFFFF on #080C08 | 1.0 (11%) | CHANGE | small x3 / small x4 |
| secondary value | small x1 | 2 | small 8x16  big 44 px  mid 23 px; JetBrains Mono 500 / Barlow Bold, 1 bit | 7.0 x-height | 1.07 | 5.3 (7.4) | 5.8:1 #8E8A8E on #080C08 | 1.0 (14%) | CHANGE | small x4 / small x5 |
| label | small x1 | 1 | @ABCDEFGHIJKLMNOPQRSTUVWXYZ[\]^_ | 9.0 cap | 1.38 | 6.8 (9.5) | 19.7:1 #FFFFFF on #080C08 | 1.0 (11%) | CHANGE | small x2 / small x3 |
| label | small x1 | 1 | `abcdefghijklmnopqrstuvwxyz{/}~ | 7.0 x-height | 1.07 | 5.3 (7.4) | 19.7:1 #FFFFFF on #080C08 | 1.0 (14%) | CHANGE | small x3 / small x4 |

#### lcd-grid: 5 texts, PASS 0, MIN 0, CHANGE 5

##### lcd-grid

| class | font | n | texts | char h px | mm | arcmin 70 cm (50 cm) | contrast | stroke px (%) | verdict | smallest size: floor / target |
|---|---|---|---|---|---|---|---|---|---|---|
| secondary value | small x1 | 1 | 480 x 320 | 7.0 x-height | 1.07 | 5.3 (7.4) | 21.0:1 #FFFFFF on #000000 | 1.0 (14%) | CHANGE | small x4 / small x5 |
| label | small x1 | 1 | TL red | 7.0 x-height | 1.07 | 5.3 (7.4) | 5.3:1 #FF0000 on #000000 | 1.0 (14%) | CHANGE | small x3 / small x4 |
| label | small x1 | 1 | TR green | 7.0 x-height | 1.07 | 5.3 (7.4) | 15.3:1 #00FF00 on #000000 | 1.0 (14%) | CHANGE | small x3 / small x4 |
| label | small x1 | 1 | BL blue | 7.0 x-height | 1.07 | 5.3 (7.4) | 2.4:1 #0000FF on #000000 | 1.0 (14%) | CHANGE | small x6 / small x4 |
| label | small x1 | 1 | BR orange | 7.0 x-height | 1.07 | 5.3 (7.4) | 7.3:1 #FF6900 on #000000 | 1.0 (14%) | CHANGE | small x3 / small x4 |

#### lcd-home: 49 texts, PASS 2, MIN 1, CHANGE 46

##### lcd-home

| class | font | n | texts | char h px | mm | arcmin 70 cm (50 cm) | contrast | stroke px (%) | verdict | smallest size: floor / target |
|---|---|---|---|---|---|---|---|---|---|---|
| primary readout | big | 2 | 3.3002; 12.462 | 40.0 digit | 6.12 | 30.1 (42.1) | 17.8:1 #FFFFFF on #181818 | 7.0 (18%) | PASS | digits 30 px high / digits 40 px high |
| secondary value | mid | 3 | 41.12; 1.080; 3.564 | 21.0 digit | 3.21 | 15.8 (22.1) | 17.8:1 #FFFFFF on #181818 | 4.0 (19%) | CHANGE | digits 22 px high / digits 30 px high |
| secondary value | small x1 | 1 | 34 C | 9.0 cap | 1.38 | 6.8 (9.5) | 19.7:1 #FFFFFF on #080C08 | 1.0 (11%) | CHANGE | small x3 / small x4 |
| secondary value | small x1 | 3 | 3.3000 V; 15 V; 1.5000 A | 9.0 cap | 1.38 | 6.8 (9.5) | 17.8:1 #FFFFFF on #181818 | 1.0 (11%) | CHANGE | small x3 / small x4 |
| secondary value | small x1 | 2 | 3.888 C 05:12; 12.83 J 05:12 | 9.0 cap | 1.38 | 6.8 (9.5) | 5.2:1 #8E8A8E on #181818 | 1.0 (11%) | CHANGE | small x3 / small x4 |
| secondary value | small x1 | 3 | +0.2 mV; 30 mA; 1 uA | 7.0 x-height | 1.07 | 5.3 (7.4) | 17.8:1 #FFFFFF on #181818 | 1.0 (14%) | CHANGE | small x4 / small x5 |
| secondary value | small x1 | 1 | avg 100 ms | 7.0 x-height | 1.07 | 5.3 (7.4) | 5.2:1 #8E8A8E on #181818 | 1.0 (14%) | CHANGE | small x4 / small x5 |
| nav/tab | small x1 | 7 | RANGE; RESET Q; HOLD; GRAPH; STATS; LOG; SETUP | 9.0 cap | 1.38 | 6.8 (9.5) | 17.8:1 #FFFFFF on #181818 | 1.0 (11%) | CHANGE | small x3 / small x4 |
| nav/tab | small x1 | 2 | AUTO; C J | 9.0 cap | 1.38 | 6.8 (9.5) | 5.2:1 #8E8A8E on #181818 | 1.0 (11%) | CHANGE | small x3 / small x4 |
| nav/tab | small x1 | 1 | HOME | 9.0 cap | 1.38 | 6.8 (9.5) | 16.3:1 #FFFFFF on #202020 | 1.0 (11%) | CHANGE | small x3 / small x4 |
| nav/tab | small x1 | 1 | off | 7.0 x-height | 1.07 | 5.3 (7.4) | 5.2:1 #8E8A8E on #181818 | 1.0 (14%) | CHANGE | small x4 / small x5 |
| label | small x2 | 1 | V | 18.0 cap | 2.75 | 13.5 (18.9) | 5.2:1 #8E8A8E on #181818 | 2.0 (11%) | MIN | small x2 / small x3 |
| label | small x2 | 1 | mA | 14.0 x-height | 2.14 | 10.5 (14.7) | 5.2:1 #8E8A8E on #181818 | 2.0 (14%) | CHANGE | small x3 / small x4 |
| label | small x1 | 3 | OUT ON; CV; HOME | 9.0 cap | 1.38 | 6.8 (9.5) | 19.7:1 #FFFFFF on #080C08 | 1.0 (11%) | CHANGE | small x2 / small x3 |
| label | small x1 | 2 | REC; USB3 | 9.0 cap | 1.38 | 6.8 (9.5) | 5.8:1 #8E8A8E on #080C08 | 1.0 (11%) | CHANGE | small x2 / small x3 |
| label | small x1 | 13 | VOLTAGE; KELVIN 4-WIRE; SET; ERROR; RANGE; CURRENT; AUTO RANGE; LIMIT; RES; POWER; CHARGE; ENERGY | 9.0 cap | 1.38 | 6.8 (9.5) | 5.2:1 #8E8A8E on #181818 | 1.0 (11%) | CHANGE | small x2 / small x3 |
| label | small x1 | 3 | mW; mAh; mWh | 7.0 x-height | 1.07 | 5.3 (7.4) | 5.2:1 #8E8A8E on #181818 | 1.0 (14%) | CHANGE | small x3 / small x4 |

#### mock-01-home: 49 texts, PASS 0, MIN 3, CHANGE 46

##### mock-01-home

| class | font | n | texts | char h px | mm | arcmin 70 cm (50 cm) | contrast | stroke px (%) | verdict | smallest size: floor / target |
|---|---|---|---|---|---|---|---|---|---|---|
| primary readout | Barlow 52/600 | 2 | 3.3002; 12.462 | 36.4 cap | 5.57 | 27.4 (38.3) | 17.8:1 #FFFFFF on #181818 | 6.1 (17%) | MIN | font-size 42 px / font-size 58 px |
| secondary value | Barlow 24/600 | 3 | 41.12; 1.080; 3.564 | 16.8 cap | 2.57 | 12.6 (17.7) | 17.8:1 #FFFFFF on #181818 | 2.8 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 13/400 | 4 | 3.3000 V; 15 V; 1.5000 A; 1 µA | 9.1 cap | 1.39 | 6.8 (9.6) | 5.1:1 #8A8A8A on #181818 | 0.9 (10%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 11/400 | 2 | 3.888 C · 05:12; 12.83 J · 05:12 | 7.7 cap | 1.18 | 5.8 (8.1) | 5.1:1 #8A8A8A on #181818 | 0.8 (10%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 11/600 | 1 | 34 °C | 7.7 cap | 1.18 | 5.8 (8.1) | 19.6:1 #FFFFFF on #0C0C0C | 1.3 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 13/400 | 2 | +0.2 mV; 30 mA | 6.6 x-height | 1.01 | 4.9 (6.9) | 5.1:1 #8A8A8A on #181818 | 0.9 (14%) | CHANGE | font-size 43 px / font-size 58 px |
| secondary value | Barlow 11/400 | 1 | avg 100 ms | 5.6 x-height | 0.85 | 4.2 (5.9) | 5.1:1 #8A8A8A on #181818 | 0.8 (14%) | CHANGE | font-size 43 px / font-size 58 px |
| nav/tab | Barlow 13/600 | 1 | HOME | 9.1 cap | 1.39 | 6.8 (9.6) | 16.3:1 #FFFFFF on #202020 | 1.5 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 13/600 | 7 | GRAPH; STATS; LOG; SETUP; RANGE; RESET Q; HOLD | 9.1 cap | 1.39 | 6.8 (9.6) | 17.8:1 #FFFFFF on #181818 | 1.5 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 11/500 | 2 | AUTO; C · J | 7.7 cap | 1.18 | 5.8 (8.1) | 5.1:1 #8A8A8A on #181818 | 1.0 (13%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 11/500 | 1 | off | 5.6 x-height | 0.86 | 4.2 (5.9) | 5.1:1 #8A8A8A on #181818 | 1.0 (19%) | CHANGE | font-size 42 px / font-size 58 px |
| label | Barlow 26/400 | 1 | V | 18.2 cap | 2.78 | 13.7 (19.1) | 5.1:1 #8A8A8A on #181818 | 1.8 (10%) | MIN | font-size 23 px / font-size 31 px |
| label | Barlow 26/400 | 1 | mA | 13.2 x-height | 2.01 | 9.9 (13.8) | 5.1:1 #8A8A8A on #181818 | 1.8 (14%) | CHANGE | font-size 32 px / font-size 43 px |
| label | Barlow 11/500 | 2 | OUT ON; CV | 7.7 cap | 1.18 | 5.8 (8.1) | 17.8:1 #FFFFFF on #181818 | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 2 | REC; USB3 | 7.7 cap | 1.18 | 5.8 (8.1) | 5.7:1 #8A8A8A on #0C0C0C | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 13 | VOLTAGE; KELVIN 4-WIRE; SET; ERROR; RANGE; CURRENT; AUTO RANGE; LIMIT; RES; POWER; CHARGE; ENERGY | 7.7 cap | 1.18 | 5.8 (8.1) | 5.1:1 #8A8A8A on #181818 | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/600 | 1 | HOME | 7.7 cap | 1.18 | 5.8 (8.1) | 19.6:1 #FFFFFF on #0C0C0C | 1.3 (17%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 12/400 | 3 | mW; mAh; mWh | 6.1 x-height | 0.93 | 4.6 (6.4) | 5.1:1 #8A8A8A on #181818 | 0.9 (14%) | CHANGE | font-size 32 px / font-size 43 px |

#### mock-02-graph: 37 texts, PASS 0, MIN 0, CHANGE 37

##### mock-02-graph

| class | font | n | texts | char h px | mm | arcmin 70 cm (50 cm) | contrast | stroke px (%) | verdict | smallest size: floor / target |
|---|---|---|---|---|---|---|---|---|---|---|
| secondary value | Barlow 11/400 | 8 | 1 µA; 10 µA; 100 µA; -10; -8; -6; -4; -2 | 7.7 cap | 1.18 | 5.8 (8.1) | 5.1:1 #8A8A8A on #181818 | 0.8 (10%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 11/600 | 1 | 34 °C | 7.7 cap | 1.18 | 5.8 (8.1) | 19.6:1 #FFFFFF on #0C0C0C | 1.3 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 11/400 | 7 | 100 nA; 1 mA; 10 mA; 100 mA; 0 s; B  −3.95 s  2.10 µA; Δt 2.50 s  mean 1.13 mA | 5.6 x-height | 0.85 | 4.2 (5.9) | 5.1:1 #8A8A8A on #181818 | 0.8 (14%) | CHANGE | font-size 43 px / font-size 58 px |
| secondary value | Barlow 11/400 | 1 | A  −6.45 s  14.62 mA | 5.6 x-height | 0.85 | 4.2 (5.9) | 6.1:1 #FF6900 on #181818 | 0.8 (14%) | CHANGE | font-size 43 px / font-size 58 px |
| nav/tab | Barlow 13/600 | 6 | HOME; STATS; LOG; SETUP; TRACE; SCALE | 9.1 cap | 1.39 | 6.8 (9.6) | 17.8:1 #FFFFFF on #181818 | 1.5 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 13/600 | 2 | GRAPH; CURSOR | 9.1 cap | 1.39 | 6.8 (9.6) | 16.3:1 #FFFFFF on #202020 | 1.5 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 11/500 | 2 | I; LOG | 7.7 cap | 1.18 | 5.8 (8.1) | 5.1:1 #8A8A8A on #181818 | 1.0 (13%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 11/500 | 1 | A · B | 7.7 cap | 1.18 | 5.8 (8.1) | 4.7:1 #8A8A8A on #202020 | 1.0 (13%) | CHANGE | font-size 31 px / font-size 42 px |
| label | Barlow 11/500 | 2 | OUT ON; CV | 7.7 cap | 1.18 | 5.8 (8.1) | 17.8:1 #FFFFFF on #181818 | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 2 | REC; USB3 | 7.7 cap | 1.18 | 5.8 (8.1) | 5.7:1 #8A8A8A on #0C0C0C | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 1 | CURRENT · LOG | 7.7 cap | 1.18 | 5.8 (8.1) | 5.1:1 #8A8A8A on #181818 | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/600 | 1 | GRAPH | 7.7 cap | 1.18 | 5.8 (8.1) | 19.6:1 #FFFFFF on #0C0C0C | 1.3 (17%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/600 | 1 | A | 7.7 cap | 1.18 | 5.8 (8.1) | 6.8:1 #FF6900 on #0C0C0C | 1.3 (17%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/600 | 1 | B | 7.7 cap | 1.18 | 5.8 (8.1) | 5.7:1 #8A8A8A on #0C0C0C | 1.3 (17%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/400 | 1 | 10 s window · 400 kSPS | 5.6 x-height | 0.85 | 4.2 (5.9) | 5.1:1 #8A8A8A on #181818 | 0.8 (14%) | CHANGE | font-size 32 px / font-size 43 px |

#### mock-03-stats: 58 texts, PASS 0, MIN 0, CHANGE 58

##### mock-03-stats

| class | font | n | texts | char h px | mm | arcmin 70 cm (50 cm) | contrast | stroke px (%) | verdict | smallest size: floor / target |
|---|---|---|---|---|---|---|---|---|---|---|
| secondary value | Barlow 30/600 | 2 | 1.080; 3.564 | 21.0 cap | 3.21 | 15.8 (22.1) | 17.8:1 #FFFFFF on #181818 | 3.5 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 13/400 | 2 | 3.888 C; 12.83 J | 9.1 cap | 1.39 | 6.8 (9.6) | 5.1:1 #8A8A8A on #181818 | 0.9 (10%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 12/400 | 5 | 1.98 µA; 3.2997 V; 3.2961 V; 3.3005 V; 6.5 µW | 8.4 cap | 1.29 | 6.3 (8.8) | 17.8:1 #FFFFFF on #181818 | 0.9 (10%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 11/400 | 1 | N 4.00 M | 7.7 cap | 1.18 | 5.8 (8.1) | 5.1:1 #8A8A8A on #181818 | 0.8 (10%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 11/600 | 1 | 34 °C | 7.7 cap | 1.18 | 5.8 (8.1) | 19.6:1 #FFFFFF on #0C0C0C | 1.3 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 13/600 | 2 | 1 s; 60 s | 6.6 x-height | 1.02 | 5.0 (7.0) | 5.1:1 #8A8A8A on #181818 | 1.5 (23%) | CHANGE | font-size 42 px / font-size 58 px |
| secondary value | Barlow 13/600 | 1 | 10 s | 6.6 x-height | 1.02 | 5.0 (7.0) | 17.8:1 #FFFFFF on #181818 | 1.5 (23%) | CHANGE | font-size 42 px / font-size 58 px |
| secondary value | Barlow 12/600 | 1 | 100 ms | 6.1 x-height | 0.94 | 4.6 (6.5) | 17.8:1 #FFFFFF on #181818 | 1.4 (23%) | CHANGE | font-size 42 px / font-size 58 px |
| secondary value | Barlow 12/400 | 7 | 1.132 mA; 15.81 mA; 4.4 mV; 3.74 mW; 52.1 mW | 6.1 x-height | 0.93 | 4.6 (6.4) | 17.8:1 #FFFFFF on #181818 | 0.9 (14%) | CHANGE | font-size 43 px / font-size 58 px |
| secondary value | Barlow 11/400 | 5 | SD I  2.84 mA; window  3.14 µAh · 11.3 mC; since reset 14:17:20; window  10.4 µWh · 37.4 mJ | 5.6 x-height | 0.85 | 4.2 (5.9) | 5.1:1 #8A8A8A on #181818 | 0.8 (14%) | CHANGE | font-size 43 px / font-size 58 px |
| nav/tab | Barlow 13/600 | 7 | HOME; GRAPH; LOG; SETUP; WINDOW; AVERAGE; CLEAR | 9.1 cap | 1.39 | 6.8 (9.6) | 17.8:1 #FFFFFF on #181818 | 1.5 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 13/600 | 1 | STATS | 9.1 cap | 1.39 | 6.8 (9.6) | 16.3:1 #FFFFFF on #202020 | 1.5 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 11/500 | 3 | 10 s; 100 ms; stats+Q | 5.6 x-height | 0.86 | 4.2 (5.9) | 5.1:1 #8A8A8A on #181818 | 1.0 (19%) | CHANGE | font-size 42 px / font-size 58 px |
| label | Barlow 14/600 | 3 | I; V; P | 9.8 cap | 1.50 | 7.4 (10.3) | 5.1:1 #8A8A8A on #181818 | 1.6 (17%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 13/600 | 1 | RUN | 9.1 cap | 1.39 | 6.8 (9.6) | 5.1:1 #8A8A8A on #181818 | 1.5 (17%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 2 | OUT ON; CV | 7.7 cap | 1.18 | 5.8 (8.1) | 17.8:1 #FFFFFF on #181818 | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 2 | REC; USB3 | 7.7 cap | 1.18 | 5.8 (8.1) | 5.7:1 #8A8A8A on #0C0C0C | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 7 | AVG; MIN; MAX; P-P; CHARGE; ENERGY | 7.7 cap | 1.18 | 5.8 (8.1) | 5.1:1 #8A8A8A on #181818 | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/600 | 1 | STATS | 7.7 cap | 1.18 | 5.8 (8.1) | 19.6:1 #FFFFFF on #0C0C0C | 1.3 (17%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 15/400 | 2 | mAh; mWh | 7.6 x-height | 1.16 | 5.7 (8.0) | 5.1:1 #8A8A8A on #181818 | 1.1 (14%) | CHANGE | font-size 32 px / font-size 43 px |
| label | Barlow 11/400 | 2 | RMS I  3.51 mA; min/max per sample | 5.6 x-height | 0.85 | 4.2 (5.9) | 5.1:1 #8A8A8A on #181818 | 0.8 (14%) | CHANGE | font-size 32 px / font-size 43 px |

#### mock-04-source: 47 texts, PASS 0, MIN 0, CHANGE 47

##### mock-04-source

| class | font | n | texts | char h px | mm | arcmin 70 cm (50 cm) | contrast | stroke px (%) | verdict | smallest size: floor / target |
|---|---|---|---|---|---|---|---|---|---|---|
| secondary value | Barlow 28/600 | 1 | 3.3000 | 19.6 cap | 3.00 | 14.7 (20.6) | 19.6:1 #FFFFFF on #0C0C0C | 3.3 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 22/600 | 2 | 3.3000; 1.5000 | 15.4 cap | 2.36 | 11.6 (16.2) | 17.8:1 #FFFFFF on #181818 | 2.6 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 16/600 | 3 | 1.5000; 16.0; 100 | 11.2 cap | 1.71 | 8.4 (11.8) | 19.6:1 #FFFFFF on #0C0C0C | 1.9 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 16/600 | 1 | 4.95 W | 11.2 cap | 1.71 | 8.4 (11.8) | 17.8:1 #FFFFFF on #181818 | 1.9 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 12/400 | 1 | 0 – 15 V · 0 – 3 A | 8.4 cap | 1.29 | 6.3 (8.8) | 5.1:1 #8A8A8A on #181818 | 0.9 (10%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 11/600 | 1 | 34 °C | 7.7 cap | 1.18 | 5.8 (8.1) | 19.6:1 #FFFFFF on #0C0C0C | 1.3 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 13/400 | 1 | 4-wire | 6.6 x-height | 1.01 | 4.9 (6.9) | 19.6:1 #FFFFFF on #0C0C0C | 0.9 (14%) | CHANGE | font-size 43 px / font-size 58 px |
| secondary value | Barlow 12/400 | 1 | 100 µV  (knob) | 6.1 x-height | 0.93 | 4.6 (6.4) | 5.1:1 #8A8A8A on #181818 | 0.9 (14%) | CHANGE | font-size 43 px / font-size 58 px |
| nav/tab | Barlow 13/600 | 1 | SOURCE | 9.1 cap | 1.39 | 6.8 (9.6) | 16.3:1 #FFFFFF on #202020 | 1.5 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 13/600 | 6 | SWEEP; LIMITS; I/O; SYSTEM; CANCEL; HOME | 9.1 cap | 1.39 | 6.8 (9.6) | 17.8:1 #FFFFFF on #181818 | 1.5 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 13/600 | 1 | APPLY | 9.1 cap | 1.39 | 6.8 (9.6) | 6.8:1 #0C0C0C on #FF6900 | 1.5 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 11/500 | 1 | ENTER | 7.7 cap | 1.18 | 5.8 (8.1) | 6.8:1 #0C0C0C on #FF6900 | 1.0 (13%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 11/500 | 1 | revert | 5.6 x-height | 0.86 | 4.2 (5.9) | 5.1:1 #8A8A8A on #181818 | 1.0 (19%) | CHANGE | font-size 42 px / font-size 58 px |
| label | Barlow 16/400 | 1 | V | 11.2 cap | 1.71 | 8.4 (11.8) | 5.7:1 #8A8A8A on #0C0C0C | 1.1 (10%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 13/400 | 2 | A; V | 9.1 cap | 1.39 | 6.8 (9.6) | 5.7:1 #8A8A8A on #0C0C0C | 0.9 (10%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/400 | 2 | V; A | 7.7 cap | 1.18 | 5.8 (8.1) | 5.1:1 #8A8A8A on #181818 | 0.8 (10%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 2 | OUT OFF; IN RANGE | 7.7 cap | 1.18 | 5.8 (8.1) | 17.8:1 #FFFFFF on #181818 | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 1 | USB3 | 7.7 cap | 1.18 | 5.8 (8.1) | 5.7:1 #8A8A8A on #0C0C0C | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 13 | SOURCE VOLTAGE; SET VOLTAGE; CURRENT LIMIT; OVP; SLEW; MODE; SENSE; PREVIEW; OUTPUT AT; CC AT; MAX POWER; R... | 7.7 cap | 1.18 | 5.8 (8.1) | 5.1:1 #8A8A8A on #181818 | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/600 | 1 | SETUP · SOURCE | 7.7 cap | 1.18 | 5.8 (8.1) | 19.6:1 #FFFFFF on #0C0C0C | 1.3 (17%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 13/400 | 1 | mV/ms | 6.6 x-height | 1.01 | 4.9 (6.9) | 5.7:1 #8A8A8A on #0C0C0C | 0.9 (14%) | CHANGE | font-size 32 px / font-size 43 px |
| label | Barlow 13/400 | 1 | Source V | 6.6 x-height | 1.01 | 4.9 (6.9) | 19.6:1 #FFFFFF on #0C0C0C | 0.9 (14%) | CHANGE | font-size 32 px / font-size 43 px |
| label | Barlow 11/400 | 2 | Knob: ± digit under cursor; Keypad: type value · ENTER set | 5.6 x-height | 0.85 | 4.2 (5.9) | 5.1:1 #8A8A8A on #181818 | 0.8 (14%) | CHANGE | font-size 32 px / font-size 43 px |

#### mock-05-sweep: 65 texts, PASS 0, MIN 0, CHANGE 65

##### mock-05-sweep

| class | font | n | texts | char h px | mm | arcmin 70 cm (50 cm) | contrast | stroke px (%) | verdict | smallest size: floor / target |
|---|---|---|---|---|---|---|---|---|---|---|
| secondary value | Barlow 12/400 | 19 | 1; 3.300; 1.50 A; 3; 4.200; 4; 3.000; 3.00 A; 5; 3.6 ±0.4; 6; 0.000 | 8.4 cap | 1.29 | 6.3 (8.8) | 5.1:1 #8A8A8A on #181818 | 0.9 (10%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 12/500 | 4 | 2; 3.300; 4.200; 1.50 A | 8.4 cap | 1.29 | 6.3 (8.8) | 5.6:1 #FF6900 on #202020 | 1.1 (13%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 11/400 | 3 | 0; 2.5; 5 | 7.7 cap | 1.18 | 5.8 (8.1) | 5.1:1 #8A8A8A on #181818 | 0.8 (10%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 11/600 | 1 | 34 °C | 7.7 cap | 1.18 | 5.8 (8.1) | 19.6:1 #FFFFFF on #0C0C0C | 1.3 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 12/500 | 1 | 5.0 s | 6.1 x-height | 0.93 | 4.6 (6.4) | 5.6:1 #FF6900 on #202020 | 1.1 (19%) | CHANGE | font-size 42 px / font-size 58 px |
| secondary value | Barlow 12/400 | 5 | 2.0 s; 3.0 s; 1.0 s; 1.2 s | 6.1 x-height | 0.93 | 4.6 (6.4) | 5.1:1 #8A8A8A on #181818 | 0.9 (14%) | CHANGE | font-size 43 px / font-size 58 px |
| secondary value | Barlow 11/400 | 5 | 6 steps · ×3 loops · 14.2 s; 0 s; 5 s; 10 s; 14.2 s | 5.6 x-height | 0.85 | 4.2 (5.9) | 5.1:1 #8A8A8A on #181818 | 0.8 (14%) | CHANGE | font-size 43 px / font-size 58 px |
| nav/tab | Barlow 13/600 | 7 | SOURCE; LIMITS; I/O; SYSTEM; RUN; CANCEL; HOME | 9.1 cap | 1.39 | 6.8 (9.6) | 17.8:1 #FFFFFF on #181818 | 1.5 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 13/600 | 1 | SWEEP | 9.1 cap | 1.39 | 6.8 (9.6) | 16.3:1 #FFFFFF on #202020 | 1.5 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 11/500 | 2 | list; revert | 5.6 x-height | 0.86 | 4.2 (5.9) | 5.1:1 #8A8A8A on #181818 | 1.0 (19%) | CHANGE | font-size 42 px / font-size 58 px |
| label | Barlow 12/400 | 5 | HOLD; STEP; —; RAMP | 8.4 cap | 1.29 | 6.3 (8.8) | 5.1:1 #8A8A8A on #181818 | 0.9 (10%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 12/500 | 1 | RAMP | 8.4 cap | 1.29 | 6.3 (8.8) | 5.6:1 #FF6900 on #202020 | 1.1 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 1 | OUT OFF | 7.7 cap | 1.18 | 5.8 (8.1) | 17.8:1 #FFFFFF on #181818 | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 1 | USB3 | 7.7 cap | 1.18 | 5.8 (8.1) | 5.7:1 #8A8A8A on #0C0C0C | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 7 | #; TYPE; V START; V END; TIME; I LIM; LIST BATT-DISCH | 7.7 cap | 1.18 | 5.8 (8.1) | 5.1:1 #8A8A8A on #181818 | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/600 | 1 | SETUP · SWEEP | 7.7 cap | 1.18 | 5.8 (8.1) | 19.6:1 #FFFFFF on #0C0C0C | 1.3 (17%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 12/400 | 1 | SINE 5 Hz | 6.1 x-height | 0.93 | 4.6 (6.4) | 5.1:1 #8A8A8A on #181818 | 0.9 (14%) | CHANGE | font-size 32 px / font-size 43 px |

#### mock-06-limits: 53 texts, PASS 0, MIN 0, CHANGE 53

##### mock-06-limits

| class | font | n | texts | char h px | mm | arcmin 70 cm (50 cm) | contrast | stroke px (%) | verdict | smallest size: floor / target |
|---|---|---|---|---|---|---|---|---|---|---|
| secondary value | Mono 12/400 | 3 | 14:22:08; 13:41:52; 13:02:17 | 8.8 cap | 1.34 | 6.6 (9.2) | 5.1:1 #8A8A8A on #181818 | 1.1 (12%) | CHANGE | font-size 30 px / font-size 41 px |
| secondary value | Barlow 12/400 | 3 | 3.30 V; 71 °C; 0 A | 8.4 cap | 1.29 | 6.3 (8.8) | 5.1:1 #8A8A8A on #181818 | 0.9 (10%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 12/600 | 5 | 16.0 V; 3.20 A; 1.500 A; 85 °C; 45 W | 8.4 cap | 1.29 | 6.3 (8.8) | 17.8:1 #FFFFFF on #181818 | 1.4 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 11/600 | 1 | 34 °C | 7.7 cap | 1.18 | 5.8 (8.1) | 19.6:1 #FFFFFF on #0C0C0C | 1.3 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 12/400 | 6 | 12 mA; 41 mW; 3.21 A, output off in 12 µs; 85 °C, derated to 1.0 A; sense lead open, 16.0 V | 6.1 x-height | 0.93 | 4.6 (6.4) | 5.1:1 #8A8A8A on #181818 | 0.9 (14%) | CHANGE | font-size 43 px / font-size 58 px |
| secondary value | Barlow 11/400 | 1 | 3 events since power-up | 5.6 x-height | 0.85 | 4.2 (5.9) | 5.1:1 #8A8A8A on #181818 | 0.8 (14%) | CHANGE | font-size 43 px / font-size 58 px |
| nav/tab | Barlow 13/600 | 7 | SOURCE; SWEEP; I/O; SYSTEM; CLEAR; CANCEL; HOME | 9.1 cap | 1.39 | 6.8 (9.6) | 17.8:1 #FFFFFF on #181818 | 1.5 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 13/600 | 1 | LIMITS | 9.1 cap | 1.39 | 6.8 (9.6) | 16.3:1 #FFFFFF on #202020 | 1.5 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 11/500 | 2 | trips; revert | 5.6 x-height | 0.86 | 4.2 (5.9) | 5.1:1 #8A8A8A on #181818 | 1.0 (19%) | CHANGE | font-size 42 px / font-size 58 px |
| label | Barlow 12/600 | 2 | OCP; OVP | 8.4 cap | 1.29 | 6.3 (8.8) | 4.7:1 #EF4545 on #181818 | 1.4 (17%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 12/600 | 1 | OTP | 8.4 cap | 1.29 | 6.3 (8.8) | 8.3:1 #F79E08 on #181818 | 1.4 (17%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 7 | OUT OFF; OK; NEAR | 7.7 cap | 1.18 | 5.8 (8.1) | 17.8:1 #FFFFFF on #181818 | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 1 | USB3 | 7.7 cap | 1.18 | 5.8 (8.1) | 5.7:1 #8A8A8A on #0C0C0C | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 5 | PROTECTION; LIMIT; NOW; STATE; TRIP LOG | 7.7 cap | 1.18 | 5.8 (8.1) | 5.1:1 #8A8A8A on #181818 | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/600 | 1 | SETUP · LIMITS | 7.7 cap | 1.18 | 5.8 (8.1) | 19.6:1 #FFFFFF on #0C0C0C | 1.3 (17%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 12/600 | 1 | blocked | 6.1 x-height | 0.94 | 4.6 (6.5) | 17.8:1 #FFFFFF on #181818 | 1.4 (23%) | CHANGE | font-size 32 px / font-size 42 px |
| label | Barlow 12/400 | 6 | Over-voltage (OVP); Over-current (OCP); Current limit (CC); Over-temp (OTP); Power; Reverse current | 6.1 x-height | 0.93 | 4.6 (6.4) | 5.1:1 #8A8A8A on #181818 | 0.9 (14%) | CHANGE | font-size 32 px / font-size 43 px |

#### mock-07-io: 51 texts, PASS 0, MIN 0, CHANGE 51

##### mock-07-io

| class | font | n | texts | char h px | mm | arcmin 70 cm (50 cm) | contrast | stroke px (%) | verdict | smallest size: floor / target |
|---|---|---|---|---|---|---|---|---|---|---|
| secondary value | Mono 11/400 | 16 | D0; D1; D2; D3; D4; D5; D6; D7 | 8.0 cap | 1.23 | 6.0 (8.4) | 5.1:1 #8A8A8A on #181818 | 1.0 (12%) | CHANGE | font-size 30 px / font-size 41 px |
| secondary value | Barlow 11/600 | 1 | 34 °C | 7.7 cap | 1.18 | 5.8 (8.1) | 19.6:1 #FFFFFF on #0C0C0C | 1.3 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 12/400 | 2 | D3 rising; 20 %  (0.4 s) | 6.1 x-height | 0.93 | 4.6 (6.4) | 17.8:1 #FFFFFF on #181818 | 0.9 (14%) | CHANGE | font-size 43 px / font-size 58 px |
| secondary value | Barlow 11/400 | 1 | 1 µs resolution | 5.6 x-height | 0.85 | 4.2 (5.9) | 5.1:1 #8A8A8A on #181818 | 0.8 (14%) | CHANGE | font-size 43 px / font-size 58 px |
| nav/tab | Barlow 13/600 | 7 | SOURCE; SWEEP; LIMITS; SYSTEM; ARM; CANCEL; HOME | 9.1 cap | 1.39 | 6.8 (9.6) | 17.8:1 #FFFFFF on #181818 | 1.5 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 13/600 | 1 | I/O | 9.1 cap | 1.39 | 6.8 (9.6) | 16.3:1 #FFFFFF on #202020 | 1.5 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 11/500 | 2 | trigger; revert | 5.6 x-height | 0.86 | 4.2 (5.9) | 5.1:1 #8A8A8A on #181818 | 1.0 (19%) | CHANGE | font-size 42 px / font-size 58 px |
| label | Barlow 12/600 | 4 | H | 8.4 cap | 1.29 | 6.3 (8.8) | 17.8:1 #FFFFFF on #181818 | 1.4 (17%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 12/600 | 4 | L | 8.4 cap | 1.29 | 6.3 (8.8) | 5.1:1 #8A8A8A on #181818 | 1.4 (17%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 2 | OUT OFF; ARMED | 7.7 cap | 1.18 | 5.8 (8.1) | 17.8:1 #FFFFFF on #181818 | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 1 | USB3 | 7.7 cap | 1.18 | 5.8 (8.1) | 5.7:1 #8A8A8A on #0C0C0C | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 6 | DIGITAL INPUTS · LAST 2 S; TRIGGER; SOURCE; PRE-TRIGGER; ACTION; TRG OUT | 7.7 cap | 1.18 | 5.8 (8.1) | 5.1:1 #8A8A8A on #181818 | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/600 | 1 | SETUP · I/O + TRIGGER | 7.7 cap | 1.18 | 5.8 (8.1) | 19.6:1 #FFFFFF on #0C0C0C | 1.3 (17%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 12/400 | 2 | start capture; on trigger | 6.1 x-height | 0.93 | 4.6 (6.4) | 17.8:1 #FFFFFF on #181818 | 0.9 (14%) | CHANGE | font-size 32 px / font-size 43 px |
| label | Barlow 11/400 | 1 | trigger | 5.6 x-height | 0.85 | 4.2 (5.9) | 6.1:1 #FF6900 on #181818 | 0.8 (14%) | CHANGE | font-size 32 px / font-size 43 px |

#### mock-08-system: 37 texts, PASS 0, MIN 0, CHANGE 37

##### mock-08-system

| class | font | n | texts | char h px | mm | arcmin 70 cm (50 cm) | contrast | stroke px (%) | verdict | smallest size: floor / target |
|---|---|---|---|---|---|---|---|---|---|---|
| secondary value | Barlow 12/600 | 1 | 70 % | 8.4 cap | 1.29 | 6.3 (8.8) | 17.8:1 #FFFFFF on #181818 | 1.4 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 11/600 | 1 | 34 °C | 7.7 cap | 1.18 | 5.8 (8.1) | 19.6:1 #FFFFFF on #0C0C0C | 1.3 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| secondary value | Barlow 12/400 | 3 | SuperSpeed 5 Gbps · host linked; board 41 °C · shunt 36 °C; v0.3.1 · 2026-11-14 · CH32H417 | 6.1 x-height | 0.93 | 4.6 (6.4) | 17.8:1 #FFFFFF on #181818 | 0.9 (14%) | CHANGE | font-size 43 px / font-size 58 px |
| nav/tab | Barlow 13/600 | 7 | SOURCE; SWEEP; LIMITS; I/O; DEFAULTS; CANCEL; HOME | 9.1 cap | 1.39 | 6.8 (9.6) | 17.8:1 #FFFFFF on #181818 | 1.5 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 13/600 | 1 | SYSTEM | 9.1 cap | 1.39 | 6.8 (9.6) | 16.3:1 #FFFFFF on #202020 | 1.5 (17%) | CHANGE | font-size 31 px / font-size 42 px |
| nav/tab | Barlow 11/500 | 1 | revert | 5.6 x-height | 0.86 | 4.2 (5.9) | 5.1:1 #8A8A8A on #181818 | 1.0 (19%) | CHANGE | font-size 42 px / font-size 58 px |
| label | Barlow 11/500 | 5 | OUT OFF; LINKED; OK | 7.7 cap | 1.18 | 5.8 (8.1) | 17.8:1 #FFFFFF on #181818 | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 1 | USB3 | 7.7 cap | 1.18 | 5.8 (8.1) | 5.7:1 #8A8A8A on #0C0C0C | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/500 | 10 | USB; STREAM; SUPPLY; TEMP; FIRMWARE; SERIAL; LINE FILTER; BRIGHTNESS; KEY BEEP; KNOB | 7.7 cap | 1.18 | 5.8 (8.1) | 5.1:1 #8A8A8A on #181818 | 1.0 (13%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 11/600 | 1 | SETUP · SYSTEM | 7.7 cap | 1.18 | 5.8 (8.1) | 19.6:1 #FFFFFF on #0C0C0C | 1.3 (17%) | CHANGE | font-size 23 px / font-size 31 px |
| label | Barlow 12/400 | 6 | 400 kSPS · 3.2 MB/s · 0 drops; USB-PD 21 V · 3 A contract; SMU-0001 · cal 2026-10-02; 50 Hz  (1 PLC = 20 ms... | 6.1 x-height | 0.93 | 4.6 (6.4) | 17.8:1 #FFFFFF on #181818 | 0.9 (14%) | CHANGE | font-size 32 px / font-size 43 px |

## Rule block for DISPLAY-UI-SPEC (ready to paste)

```
### Legibility (panel ER-TFT035-6, 0.153 mm per pixel, viewed at 70 cm; 50 cm in brackets)

Character height is the x-height for text with lower case, the capital or digit height for text without.
Sources: BSR/HFES 100-2026 draft 4.9.1, 4.8.3, 4.9.3; WCAG 2.1 SC 1.4.3. Measured by tools/lcd_legibility.py.

| Class | Minimum height | Target height | Minimum angle | Target angle |
|---|---|---|---|---|
| Primary readout (V, I) | 30 px (21) | 40 px (29) | 22 arcmin | 30 arcmin |
| Secondary value | 22 px (16) | 30 px (21) | 16 arcmin | 22 arcmin |
| Nav / tab label | 22 px (16) | 30 px (21) | 16 arcmin | 22 arcmin |
| Label, unit, status text | 16 px (12) | 22 px (16) | 12 arcmin | 16 arcmin |

- Contrast at least 3:1; target 4.5:1. Text below 3:1 must be 40 px high or more.
- Stroke 10 to 16 percent of the character height, at least 1 px.
- Barlow font sizes for these heights (cap 0.70 em, x-height 0.51 em): primary 42 px minimum and 58 px target; a capital-only
  value or nav label 31 px minimum and 42 px target; a capital-only label 23 px minimum and 31 px target; lower case
  needs 43 px (value, nav) or 32 px (label) at the minimum.
- Firmware fonts that meet them: big (40 px digits) is the primary target. small x3 (27 px caps) meets the value
  and nav minimum for capitals and digits; small x2 (18 px caps) meets the label minimum for capitals and digits.
  small x1 (9 px caps, 6.8 arcmin) and mid (21 px digits, 15.8 arcmin) meet nothing: mid needs 22 px digits.
- The 11 to 13 px Barlow text of the mockups does not meet any class. Mockup text of 11 px (5.8 arcmin) needs 23 px.
- Check every screen with: lcdsim --all --textlog FILE; python tools/lcd_legibility.py; no CHANGE rows.
```

The numbers cannot all be met at once on 480 x 320: a label at the 12 arcmin floor needs a 16 px cap (small x2; "KELVIN 4-WIRE" at x2 is 208 px wide). That is a layout decision for the owner; this report only measures.

## Real-size board view

`python tools/lcd_board.py` builds 12 screens on the board (4 LCD renders `lcd-*`, 8 mockups `mock-*`). Each has a board page and a true-size page `<name>.real.html`:

- the panel is drawn 73.44 x 48.96 mm on the Samsung C49RG9: monitor pixel 0.2331 mm (editable in the page), so 315 x 210 device pixels; the page divides by `devicePixelRatio`, so Chrome zoom and Windows scaling do not change the physical size;
- the image is resampled to the monitor pixels, so it is as sharp as that monitor (0.2331 mm against the panel 0.153 mm) can show, not sharper;
- toggles: distance 50 / 70 cm, overlay on / off, show passing items, real size / 3x pixel view;
- boxes: red = below the class floor or low contrast, amber = at the floor, green = meets target; hover shows text, class, angle, contrast and the smallest size;
- a 50 mm bar and a live line with the canvas size in mm for checking against a ruler.

Checked headless (Chrome through puppeteer, board served on 127.0.0.1:5197, then stopped): at devicePixelRatio 1 and 1.25 the page reports a canvas of 315.0 x 210.0 and 252.0 x 168.0 CSS px, both "73.43 x 48.95 mm on the monitor (panel 73.44 x 48.96 mm)"; for `lcd-home` at 70 cm "49 texts, 2 meet target, 1 at floor, 46 too small"; for `mock-01-home` "49 texts, 0 meet target, 3 at floor, 46 too small". The overlay screenshot was read: red boxes on every small label and value, the two big readouts unmarked.

## How to

    pc\build.bat
    D:\pio-build\PowerAnalyzer-lcdsim\lcdsim.exe --all --outdir D:\pio-build\PowerAnalyzer-lcdsim\screens --textlog D:\pio-build\PowerAnalyzer-lcdsim\textlog.json
    python tools\lcd_legibility.py
    python tools\lcd_board.py
    node C:\Users\CIA\.claude\tools\ui-notes\server.mjs --name powera-lcd --dir "<main-h417>\pc\board" --port 5197

Then http://localhost:5197/ and the link on each screen, or `/<name>.real.html`. Output of the check: `D:\pio-build\PowerAnalyzer-lcdsim\legibility\` (`tables.md`, `items.csv`, `legibility.json`).

## ACCEPTANCE

| # | Item | Result | Evidence |
|---|---|---|---|
| 1 | Tool builds clean (/W4) and runs on all 4 rendered screens and all 8 SVG mockups | PASS | `pc\build.bat` (`cl /std:c++17 /W4`): 0 warnings in the build log, `BUILD OK`; `lcdtests` 110 checks, 0 wrong; F23 self-test still PASS. `lcd_legibility.py` printed 12 screens: lcd-bars 5 texts, lcd-font 9, lcd-grid 5, lcd-home 49, mock-01-home 49, mock-02-graph 37, mock-03-stats 58, mock-04-source 47, mock-05-sweep 65, mock-06-limits 53, mock-07-io 51, mock-08-system 37 (465 items in `reports/F25-items.csv`) |
| 2 | Thresholds table with sources | PASS | Section "Thresholds and sources": HFES 100-2026 draft 4.9.1, 4.8.3, 4.9.3 and WCAG 1.4.3 read and quoted by section and number; ISO 9241-303, ANSI/HFES 100-2007 and MIL-STD-1472 marked [I] (not read) |
| 3 | Per-screen tables complete, every text item classified | PASS | Section "Per-screen tables": 12 tables, each text in a class row (primary readout, secondary value, nav/tab, label) with font, mm, arcmin at 70 and 50 cm, contrast, stroke, verdict and smallest size; the 465 items are in `reports/F25-items.csv` with the same columns |
| 4 | Real-size board view with the overlay works | PASS | Section "Real-size board view": checked headless at devicePixelRatio 1 and 1.25, canvas 73.43 x 48.95 mm in both (panel 73.44 x 48.96 mm); overlay and distance toggle counts shown; screenshot read |
| 5 | Rule block ready to paste | PASS | Section "Rule block for DISPLAY-UI-SPEC (ready to paste)" |
| 6 | List of what in the home screen and mockups is too small, with the proposed size | PASS | Section "Too small: current size and proposed size": every non-PASS class and font combination of the LCD code and the mockups with count, angle at 70 cm and the proposed floor and target size |

STATUS: SOLVED
