#pragma once
// Gfx - the framebuffer and its drawing calls (F23/F24). PORTABLE (board and PC).
//
// The frame lives in RAM as RGB565, one uint16_t per pixel, row-major, in the logical (rotated) size, little-endian
// in memory. Drawing only writes RAM and grows one dirty rectangle. task() flushes that rectangle: CASET/PASET/RAMWR
// through Ili9488, then RGB565 -> RGB666 (3 bytes, colour in D7:D2) into two line buffers in turn, each sent with
// LcdBus::data() (DMA on the board) while the other is filled. Never waits: one step per call when the bus is busy.
// With TE alive (frames_te() moving) a flush starts only on a new TE edge, so small updates do not tear.

#include <stdint.h>

#include "Fonts.h"

class Gfx {
public:
    static constexpr uint16_t kNone = 0x0001u;   // "no background": glyph pixels only (a dark blue no screen uses)

    static constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b)
    {
        return (uint16_t)(((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3));
    }

    // fb: w * h pixels. buf: two line buffers, bytes >= 2 * 3 * px, 4-byte aligned. order 0 = R,G,B on the bus.
    void begin(uint16_t *fb, uint16_t w, uint16_t h, uint8_t *buf, uint32_t bufBytes, uint8_t order);

    uint16_t        w() const { return w_; }
    uint16_t        h() const { return h_; }
    const uint16_t *fb() const { return fb_; }
    uint32_t        bytes() const { return (uint32_t)w_ * h_ * 2u; }

    void clear(uint16_t c) { fill(0, 0, (int)w_, (int)h_, c); }
    void fill(int x, int y, int w, int h, uint16_t c);
    void pixel(int x, int y, uint16_t c);
    void pixelA(int x, int y, uint16_t c, uint8_t a);   // c at a/15 over what is there (a 0..15)
    void hline(int x, int y, int w, uint16_t c) { fill(x, y, w, 1, c); }
    void vline(int x, int y, int h, uint16_t c) { fill(x, y, 1, h, c); }
    void rect(int x, int y, int w, int h, uint16_t c);           // 1 px outline
    void line(int x0, int y0, int x1, int y1, uint16_t c);       // Bresenham
    void blit(int x, int y, int w, int h, const uint16_t *src);  // RGB565 image, row-major

    // Text: UTF-8, 4-bit anti-aliased glyphs blended over the frame buffer (Fonts.h). y = top of the line box
    // (Font::asc above the baseline, Font::desc below). Returns the x after the text. bg = kNone: nothing behind it.
    int num(int x, int y, const char *s, const Fonts::Font &f, uint16_t fg, uint16_t bg = kNone);
    static int numW(const char *s, const Fonts::Font &f);
    // The console font (Fonts::kMono), integer scale: pixels replicated.
    int text(int x, int y, const char *s, uint16_t fg, uint16_t bg = kNone, uint8_t scale = 1);
    static int textW(const char *s, uint8_t scale = 1);

    void markAll() { mark(0, 0, (int)w_, (int)h_); }
    bool dirty() const { return dx1_ >= dx0_; }
    bool flushing() const { return st_ != 0; }
    void task();                                   // flush step; call every loop pass
    uint32_t frames() const { return frames_; }    // flushes completed
    uint32_t pixelsSent() const { return pxSent_; }

private:
    void mark(int x, int y, int w, int h);
    int  draw(int x, int y, const char *s, const Fonts::Font &f, uint16_t fg, uint16_t bg, uint8_t scale);
    bool clip(int &x, int &y, int &w, int &h) const;
    void convert(uint8_t k);

    uint16_t *fb_ = nullptr;
    uint16_t  w_ = 0, h_ = 0;
    uint8_t  *buf_[2] = {nullptr, nullptr};
    uint16_t  chunk_ = 0;                          // pixels per buffer
    uint8_t   order_ = 0;
    int       dx0_ = 0, dy0_ = 0, dx1_ = -1, dy1_ = -1;   // dirty, inclusive; empty when dx1 < dx0

    uint8_t   st_ = 0;                             // 0 idle, 1 window, 2 stream
    uint16_t  fx0_ = 0, fx1_ = 0, cx_ = 0, cy_ = 0;   // flush rect and cursor
    uint32_t  left_ = 0;                           // pixels not yet converted
    uint16_t  len_[2] = {0, 0};                    // bytes ready in each buffer; 0 = free
    uint8_t   prep_ = 0, send_ = 0, inflight_ = 0xFF;
    uint32_t  lastTe_ = 0, frames_ = 0, pxSent_ = 0;
};
