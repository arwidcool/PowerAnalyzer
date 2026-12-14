#include "Place.h"
#include "Home.h"

#include <string.h>

#include "Ui.h"

// Ui helpers, shared with the test screens.
namespace Ui {

LCD_CODE int put(Gfx &g, int x, int base, const char *s, const Fonts::Font &f, uint16_t c)
{
    return g.num(x, base - f.asc, s, f, c);
}
LCD_CODE void putR(Gfx &g, int xr, int base, const char *s, const Fonts::Font &f, uint16_t c) { put(g, xr - Gfx::numW(s, f), base, s, f, c); }
LCD_CODE void putC(Gfx &g, int cx, int base, const char *s, const Fonts::Font &f, uint16_t c) { put(g, cx - Gfx::numW(s, f) / 2, base, s, f, c); }

// Anti-aliased shapes: 4 x 4 sub-samples per pixel, integer maths, units of 1/8 px.
// Capsule (radius = h / 2) ring of 1 px, and a filled disc.
namespace {
LCD_CODE uint8_t capCover(int px, int py, int x, int y, int w, int h, int r8)
{
    const int rr = h * 4, xl = x * 8 + rr, xr = (x + w) * 8 - rr, cy = y * 8 + rr;
    int       n = 0;
    for (int j = 0; j < 4; j++) {
        for (int i = 0; i < 4; i++) {
            const int sx = px * 8 + 1 + 2 * i, sy = py * 8 + 1 + 2 * j;
            const int dx = sx < xl ? xl - sx : (sx > xr ? sx - xr : 0), dy = sy - cy;
            if (dx * dx + dy * dy <= r8 * r8) {
                n++;
            }
        }
    }
    return (uint8_t)n;
}

// Ring cover of one pixel, outer minus inner.
LCD_CODE int ring(int px, int py, int x, int y, int w, int h)
{
    return capCover(px, py, x, y, w, h, h * 4) - capCover(px, py, x, y, w, h, h * 4 - 8);
}

// Pixel covers of a ring of height h (h <= kCapH), worked out once: the left end cap (columns 0 .. h / 2 - 1 from the
// left edge, the right cap is its mirror: the sample offsets 1, 3, 5, 7 are symmetric) and the straight middle
// (column kCapW). Same numbers as ring() per pixel, for any pill at least h + 1 wide.
constexpr int kCapH = 32, kCapW = kCapH / 2;
struct CapTable {
    int     h;
    uint8_t a[kCapH][kCapW + 1];
};
CapTable s_cap;

LCD_CODE const CapTable &capTable(int h)
{
    if (s_cap.h != h) {
        const int w = h + 2;
        for (int j = 0; j < h; j++) {
            for (int k = 0; k < h / 2; k++) {
                s_cap.a[j][k] = (uint8_t)ring(k, j, 0, 0, w, h);
            }
            s_cap.a[j][kCapW] = (uint8_t)ring(h / 2, j, 0, 0, w, h);
        }
        s_cap.h = h;
    }
    return s_cap;
}

}  // namespace

// Only the pixels inside the clip (a band) are worked out, from the table.
LCD_CODE void capsule(Gfx &g, int x, int y, int w, int h, uint16_t c)
{
    int cx = x, cy = y, cw = w, ch = h;
    if (!g.cut(cx, cy, cw, ch)) {
        return;
    }
    const bool      tab = h <= kCapH && (h & 1) == 0 && w > h;
    const CapTable *t   = tab ? &capTable(h) : nullptr;
    for (int py = cy; py < cy + ch; py++) {
        for (int px = cx; px < cx + cw; px++) {
            int a;
            if (t != nullptr) {
                const int l = px - x, r = x + w - 1 - px;
                a = t->a[py - y][l < h / 2 ? l : (r < h / 2 ? r : kCapW)];
            } else {
                a = ring(px, py, x, y, w, h);
            }
            if (a > 0) {
                g.pixelA(px, py, c, (uint8_t)(a >= 16 ? 15 : a));
            }
        }
    }
}

LCD_CODE void disc(Gfx &g, int x, int y, uint16_t c)       // 7 px dot
{
    int cx = x, cy = y, cw = 7, ch = 7;
    if (!g.cut(cx, cy, cw, ch)) {
        return;
    }
    for (int py = cy; py < cy + ch; py++) {
        for (int px = cx; px < cx + cw; px++) {
            int n = 0;
            for (int j = 0; j < 4; j++) {
                for (int i = 0; i < 4; i++) {
                    const int dx = px * 8 + 1 + 2 * i - (x * 8 + 28), dy = py * 8 + 1 + 2 * j - (y * 8 + 28);
                    n += dx * dx + dy * dy <= 28 * 28 ? 1 : 0;
                }
            }
            g.pixelA(px, py, c, (uint8_t)(n >= 16 ? 15 : n));
        }
    }
}

LCD_CODE void box(Gfx &g, int x, int y, int w, int h, uint16_t border, uint16_t fill)
{
    g.fill(x, y, w, h, fill);
    g.rect(x, y, w, h, border);
    g.pixel(x, y, kGround);
    g.pixel(x + w - 1, y, kGround);
    g.pixel(x, y + h - 1, kGround);
    g.pixel(x + w - 1, y + h - 1, kGround);
    g.pixelA(x, y, border, 6);
    g.pixelA(x + w - 1, y, border, 6);
    g.pixelA(x, y + h - 1, border, 6);
    g.pixelA(x + w - 1, y + h - 1, border, 6);
}

}  // namespace Ui

