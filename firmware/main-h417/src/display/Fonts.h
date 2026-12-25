#pragma once
// Fonts - the display's anti-aliased fonts (F26). No font is in a flash image: the bitmaps come from the font pack
// FONTS.BIN (tools/gen_lcd_font.py), loaded at boot from the SD card (V3F) or from disk (lcdsim) by FontPack::load(),
// which points these objects into the loaded pack. Until then every font has count 0 and draws nothing.
//
// Glyph bitmap: w x h pixels of 4-bit alpha (0 = background, 15 = text colour) in raster order, run-length coded:
// one byte per run, (alpha << 4) | (run - 1), run 1..16, runs cross row ends. Gfx blends it over the frame buffer.
// x = left edge from the pen, y = top edge above the baseline, adv = pen step. All whole pixels.
// Digits in every font are tabular: one advance (Font::digitAdv) for 0-9.
// PORTABLE: board and PC build.

#include <stdint.h>

#include "Place.h"

// UTF-8 for the glyphs outside ASCII. Concatenate, never put a letter a-f right after a hex escape in the same literal.
#define U_MICRO "\xC2\xB5"
#define U_DEG   "\xC2\xB0"
#define U_PM    "\xC2\xB1"
#define U_DOT   "\xC2\xB7"
#define U_TIMES "\xC3\x97"
#define U_MINUS "\xE2\x88\x92"
#define U_ENDASH "\xE2\x80\x93"
#define U_DELTA "\xCE\x94"
#define U_OHM   "\xCE\xA9"
#define U_ARROW "\xE2\x86\x92"

namespace Fonts {

struct Glyph {
    uint16_t off;             // first token in Font::data
    uint8_t  w, h;            // bitmap size
    int8_t   x, y;            // left from the pen, top above the baseline
    uint8_t  adv;             // pen step
};

struct Font {
    const char     *name;
    const uint8_t  *data;
    const Glyph    *glyph;    // one per code point, same order as cp
    const uint16_t *cp;       // Unicode code points, ascending
    uint16_t        count;
    uint8_t         asc;      // line box: top to baseline
    uint8_t         desc;     // baseline to bottom
    uint8_t         h;        // asc + desc
    uint8_t         cap;      // cap height of the design, whole pixels
    uint8_t         digitAdv; // advance of 0-9 (0 = no digits)
    uint8_t         track;    // extra pen step after every glyph (letter-spacing), px
    uint8_t         ascii[96];// glyph index of U+0020..U+007F, 0xFF = none: filled by FontPack::load (no search)
};

using Prop = Font;

extern Font       kXL;        // Barlow 700, 54 px (cap 38): V and A readouts (digits and . , : + - U+2212 degree)
extern Font       kValue;     // Barlow 600, 32 px (cap 22, x-height 16): values and their units
extern Font       kLabel;     // Barlow 600, 23 px (cap 16), 1 px tracking: eyebrows, small units
extern Font       kText;      // kLabel with no tracking: running text of the front panel screens
extern Font       kSmall;     // Barlow 600, 19 px (cap 13): pills, key names, tabs
extern Font       kSmallT;    // kSmall with 1 px tracking (soft-key names, tabs)
extern Font       kTiny;      // Barlow 600, 17 px (cap 12): key sub-lines
extern Font       kMono;      // JetBrains Mono 500, 18 px cell, cap 22: console, identifiers

extern Font *const kAll[];   // the six pack fonts (not kSmallT, kText)
extern const uint8_t     kAllCount;

}  // namespace Fonts
