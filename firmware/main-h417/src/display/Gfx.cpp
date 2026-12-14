#include "Place.h"
#include "Gfx.h"

#include <string.h>

#include "Ili9488.h"
#include "LcdBus.h"

namespace {
// 5-bit / 6-bit channel mix, a = 1..14 of 15 (a/15 of fg over bg).
LCD_CODE uint16_t mixA(uint16_t fg, uint16_t bg, uint32_t a)
{
    const uint32_t b = 15u - a;
    const uint32_t r = (((fg >> 11) & 31u) * a + ((bg >> 11) & 31u) * b + 7u) / 15u;
    const uint32_t g = (((fg >> 5) & 63u) * a + ((bg >> 5) & 63u) * b + 7u) / 15u;
    const uint32_t l = ((fg & 31u) * a + (bg & 31u) * b + 7u) / 15u;
    return (uint16_t)((r << 11) | (g << 5) | l);
}
}  // namespace

LCD_CODE void Gfx::begin(uint16_t *fb, uint16_t w, uint16_t h, uint8_t *buf, uint32_t bufBytes, uint8_t order)
{
    fb_    = fb;
    w_     = w;
    h_     = h;
    order_ = order;
    // each buffer a whole number of 4-pixel groups (12 bytes): word DMA beats stay whole
    uint32_t px = bufBytes / 2u / 3u;
    px -= px % 4u;
    chunk_   = (uint16_t)(px > 0xFFFFu ? 0xFFFCu : px);
    buf_[0]  = buf;
    buf_[1]  = buf + (uint32_t)chunk_ * 3u;
    st_      = 0;
    len_[0]  = len_[1] = 0;
    dx0_     = 0;
    dx1_     = -1;
    frames_  = 0;
    pxSent_  = 0;
}

LCD_CODE bool Gfx::clip(int &x, int &y, int &w, int &h) const
{
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (y < 0) {
        h += y;
        y = 0;
    }
    if (x + w > (int)w_) {
        w = (int)w_ - x;
    }
    if (y + h > (int)h_) {
        h = (int)h_ - y;
    }
    return w > 0 && h > 0;
}

LCD_CODE void Gfx::mark(int x, int y, int w, int h)
{
    if (!clip(x, y, w, h)) {
        return;
    }
    if (!dirty()) {
        dx0_ = x;
        dy0_ = y;
        dx1_ = x + w - 1;
        dy1_ = y + h - 1;
        return;
    }
    if (x < dx0_) dx0_ = x;
    if (y < dy0_) dy0_ = y;
    if (x + w - 1 > dx1_) dx1_ = x + w - 1;
    if (y + h - 1 > dy1_) dy1_ = y + h - 1;
}

LCD_CODE void Gfx::fill(int x, int y, int w, int h, uint16_t c)
{
    if (!fb_ || !clip(x, y, w, h)) {
        return;
    }
    for (int j = 0; j < h; j++) {
        uint16_t *p = &fb_[(uint32_t)(y + j) * w_ + (uint32_t)x];
        for (int i = 0; i < w; i++) {
            p[i] = c;
        }
    }
    mark(x, y, w, h);
}

LCD_CODE void Gfx::pixelA(int x, int y, uint16_t c, uint8_t a)
{
    if (!fb_ || a == 0u || x < 0 || y < 0 || x >= (int)w_ || y >= (int)h_) {
        return;
    }
    uint16_t *d = &fb_[(uint32_t)y * w_ + (uint32_t)x];
    *d = a >= 15u ? c : mixA(c, *d, a);
    mark(x, y, 1, 1);
}

LCD_CODE void Gfx::pixel(int x, int y, uint16_t c)
{
    if (fb_ && x >= 0 && y >= 0 && x < (int)w_ && y < (int)h_) {
        fb_[(uint32_t)y * w_ + (uint32_t)x] = c;
        mark(x, y, 1, 1);
    }
}

LCD_CODE void Gfx::rect(int x, int y, int w, int h, uint16_t c)
{
    if (w <= 0 || h <= 0) {
        return;
    }
    hline(x, y, w, c);
    hline(x, y + h - 1, w, c);
    vline(x, y, h, c);
    vline(x + w - 1, y, h, c);
}