using namespace Ui;

namespace {

// Status pill, 24 px high: capsule, optional dot, text. Returns the width.
LCD_CODE int pillW(const char *s, bool withDot) { return 16 + (withDot ? 12 : 0) + Gfx::numW(s, Fonts::kSmall); }
LCD_CODE void pill(Gfx &g, int x, const char *s, bool withDot, uint16_t d)
{
    const int w = pillW(s, withDot);
    capsule(g, x, 0, w, 24, kRule);
    if (withDot) {
        disc(g, x + 8, 9, d);
    }
    put(g, x + 8 + (withDot ? 12 : 0), 20, s, Fonts::kSmall, kText);
}

// A readout card (402 x 84): eyebrow, XL value and unit, divider, eyebrow + value on the right.
LCD_CODE void readout(Gfx &g, int y, bool focus, const char *eyebrow, const char *val, const char *unit, const char *eb2,
                      const char *v2, const char *u2)
{
    box(g, 4, y, 402, 84, focus ? kAccent : kRule);
    put(g, 13, y + 27, eyebrow, Fonts::kLabel, kMuted);
    const int x = put(g, 11, y + 74, val, Fonts::kXL, kText);
    put(g, x + 6, y + 74, unit, Fonts::kValue, kMuted);
    g.fill(255, y + 9, 1, 66, kRule);
    put(g, 267, y + 35, eb2, Fonts::kLabel, kMuted);
    const int e = put(g, 267, y + 66, v2, Fonts::kValue, kText);
    put(g, e, y + 66, u2, Fonts::kLabel, kMuted);
}

LCD_CODE void tile(Gfx &g, int x, const char *eyebrow, const char *note, const char *val, const char *unit)
{
    box(g, x, 204, 199, 82, kRule);
    put(g, x + 9, 233, eyebrow, Fonts::kLabel, kMuted);
    putR(g, x + 190, 233, note, Fonts::kLabel, kDim);
    const int e = put(g, x + 9, 272, val, Fonts::kValue, kText);
    put(g, e, 272, unit, Fonts::kValue, kMuted);
}

// Right soft key, 66 wide, three baselines.
LCD_CODE void sideKey(Gfx &g, int y, int h, int b1, int b2, int b3, const char *a, const char *b, const char *c)
{
    box(g, 410, y, 66, h, kRule);
    putC(g, 443, b1, a, Fonts::kSmallT, kText);
    putC(g, 443, b2, b, Fonts::kTiny, kMuted);
    if (c) {
        putC(g, 443, b3, c, Fonts::kTiny, kMuted);
    }
}

}  // namespace

