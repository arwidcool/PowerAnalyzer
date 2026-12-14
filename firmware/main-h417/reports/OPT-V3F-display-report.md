# OPT-V3F: display at 30 fps, V3F RAM (12-15)

Branch `opt3-work` in `D:/pio-build/agents/pa-opt3`, merged with main ff8170f (S16 USB, V5F memory pass).
Not flashed. Every board claim below is [HW] until the bench steps in section 7 are done.

Marks: [V] verified here (build, host test, PC model). [I] inferred (datasheet, cycle model). [HW] needs the board.

## 1. Result

| Gate | Result |
|---|---|
| Live home screen (values change, dirty parts), 100 MHz | 9.0-10.5 ms per frame. PASS (gate 25 ms) [I] |
| Full-screen redraw every frame (`anim`, worst case), 100 MHz | 29.6-37.7 ms. FAIL |
| Full-screen redraw every frame, V3F at 200 MHz | 17.3-19.8 ms. PASS [I] |
| Shared SRAM | 397,620 B (75.8 %) -> 137,900 B (26.3 %). 259,720 B freed [V] |
| `shot` | Works: one band per request, `tools/shot_rx.py` stitches [V PC model] |

The old screen copy is no faster. A full redraw into it takes 21.6-30.9 ms at 100 MHz, then 15.4 ms on the bus,
because drawing and sending cannot overlap without tearing. That is 37-46 ms. Bands overlap the two.

## 2. What changed (commits)

| Commit | Change |
|---|---|
| 959c886 | FSMC write cycle 9 -> 5 HCLK: ADDSET 2, DATAST 2 (90 -> 50 ns per byte) |
| 7f219e8 | Band drawing (`display/Frame`), no screen copy. RGB565 bus (COLMOD 0x55). Bands in panel scan order. TE-started frames. Dirty parts for the live screen. Banded `shot`. FRMCTR1 0x10 -> 0x20 |
| 166ff80 | `tools/shot_rx.py` requests every band and stitches |
| 46e53ef | `tools/rv32cycles` cycle bench, drawing speedups it found (pixel-exact) |
| 9a23ffe | Bands 24 -> 48 rows (60 KB). Font pack 64 -> 48 KB. Stale comments |
| bfcae03 | Merge of main ff8170f |

## 3. Frame-time budget

### Bus (full frame, 480 x 320)

| Format | Cycle | ns per byte | Bytes | ms |
|---|---|---|---|---|
| RGB666 (old) | 3/5, 9 HCLK at 100 MHz | 90 | 460,800 | 41.5 |
| RGB565 | 3/5, 9 HCLK at 100 MHz | 90 | 307,200 | 27.6 |
| RGB565 | 2/3, 6 HCLK (fallback 1) | 60 | 307,200 | 18.4 |
| RGB565 | 2/2, 5 HCLK at 100 MHz (new) | 50 | 307,200 | 15.4 |
| RGB565 | 3/3, 7 HCLK at 200 MHz | 35 | 307,200 | 10.8 |

ILI9488 17.4.1: twc >= 30 ns, twrl/twrh >= 15 ns. At 100 MHz, 2/2 gives 20 ns low, 30 ns high, 50 ns cycle [I].
A `static_assert` in `v3f/LcdBus_h417.cpp` fails the build if a clock change brings either phase under 15 ns.
At 200 MHz HCLK the timing must become 3/3 (7 HCLK, 35 ns).

### Render + bus, two band buffers, pipelined (tools/rv32cycles)

Frame = first band drawn, then each band is drawn while the one before goes out on the bus. Range = optimistic
to conservative cycle model (section 4). ms.