LCD_CODE void Gfx::line(int x0, int y0, int x1, int y1, uint16_t c)
{
    const int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    const int dy = y1 > y0 ? y0 - y1 : y1 - y0;   // negative
    const int sx = x0 < x1 ? 1 : -1;
    const int sy = y0 < y1 ? 1 : -1;
    int       e  = dx + dy;
    for (int n = 0; n <= dx - dy; n++) {          // at most dx + |dy| + 1 points
        pixel(x0, y0, c);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        const int e2 = 2 * e;
        if (e2 >= dy) {
            e += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            e += dx;
            y0 += sy;
        }
    }
}

LCD_CODE void Gfx::blit(int x, int y, int w, int h, const uint16_t *src)
{
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            pixel(x + i, y + j, src[(uint32_t)j * (uint32_t)w + (uint32_t)i]);
        }
    }
}

namespace {

// Next code point of a UTF-8 string; advances s. Anything malformed is '?'.
LCD_CODE uint32_t nextCp(const char *&s)
{
    const uint8_t c = (uint8_t)*s++;
    if (c < 0x80u) {
        return c;
    }
    int n = (c >= 0xE0u) ? 2 : 1;
    uint32_t cp = (c >= 0xE0u) ? (uint32_t)(c & 0x0Fu) : (uint32_t)(c & 0x1Fu);
    if (c < 0xC0u || c >= 0xF0u) {
        return '?';
    }
    for (; n; n--) {
        if ((((uint8_t)*s) & 0xC0u) != 0x80u) {
            return '?';
        }
        cp = (cp << 6) | (uint32_t)(((uint8_t)*s++) & 0x3Fu);
    }
    return cp == 0x2126u ? 0x3A9u : cp;                // ohm sign = Omega
}

LCD_CODE const Fonts::Glyph *glyphOf(const Fonts::Font &f, uint32_t cp)
{
    for (int pass = 0; pass < 2; pass++) {
        int lo = 0, hi = (int)f.count - 1;
        while (lo <= hi) {
            const int m = (lo + hi) / 2;
            if (f.cp[m] == cp) {
                return &f.glyph[m];
            }
            if (f.cp[m] < cp) {
                lo = m + 1;
            } else {
                hi = m - 1;
            }
        }
        cp = '?';                                       // not in this font: question mark, then nothing
    }
    return nullptr;
}

}  // namespace

LCD_CODE int Gfx::textW(const char *s, uint8_t scale) { return numW(s, Fonts::kMono) * scale; }

LCD_CODE int Gfx::text(int x, int y, const char *s, uint16_t fg, uint16_t bg, uint8_t scale)
{
    return draw(x, y, s, Fonts::kMono, fg, bg, scale ? scale : 1);
}

LCD_CODE int Gfx::numW(const char *s, const Fonts::Font &f)
{
    int w = 0;
    while (*s) {
        const Fonts::Glyph *g = glyphOf(f, nextCp(s));
        w += g ? g->adv + f.track : 0;
    }
    return w;
}

LCD_CODE int Gfx::num(int x, int y, const char *s, const Fonts::Font &f, uint16_t fg, uint16_t bg)
{
    return draw(x, y, s, f, fg, bg, 1);
}

// One line: y = top of the line box, baseline = y + f.asc. Alpha is blended over what is in the frame buffer.
LCD_CODE int Gfx::draw(int x, int y, const char *s, const Fonts::Font &f, uint16_t fg, uint16_t bg, uint8_t sc)
{
    if (!fb_) {
        return x;
    }
    if (bg != kNone) {
        fill(x, y, numW(s, f) * sc, f.h * sc, bg);
    }
    const int base = y + f.asc * sc;
    while (*s) {
        const Fonts::Glyph *g = glyphOf(f, nextCp(s));
        if (!g) {
            continue;
        }
        const int gx = x + g->x * sc, gy = base - g->y * sc;
        mark(gx, gy, g->w * sc, g->h * sc);
        const uint8_t *tok = &f.data[g->off];
        const uint32_t all = (uint32_t)g->w * g->h;
        uint32_t       pos = 0;
        while (pos < all) {
            const uint8_t  t   = *tok++;
            const uint32_t a   = t >> 4;
            uint32_t       run = (uint32_t)(t & 15u) + 1u;
            for (; run && pos < all; run--, pos++) {
                if (a == 0u) {
                    continue;
                }
                const int px = gx + (int)(pos % g->w) * sc, py = gy + (int)(pos / g->w) * sc;
                for (int j = 0; j < sc; j++) {
                    for (int i = 0; i < sc; i++) {
                        const int ax = px + i, ay = py + j;
                        if (ax < 0 || ay < 0 || ax >= (int)w_ || ay >= (int)h_) {
                            continue;
                        }
                        uint16_t *d = &fb_[(uint32_t)ay * w_ + (uint32_t)ax];
                        *d = a >= 15u ? fg : mixA(fg, *d, a);
                    }
                }
            }
        }
        x += (g->adv + f.track) * sc;
    }
    return x;
}