namespace Home {

const View kMockup = {
    "OUT ON", true, "CV", {"REC", "USB3", "34 " U_DEG "C"},
    "3.3002", "3.3000", "12.462", "mA", "1.500", " A",
    "41.12", " mW", "AVG", "3.564", " mWh", "05:12",
    "AUTO", "30 mA", false,
};

// SCREEN-01 home, one for one with pc/board/home-v2.src.html (positions are its absolute CSS boxes; baselines are
// box top + 0.9 em for Barlow, line-height 1).
LCD_CODE void draw(Gfx &g, const View &v)
{
    g.clear(kGround);
    // status bar, y 0-23
    int x = 4;
    pill(g, x, v.out, true, v.outOn ? kOk : kMuted);
    x += pillW(v.out, true) + 6;
    if (v.mode[0] != '\0') {
        pill(g, x, v.mode, false, 0);
    }
    const char *const *r = v.pills;
    x = 476;
    for (int i = 2; i >= 0; i--) {
        if (r[i] == nullptr || r[i][0] == '\0') {
            continue;
        }
        const bool d = i == 0;
        x -= pillW(r[i], d);
        pill(g, x, r[i], d, kDanger);
        x -= 6;
    }

    readout(g, 28, true, "VOLTAGE", v.v, "V", "SET", v.vset, " V");
    readout(g, 116, false, "CURRENT", v.i, v.iUnit, "LIMIT", v.lim, v.limUnit);

    tile(g, 4, "POWER", v.pNote, v.p, v.pUnit);
    tile(g, 207, "ENERGY", v.eNote, v.e, v.eUnit);

    sideKey(g, 28, 84, 55, 78, 101, "RANGE", v.rangeMode, v.range);
    sideKey(g, 116, 84, 154, 177, 0, "RESET", "ENERGY", nullptr);
    sideKey(g, 204, 82, 241, 264, 0, "HOLD", v.hold ? "ON" : "OFF", nullptr);

    static const char *const kBot[5] = {"HOME", "GRAPH", "STATS", "LOG", "SETUP"};
    for (int i = 0; i < 5; i++) {
        const int bx = 2 + i * 96;
        box(g, bx, 290, 92, 28, kRule, i == 0 ? kRaised : kSurface);
        if (i == 0) {
            g.fill(bx + 1, 315, 90, 2, kAccent);
        }
        putC(g, bx + 46, 312, kBot[i], Fonts::kSmallT, i == 0 ? kText : kMuted);
    }
}

namespace {
LCD_CODE bool diff(const char *a, const char *b) { return strcmp(a, b) != 0; }
LCD_CODE bool diffP(const char *a, const char *b) { return diff(a ? a : "", b ? b : ""); }
}  // namespace

// Boxes from draw() above: status bar y 0-23, readouts 402 x 84 at y 28 and 116 split at the divider x 255, tiles
// 199 x 82 at y 204, soft keys 66 wide at x 410.
LCD_CODE uint8_t changed(const View &a, const View &b, Frame::Rect *out)
{
    uint8_t n = 0;
    if (diff(a.out, b.out) || a.outOn != b.outOn || diff(a.mode, b.mode) || diffP(a.pills[0], b.pills[0]) ||
        diffP(a.pills[1], b.pills[1]) || diffP(a.pills[2], b.pills[2])) {
        out[n++] = Frame::Rect{0, 0, 480, 24};
    }
    if (diff(a.v, b.v)) {
        out[n++] = Frame::Rect{4, 28, 251, 84};
    }
    if (diff(a.vset, b.vset)) {
        out[n++] = Frame::Rect{256, 28, 150, 84};
    }
    if (diff(a.i, b.i) || diff(a.iUnit, b.iUnit)) {
        out[n++] = Frame::Rect{4, 116, 251, 84};
    }
    if (diff(a.lim, b.lim) || diff(a.limUnit, b.limUnit)) {
        out[n++] = Frame::Rect{256, 116, 150, 84};
    }
    if (diff(a.p, b.p) || diff(a.pUnit, b.pUnit) || diff(a.pNote, b.pNote)) {
        out[n++] = Frame::Rect{4, 204, 199, 82};
    }
    if (diff(a.e, b.e) || diff(a.eUnit, b.eUnit) || diff(a.eNote, b.eNote)) {
        out[n++] = Frame::Rect{207, 204, 199, 82};
    }
    if (diff(a.rangeMode, b.rangeMode) || diff(a.range, b.range)) {
        out[n++] = Frame::Rect{410, 28, 66, 84};
    }
    if (a.hold != b.hold) {
        out[n++] = Frame::Rect{410, 204, 66, 82};
    }
    return n;
}

}  // namespace Home