| Band rows (RAM) | Scene | Draw 100 MHz | Frame 100 MHz, 50 ns | Frame 200 MHz, 50 ns | Frame 200 MHz, 35 ns |
|---|---|---|---|---|---|
| 24 (30 KB) | anim, full | 32.9-42.7 | 33.6-43.5 | 18.0-22.1 | 17.0-21.9 |
| 24 | fill, full | 26.9-37.8 | 27.7-38.5 | 16.0-19.7 | 14.0-19.4 |
| 24 | home, full | 29.3-38.0 | 30.1-38.7 | 16.9-20.1 | 15.2-19.5 |
| 24 | live V+I, dirty | 7.7-9.9 | 8.3-10.5 | 5.2-6.1 | 4.5-5.4 |
| **48 (60 KB, chosen)** | anim, full | 28.1-36.2 | 29.6-37.7 | **17.3-19.8** | 15.1-19.2 |
| 48 | fill, full | 19.5-26.3 | 21.0-27.8 | 16.2-16.5 | 11.8-14.2 |
| 48 | home, full | 25.0-32.3 | 26.6-33.8 | 16.8-18.5 | 13.8-17.2 |
| 48 | live V+I, dirty | 6.9-8.9 | **9.0-10.5** | 6.3-7.1 | 5.2-6.0 |
| 96 (120 KB) | anim, full | 25.6-32.9 | 28.7-35.9 | 18.4-20.0 | 15.1-18.6 |
| 240 (300 KB) | anim, full | 24.2-30.9 | 31.9-38.6 | 21.6-23.4 | 17.5-20.8 |

Old design (screen copy, draw then send), worst full redraw: 24.2-30.9 + 15.4 = 39.6-46.3 ms at 100 MHz, and
12.1-15.5 + 15.4 = 27.5-30.9 ms at 200 MHz. It fails the 25 ms gate at both clocks.

## 4. Cycle count: method and assumptions

- `tools/rv32cycles` (Rust, std only) runs the real `src/display` code: Gfx, Frame, Home, TestScreens, FontPack,
  Ili9488. Same GCC 12.2, `-Os`, with the real `FONTS.BIN`. The LCD bus is a stub that is never busy, so each band
  is counted on its own. `tools/rv32cycles/bench/build.sh` builds and runs it. `frames.py` does the pipeline sums.
- The ISA is RV32IM + Zba/Zbb/Zbs. The firmware also has C and the WCH xw forms: the same operations, shorter
  encodings. Instruction counts carry over [I].
- Optimistic model: 1 cycle per instruction, taken branch or jump 2, mul 1, div 17.
- Conservative model: load 2, taken branch or jump 3, mul 2, div 35, the rest 1.
- The QingKe V3F is 3-stage, single issue, prefetch on, zero-wait shared SRAM (RM 1.2.1). WCH publishes no
  per-instruction timings, so the true figure is [HW]: `lcd screen anim` shows it (section 7).
- Not modelled: DMA2 reading one band while the core writes the other in the same SRAM, interrupts, and the TE wait.
  Each band costs about 1 ms of bus time; the DMA reads 1 byte per 50 ns [I].

Speedups the count found (all pixel-exact, commit 46e53ef):

| Fix | Full home redraw, 24 rows, conservative, 100 MHz |
|---|---|
| Before: `capsule()` worked out every pixel of the screen for every band | 1,069 ms |
| Capsule and disc only inside the clip; pill end caps from a table | 75 ms |
| ASCII glyph table, glyph runs clipped per run, blend inlined, short fills strided | 38 ms |

## 5. Strips decision

Adopted, 48 panel rows per buffer, two buffers (`CFG_LCD_BAND_PX` 15360, 60 KB).
- Frees 240 KB of the shared SRAM against the screen copy.
- Full redraws are faster than with the screen copy (section 3), because draw and send overlap.
- 48 rows: worst full redraw 19.8 ms at 200 MHz, 5.2 ms margin. 24 rows: 22.1 ms, 2.9 ms margin. 96 rows gains
  nothing (20.0 ms).
- The live home screen fits at 100 MHz with 15 ms to spare.

## 6. V3F clock recommendation

- The live home screen needs no clock change. Values redraw only the parts that changed, at most every
  `CFG_LCD_FRAME_MS` (100 ms). A 30 fps live rate (33 ms) also fits: 9.0-10.5 ms per frame.
- Full-screen animation at 30 fps (every pixel, every frame) needs the V3F at 200 MHz. The V3F clock is HCLK, so
  this moves every peripheral clock and the V5F's buses. It is a system change for the V5F owner, not made here.
- Animations drawn as dirty parts (a moving bar, a gauge) fit at 100 MHz. New screens should animate that way.

## 7. Bench steps (owner: tell before connecting; output off)

