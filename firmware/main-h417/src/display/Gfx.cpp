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
LCD_CODE GFX_INLINE uint32_t div15(uint32_t x) { return (x * 0x8889u) >> 19; }

LCD_CODE GFX_INLINE uint16_t bswap(uint16_t v) { return (uint16_t)((v >> 8) | (v << 8)); }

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

LCD_CODE bool Gfx::cut(int &x, int &y, int &w, int &h) const { return clip(x, y, w, h); }

LCD_CODE void Gfx::fill(int x, int y, int w, int h, uint16_t c)
{
    if (!buf_ || !clip(x, y, w, h)) {
        return;
    }
    const uint16_t v = st(c);
    // Runs along the contiguous direction, two pixels per store. A run shorter than 4 (a line across it) goes
    // pixel by pixel along the other direction instead: one call per line, not per pixel.
    const bool colsC = sy_ == 1 || sy_ == -1, rowsC = sx_ == 1 || sx_ == -1;
    if (rowsC && w >= 4) {
        for (int j = 0; j < h; j++) {
            span(sx_ > 0 ? ptr(x, y + j) : ptr(x + w - 1, y + j), (uint32_t)w, v);
        }
    } else if (colsC && h >= 4) {
        for (int i = 0; i < w; i++) {
            span(sy_ > 0 ? ptr(x + i, y) : ptr(x + i, y + h - 1), (uint32_t)h, v);
        }
    } else if (w >= h) {
        for (int j = 0; j < h; j++) {
            uint16_t *p = ptr(x, y + j);
            for (int i = 0; i < w; i++, p += sx_) {
                *p = v;
            }
        }
    } else {
        for (int i = 0; i < w; i++) {
            uint16_t *p = ptr(x + i, y);
            for (int j = 0; j < h; j++, p += sy_) {
                *p = v;
            }
        }
    }
}

LCD_CODE void Gfx::ramp(Ramp &r, uint16_t c, uint16_t u0, uint16_t u1) const
{
    r.c = c;
    const uint16_t u[2] = {u0, u1};
    for (int k = 0; k < 2; k++) {
        r.under[k]    = st(u[k]);
        r.over[k][0]  = r.under[k];
        r.over[k][15] = st(c);
        for (uint32_t a = 1u; a < 15u; a++) {
            r.over[k][a] = st(mix(c, u[k], a));
        }
    }
}

LCD_CODE void Gfx::column(int x, int a, int b, uint8_t alpha, const Ramp &r)
{
    if (b <= a) {
        return;
    }
    const uint16_t u0 = r.under[0], u1 = r.under[1];
    const auto put = [&](uint16_t *d, uint32_t k) {
        const uint16_t v = *d;
        *d = v == u0 ? r.over[0][k] : v == u1 ? r.over[1][k] : k >= 15u ? r.over[0][15] : k == 0u ? v : st(mix(r.c, st(v), k));
    };
    int            y0 = a >> 4, y1 = (b - 1) >> 4;
    uint16_t      *p  = ptr(x, y0);
    if (y0 == y1) {
        if (y0 >= cy0_ && y0 <= cy1_) {
            put(p, (uint32_t)((b - a) * alpha) / 16u);
        }
        return;
    }
    if (y0 >= cy0_ && y0 <= cy1_) {
        put(p, (uint32_t)((16 - (a & 15)) * alpha) / 16u);
    }
    if (y1 >= cy0_ && y1 <= cy1_) {
        put(ptr(x, y1), (uint32_t)((b - y1 * 16) * alpha) / 16u);
    }
    y0 = y0 + 1 < cy0_ ? cy0_ : y0 + 1;
    y1 = y1 - 1 > cy1_ ? cy1_ : y1 - 1;
    if (y0 > y1 || alpha == 0u) {
        return;
    }
    p = ptr(x, y0);
    int n = y1 - y0 + 1;
    if (sy_ == 1 || sy_ == -1) {   /* two pixels at a time where nothing but the ground lies under them */
        p = sy_ > 0 ? p : p - (n - 1);
        if (alpha >= 15u) {
            span(p, (uint32_t)n, r.over[0][15]);
            return;
        }
        if (((uintptr_t)p & 2u) != 0u) {
            put(p++, alpha);
            n--;
        }
        const uint16_t o  = r.over[0][alpha];
        const uint32_t uu = (uint32_t)u0 | ((uint32_t)u0 << 16), oo = (uint32_t)o | ((uint32_t)o << 16);
        for (; n >= 2; n -= 2, p += 2) {
            Word *const q = reinterpret_cast<Word *>(p);
            if (*q == uu) {
                *q = oo;
            } else {
                put(p, alpha);
                put(p + 1, alpha);
            }
        }
        if (n != 0) {
            put(p, alpha);
        }
        return;
    }
    for (; n > 0; n--, p += sy_) {
        put(p, alpha);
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
    if (f.count == 0u) {
        return nullptr;
    }
    if (cp >= 32u && cp < 128u && f.ascii[cp - 32u] != 0xFFu) {   // the common case: a table, no search
        return &f.glyph[f.ascii[cp - 32u]];
    }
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
        // Visible columns of the glyph, and per run only the part inside them is touched.
        const int  vc0 = gx >= cx0_ ? 0 : cx0_ - gx;
        const int  vc1 = gx + gw - 1 <= cx1_ ? gw - 1 : cx1_ - gx;
        int32_t    rowOff = o0_ + (int32_t)gx * sx_ + (int32_t)gy * sy_;
        int        col = 0, row = 0;
        bool       rowIn = gy >= cy0_ && gy <= cy1_;
        const int  lastRow = cy1_ - gy;   // rows past this are below the clip: stop decoding
        for (uint32_t pos = 0; pos < all && row <= lastRow;) {
            const uint8_t  t = *tok++;
            const uint32_t a = t >> 4;
            uint32_t       left = (uint32_t)(t & 15u) + 1u;
            if (left > all - pos) {
                left = all - pos;
            }
            pos += left;
            while (left != 0u) {
                int k = gw - col;
                if (k > (int)left) {
                    k = (int)left;
                }
                if (a != 0u && rowIn) {
                    const int i0 = col > vc0 ? col : vc0;
                    const int i1 = col + k - 1 < vc1 ? col + k - 1 : vc1;
                    if (i0 <= i1) {
                        uint16_t *d = buf_ + rowOff + (int32_t)i0 * sx_;
                        int       n = i1 - i0 + 1;
                        if (a >= 15u) {
                            for (; n > 0; n--, d += sx_) {
                                *d = fgv;
                            }
                        } else {
                            // a/15 of fg over what is there: the fg part once per run (Gfx::mix, inlined)
                            const uint32_t b  = 15u - a;
                            const uint32_t fr = ((fg >> 11) & 31u) * a + 7u, fgg = ((fg >> 5) & 63u) * a + 7u;
                            const uint32_t fb = (fg & 31u) * a + 7u;
                            for (; n > 0; n--, d += sx_) {
                                const uint16_t o = swap_ ? bswap(*d) : *d;
                                const uint16_t m = (uint16_t)((div15(fr + ((o >> 11) & 31u) * b) << 11) |
                                                              (div15(fgg + ((o >> 5) & 63u) * b) << 5) |
                                                              div15(fb + (o & 31u) * b));
                                *d = swap_ ? bswap(m) : m;
                            }
                        }
                    }
                }
                col += k;
                left -= (uint32_t)k;
                if (col == gw) {
                    col = 0;
                    row++;
                    rowOff += sy_;
                    rowIn = gy + row >= cy0_ && gy + row <= cy1_;
                }
            }
        }
    }
    return x;
}
