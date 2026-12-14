#include "Place.h"
#include "Gfx.h"

#include <stddef.h>

namespace {

#if defined(__GNUC__)
typedef uint32_t __attribute__((may_alias)) Word;   // two pixels in one store
#else
typedef uint32_t Word;
#endif

// n pixels of v from p upward, two per 32-bit store where aligned.
LCD_CODE void span(uint16_t *p, uint32_t n, uint16_t v)
{
    if (n != 0u && ((uintptr_t)p & 2u) != 0u) {
        *p++ = v;
        n--;
    }
    Word          *q  = reinterpret_cast<Word *>(p);
    const uint32_t vv = (uint32_t)v | ((uint32_t)v << 16);
    for (; n >= 2u; n -= 2u) {
        *q++ = vv;
    }
    if (n != 0u) {
        *reinterpret_cast<uint16_t *>(q) = v;
    }
}

// x / 15 for x < 4096, exact (test/gfx_test.cpp checks every value): no divide instruction.
LCD_CODE inline uint32_t div15(uint32_t x) { return (x * 0x8889u) >> 19; }

LCD_CODE inline uint16_t bswap(uint16_t v) { return (uint16_t)((v >> 8) | (v << 8)); }

}  // namespace

// 5-bit / 6-bit channel mix, a = 1..14 of 15 (a/15 of fg over bg), rounded.
LCD_CODE uint16_t Gfx::mix(uint16_t fg, uint16_t bg, uint32_t a)
{
    const uint32_t b = 15u - a;
    const uint32_t r = div15(((fg >> 11) & 31u) * a + ((bg >> 11) & 31u) * b + 7u);
    const uint32_t g = div15(((fg >> 5) & 63u) * a + ((bg >> 5) & 63u) * b + 7u);
    const uint32_t l = div15((fg & 31u) * a + (bg & 31u) * b + 7u);
    return (uint16_t)((r << 11) | (g << 5) | l);
}

LCD_CODE void Gfx::begin(uint16_t *fb, uint16_t w, uint16_t h)
{
    target(fb, w, h, 0, 1, (int32_t)w, 0, 0, (int)w - 1, (int)h - 1, false);
}

LCD_CODE void Gfx::target(uint16_t *buf, uint16_t w, uint16_t h, int32_t o0, int32_t sx, int32_t sy, int x0, int y0,
                          int x1, int y1, bool swap)
{
    buf_  = buf;
    w_    = w;
    h_    = h;
    o0_   = o0;
    sx_   = sx;
    sy_   = sy;
    cx0_  = x0 < 0 ? 0 : x0;
    cy0_  = y0 < 0 ? 0 : y0;
    cx1_  = x1 >= (int)w ? (int)w - 1 : x1;
    cy1_  = y1 >= (int)h ? (int)h - 1 : y1;
    swap_ = swap;
}

LCD_CODE bool Gfx::visible(int x, int y, int w, int h) const
{
    return w > 0 && h > 0 && x <= cx1_ && y <= cy1_ && x + w - 1 >= cx0_ && y + h - 1 >= cy0_;
}

LCD_CODE uint16_t Gfx::at(int x, int y) const
{
    if (!buf_ || x < cx0_ || y < cy0_ || x > cx1_ || y > cy1_) {
        return 0u;
    }
    const uint16_t v = *ptr(x, y);
    return swap_ ? bswap(v) : v;
}

LCD_CODE bool Gfx::clip(int &x, int &y, int &w, int &h) const
{
    if (x < cx0_) {
        w -= cx0_ - x;
        x = cx0_;
    }
    if (y < cy0_) {
        h -= cy0_ - y;
        y = cy0_;
    }
    if (x + w - 1 > cx1_) {
        w = cx1_ - x + 1;
    }
    if (y + h - 1 > cy1_) {
        h = cy1_ - y + 1;
    }
    return w > 0 && h > 0;
}

LCD_CODE void Gfx::fill(int x, int y, int w, int h, uint16_t c)
{
    if (!buf_ || !clip(x, y, w, h)) {
        return;
    }
    const uint16_t v = st(c);
    if (sx_ == 1 || sx_ == -1) {                   // screen rows are contiguous in memory
        for (int j = 0; j < h; j++) {
            span(sx_ > 0 ? ptr(x, y + j) : ptr(x + w - 1, y + j), (uint32_t)w, v);
        }
    } else if (sy_ == 1 || sy_ == -1) {            // screen columns are (panel scan order, landscape)
        for (int i = 0; i < w; i++) {
            span(sy_ > 0 ? ptr(x + i, y) : ptr(x + i, y + h - 1), (uint32_t)h, v);
        }
    } else {
        for (int j = 0; j < h; j++) {
            for (int i = 0; i < w; i++) {
                *ptr(x + i, y + j) = v;
            }
        }
    }
}

