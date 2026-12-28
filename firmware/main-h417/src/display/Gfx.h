#pragma once
// Gfx - the drawing calls (F23/F24, OPT-V3F 12-15). PORTABLE (board and PC).
//
// Gfx draws the logical (rotated) screen, w x h, into a target window: pixel (x, y) is stored at
// buf[o0 + x * sx + y * sy] when (x, y) is inside the clip rectangle, and nowhere else. One call to target() sets it:
//   - a whole-screen frame buffer (begin(): sx 1, sy w, clip = the screen), used by the PC and the screenshot;
//   - one band of the panel (display/Frame): a few panel rows, strides that follow the panel's own scan order, RGB565
//     big-endian so the DMA sends it to the bus as it is.
// Screens are drawn by a scene function that draws everything every time; Frame calls it once per band with the
// clip set to that band, so only the band's pixels are written. Drawing outside the clip costs a bounds test; a glyph
// outside it is skipped without decoding.
// Pixels: RGB565, one uint16_t each. swap = big-endian in memory (high byte first on an 8-bit bus).

#include <stdint.h>

#include "Fonts.h"

#if defined(__GNUC__)
#define GFX_INLINE __attribute__((always_inline)) inline   // -Os would call them per pixel
#else
#define GFX_INLINE inline
#endif

class Gfx {
public:
    static constexpr uint16_t kNone = 0x0001u;   // "no background": glyph pixels only (a dark blue no screen uses)

    static constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b)
    {
        return (uint16_t)(((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3));
    }

    // Whole-screen frame buffer: w * h pixels, row-major, little-endian.
    void begin(uint16_t *fb, uint16_t w, uint16_t h);
    // Any window: screen w x h, pixel (x, y) at buf[o0 + x * sx + y * sy], drawn only inside x0..x1, y0..y1
    // (inclusive, already inside the screen). swap: store big-endian.
    void target(uint16_t *buf, uint16_t w, uint16_t h, int32_t o0, int32_t sx, int32_t sy, int x0, int y0, int x1,
                int y1, bool swap);

    uint16_t        w() const { return w_; }
    uint16_t        h() const { return h_; }
    const uint16_t *fb() const { return buf_; }               // begin() mode: the frame buffer
    uint32_t        bytes() const { return (uint32_t)w_ * h_ * 2u; }
    bool            visible(int x, int y, int w, int h) const; // any part of the rectangle inside the clip
    uint16_t        at(int x, int y) const;                    // the stored pixel (RGB565), 0 outside the clip
    bool            cut(int &x, int &y, int &w, int &h) const;  // the rectangle cut to the clip; false: nothing left

    void clear(uint16_t c) { fill(0, 0, (int)w_, (int)h_, c); }
    void fill(int x, int y, int w, int h, uint16_t c);
    void pixel(int x, int y, uint16_t c);
    void pixelA(int x, int y, uint16_t c, uint8_t a);   // c at a/15 over what is there (a 0..15)
    void hline(int x, int y, int w, uint16_t c) { fill(x, y, w, 1, c); }
    void vline(int x, int y, int h, uint16_t c) { fill(x, y, 1, h, c); }
    // A colour over the one or two that lie under nearly every pixel of a curve, mixed once; as stored in the buffer.
    struct Ramp {
        uint16_t c, under[2], over[2][16];
    };
    void ramp(Ramp &r, uint16_t c, uint16_t u0, uint16_t u1) const;
    // One column from a to b in 1/16 px at alpha/15, soft at both ends. x is inside the clip.
    void column(int x, int a, int b, uint8_t alpha, const Ramp &r);
    bool covers(int x, int y, int w, int h) const { return x <= cx0_ && y <= cy0_ && x + w > cx1_ && y + h > cy1_; }   // all of the clip
    void rect(int x, int y, int w, int h, uint16_t c);           // 1 px outline
    void line(int x0, int y0, int x1, int y1, uint16_t c);       // Bresenham
    void blit(int x, int y, int w, int h, const uint16_t *src);  // RGB565 image, row-major

    // Text: UTF-8, 4-bit anti-aliased glyphs blended over what is there (Fonts.h). y = top of the line box
    // (Font::asc above the baseline, Font::desc below). Returns the x after the text. bg = kNone: nothing behind it.
    int num(int x, int y, const char *s, const Fonts::Font &f, uint16_t fg, uint16_t bg = kNone);
    static int numW(const char *s, const Fonts::Font &f);
    // The console font (Fonts::kMono), integer scale: pixels replicated.
    int text(int x, int y, const char *s, uint16_t fg, uint16_t bg = kNone, uint8_t scale = 1);
    static int textW(const char *s, uint8_t scale = 1);

    static uint16_t mix(uint16_t fg, uint16_t bg, uint32_t a);   // a/15 of fg over bg, a 1..14, exact rounding

private:
    int  draw(int x, int y, const char *s, const Fonts::Font &f, uint16_t fg, uint16_t bg, uint8_t scale);
    GFX_INLINE bool clip(int &x, int &y, int &w, int &h) const;
    GFX_INLINE uint16_t *ptr(int x, int y) const { return buf_ + (o0_ + (int32_t)x * sx_ + (int32_t)y * sy_); }
    GFX_INLINE uint16_t st(uint16_t c) const { return swap_ ? (uint16_t)((c >> 8) | (c << 8)) : c; }

    uint16_t *buf_ = nullptr;
    uint16_t  w_ = 0, h_ = 0;
    int32_t   o0_ = 0, sx_ = 1, sy_ = 0;
    int       cx0_ = 0, cy0_ = 0, cx1_ = -1, cy1_ = -1;   // clip, inclusive
    bool      swap_ = false;
};