// RGB565 -> 3 bus bytes. The panel takes colour from D7:D2 (ILI9488 4.7.3.2): 5/6 bits widened to 8, top bits kept.
LCD_CODE void Gfx::convert(uint8_t k)
{
    uint8_t *o = buf_[k];
    uint32_t n = left_ < chunk_ ? left_ : chunk_;
    left_ -= n;
    len_[k] = (uint16_t)(n * 3u);
    const uint8_t ri = order_ ? 2u : 0u, bi = order_ ? 0u : 2u;
    while (n) {
        const uint16_t *p   = &fb_[(uint32_t)cy_ * w_ + cx_];
        uint32_t        run = (uint32_t)(fx1_ - cx_) + 1u;
        if (run > n) {
            run = n;
        }
        for (uint32_t i = 0; i < run; i++) {
            const uint16_t c = p[i];
            const uint8_t  r = (uint8_t)(c >> 11), g = (uint8_t)((c >> 5) & 63u), b = (uint8_t)(c & 31u);
            o[ri] = (uint8_t)((r << 3) | (r >> 2));
            o[1]  = (uint8_t)((g << 2) | (g >> 4));
            o[bi] = (uint8_t)((b << 3) | (b >> 2));
            o += 3;
        }
        n -= run;
        cx_ = (uint16_t)(cx_ + run);
        if (cx_ > fx1_) {
            cx_ = fx0_;
            cy_++;
        }
    }
}

LCD_CODE void Gfx::task()
{
    if (!fb_) {
        return;
    }
    if (st_ == 0) {
        if (!dirty() || !Ili9488::ready()) {
            return;
        }
        const uint32_t te = LcdBus::frames_te();
        if (te != 0u && te == lastTe_) {          // TE alive: one flush per panel frame, started in V-blank
            return;
        }
        lastTe_ = te;
        if (!Ili9488::window((uint16_t)dx0_, (uint16_t)dy0_, (uint16_t)dx1_, (uint16_t)dy1_)) {
            return;
        }
        fx0_ = (uint16_t)dx0_;
        fx1_ = (uint16_t)dx1_;
        cx_  = fx0_;
        cy_  = (uint16_t)dy0_;
        left_ = (uint32_t)(dx1_ - dx0_ + 1) * (uint32_t)(dy1_ - dy0_ + 1);
        pxSent_ += left_;
        dx0_ = 0;
        dx1_ = -1;                                  // later drawing marks a new rectangle
        len_[0] = len_[1] = 0;
        prep_ = send_ = 0;
        inflight_ = 0xFF;
        st_       = 1;
    }
    if (st_ == 1) {
        if (!Ili9488::ready()) {                    // CASET/PASET/RAMWR still going out
            return;
        }
        st_ = 2;
    }
    for (uint8_t step = 0; step < 2; step++) {
        if (!LcdBus::busy() && len_[send_]) {        // a ready buffer goes out the moment the bus is free
            LcdBus::data(buf_[send_], len_[send_]);
            inflight_   = send_;
            len_[send_] = 0;
            send_ ^= 1u;
        }
        const bool sending = LcdBus::busy() && inflight_ == prep_;
        if (left_ && !len_[prep_] && !sending) {     // fill the other buffer while the DMA runs
            convert(prep_);
            prep_ ^= 1u;
        }
    }
    if (!left_ && !len_[0] && !len_[1] && !LcdBus::busy()) {
        st_ = 0;
        frames_++;
    }
}