1. Build `main_v3f_debug` (it has the test screens `bars`, `anim`, `fill`) and flash it with `tools/flash_run.sh`
   and its two ELFs from the build dir. The panel shows the home screen. Step 7 also runs on the release build.
2. `lcd te`: must read >= 30 Hz (FRMCTR1 0x20, 30.9 Hz [I]). Below 30: set `CFG_LCD_FRMCTR1` 0x30.
3. `lcd screen bars`: colours and ramps right, no byte swap (COLMOD 0x55, high byte first).
   Wrong colours or noise: FSMC fallback 2/3 (60 ns), then 3/5 (90 ns).
4. `lcd screen anim`: the bar moves smoothly with no tear. The panel shows LAST / MAX / OVER / SKIP in ms.
   MAX is the real full-redraw time at 100 MHz (model: 29.6-37.7 ms).
   Tear across the bar: `CFG_LCD_SCAN_ORDER` 0.
5. `lcd screen fill`: same readout, worst fill case.
6. `lcd` twice, 10 s apart: fps = change in `flushes` / 10 s.
7. `lcd screen home`, then `vout 5` + `k1 1` with a load: digits update with no flicker outside them.
   Then `vout 0` + `k1 0`.
8. `python tools/shot_rx.py`: stitched PNG matches the panel.

## 8. Memory before and after (size_budget, release build)

| Region | Before (0bf1378) | After, merged | Change |
|---|---|---|---|
| V3F code RAM (shared, 64 KB) | 16,492 B (25.2 %) | 20,300 B (31.0 %) | +3,808 B |
| V3F data RAM (shared, 447 KB) | 380,076 B (83.0 %) | 116,548 B (25.5 %) | -263,528 B |
| Shared SRAM (512 KB) | 397,620 B (75.8 %) | 137,900 B (26.3 %) | -259,720 B |
| V3F flash image (128 KB) | 17,376 B | 21,896 B (16.7 %) | +4,520 B |
| V5F ITCM | 33.1 % (merged base) | 43,336 B (33.1 %) | none |
| V5F DTCM | 44.9 % (merged base) | 117,376 B (44.9 %) | none |

Biggest V3F symbols now: `s_band` 61,440 B, `s_pack` 49,152 B, `s_table` 1,024 B (CRC table for the font pack and
`shot`). Code grew for `Frame` (928 B task), band clipping and the pill cap table; it is the price of the RAM.
`main_v3f_debug` also builds: fw_rules clean, Memory PASS.

## 9. Checks run

- [V] `main_v3f` and `main_v3f_debug`, merged tree: SUCCESS, zero warnings, fw_rules clean, Memory PASS both cores.
- [V] Host tests: HOST TESTS PASS, incl. new `gfx_test` (blend vs /15 for all 57,344 inputs, column-major canvas).
- [V] lcdsim: every screen, rotations 0-3, scan order 0 and 1, bands 960 and 15360 px: 0 pixels differ against a
  whole-screen render. PNGs identical to the pre-change renders. Stitched band `shot` equals the render.
  6 live-update steps with dirty parts: 0 differ, 14-45 % of a frame sent.
- [I] Frame times: section 3, cycle model section 4.

## 10. Open items

| Item | Mark |
|---|---|
| FSMC 2/2 (50 ns) through the 74LVC16244A, 100 R and the 120 mm FFC | [HW] step 3 |
| COLMOD 0x55, high byte first | [HW] step 3 |
| FRMCTR1 0x20: TE >= 30 Hz | [HW] step 2 |
| Scan-order MADCTL, no tearing | [HW] step 4 |
| Real V3F cycles vs model | [HW] step 4 |
| Banded `shot` over the console | [HW] step 8 |
| Full-screen animation at 30 fps needs the V3F at 200 MHz | Owner decision |
| Optional V5F follow-up: `shot` loops the bands itself, so any client gets the whole screen | V5F owner |

## 11. Risks

- The cycle model is an estimate. If the board's `anim` MAX is well over 38 ms, the V3F is slower than modelled;
  the live screen still has 15 ms of margin.
- 50 ns bus timing has no margin data for the buffer and FFC yet; the fallbacks are in `board_config.h`.
- A FONTS.BIN over 48 KB loads as "file too big" until `CFG_FONT_PACK_MAX` is raised.

STATUS: DONE