LCD_CODE void Gfx::pixelA(int x, int y, uint16_t c, uint8_t a)
{
    if (!buf_ || a == 0u || x < cx0_ || y < cy0_ || x > cx1_ || y > cy1_) {
        return;
    }
    uint16_t *d = ptr(x, y);
    if (a >= 15u) {
        *d = st(c);
    } else {
        *d = st(mix(c, swap_ ? bswap(*d) : *d, a));
    }
}

LCD_CODE void Gfx::pixel(int x, int y, uint16_t c)
{
    if (buf_ && x >= cx0_ && y >= cy0_ && x <= cx1_ && y <= cy1_) {
        *ptr(x, y) = st(c);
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
    if (!visible(x0 < x1 ? x0 : x1, y0 < y1 ? y0 : y1, (x1 > x0 ? x1 - x0 : x0 - x1) + 1,
                 (y1 > y0 ? y1 - y0 : y0 - y1) + 1)) {
        return;
    }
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
    if (!visible(x, y, w, h)) {
        return;
    }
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

// One line: y = top of the line box, baseline = y + f.asc. Alpha is blended over what is there. A glyph outside the
// clip is skipped whole; one inside it runs without a test per pixel.
LCD_CODE int Gfx::draw(int x, int y, const char *s, const Fonts::Font &f, uint16_t fg, uint16_t bg, uint8_t sc)
{
    if (!buf_) {
        return x;
    }
    if (bg != kNone) {
        fill(x, y, numW(s, f) * sc, f.h * sc, bg);
    }
    const uint16_t fgv  = st(fg);
    const int      base = y + f.asc * sc;
    while (*s) {
        const Fonts::Glyph *g = glyphOf(f, nextCp(s));
        if (!g) {
            continue;
        }
        const int gx = x + g->x * sc, gy = base - g->y * sc, gw = g->w, gh = g->h;
        x += (g->adv + f.track) * sc;
        if (gw == 0 || gh == 0 || !visible(gx, gy, gw * sc, gh * sc)) {
            continue;
        }
        const uint8_t *tok = &f.data[g->off];
        const uint32_t all = (uint32_t)gw * (uint32_t)gh;
        if (sc != 1u) {                                // scaled console text: rare, per pixel
            for (uint32_t pos = 0; pos < all;) {
                const uint8_t  t   = *tok++;
                const uint8_t  a   = (uint8_t)(t >> 4);
                uint32_t       run = (uint32_t)(t & 15u) + 1u;
                for (; run && pos < all; run--, pos++) {
                    const int px = gx + (int)(pos % (uint32_t)gw) * sc, py = gy + (int)(pos / (uint32_t)gw) * sc;
                    for (int j = 0; j < sc; j++) {
                        for (int i = 0; i < sc; i++) {
                            pixelA(px + i, py + j, fg, a);
                        }
                    }
                }
            }
            continue;
        }
        const bool inside = gx >= cx0_ && gy >= cy0_ && gx + gw - 1 <= cx1_ && gy + gh - 1 <= cy1_;
        int32_t    rowOff = o0_ + (int32_t)gx * sx_ + (int32_t)gy * sy_;
        int32_t    off    = rowOff;
        int        col = 0, row = 0;
        bool       rowIn = inside || (gy >= cy0_ && gy <= cy1_);
        for (uint32_t pos = 0; pos < all;) {
            const uint8_t  t = *tok++;
            const uint32_t a = t >> 4;
            uint32_t       left = (uint32_t)(t & 15u) + 1u;
            if (left > all - pos) {
                left = all - pos;
            }
            pos += left;
            while (left != 0u) {
                uint32_t k = (uint32_t)(gw - col);
                if (k > left) {
                    k = left;
                }
                if (a != 0u && rowIn) {
                    int32_t o = off;
                    for (uint32_t i = 0; i < k; i++, o += sx_) {
                        if (!inside) {
                            const int px = gx + col + (int)i;
                            if (px < cx0_ || px > cx1_) {
                                continue;
                            }
                        }
                        uint16_t *d = buf_ + o;
                        if (a >= 15u) {
                            *d = fgv;
                        } else {
                            *d = st(mix(fg, swap_ ? bswap(*d) : *d, a));
                        }
                    }
                }
                col += (int)k;
                left -= k;
                off += (int32_t)k * sx_;
                if (col == gw) {
                    col = 0;
                    row++;
                    rowOff += sy_;
                    off   = rowOff;
                    rowIn = inside || (gy + row >= cy0_ && gy + row <= cy1_);
                }
            }
        }
    }
    return x;
}
