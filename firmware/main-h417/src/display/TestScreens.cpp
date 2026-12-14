#include "Place.h"
#include "TestScreens.h"

#include <string.h>

// Colours: DISPLAY-UI-SPEC section 1 (the BetterSPICE tokens).
namespace {

constexpr uint16_t kGround = Gfx::rgb(0x0D, 0x0D, 0x0D);
constexpr uint16_t kSurface = Gfx::rgb(0x1A, 0x1A, 0x1A);
constexpr uint16_t kRaised = Gfx::rgb(0x22, 0x22, 0x22);
constexpr uint16_t kRule = Gfx::rgb(0x2A, 0x2A, 0x2A);
constexpr uint16_t kText = Gfx::rgb(0xFF, 0xFF, 0xFF);
constexpr uint16_t kMuted = Gfx::rgb(0x88, 0x88, 0x88);
constexpr uint16_t kAccent = Gfx::rgb(0xFF, 0x6B, 0x00);
constexpr uint16_t kOk = Gfx::rgb(0x22, 0xC5, 0x5E);
constexpr uint16_t kDanger = Gfx::rgb(0xEF, 0x44, 0x44);
constexpr uint16_t kBlack = 0x0000u;
constexpr uint16_t kRed = 0xF800u, kGreen = 0x07E0u, kBlue = 0x001Fu, kWhite = 0xFFFFu;

using Fonts::Font;

// Text placed by baseline: every font shares the baseline, so mixed sizes line up.
LCD_CODE int put(Gfx &g, int x, int base, const char *s, const Font &f, uint16_t c)
{
    return g.num(x, base - f.asc, s, f, c);
}
LCD_CODE void putR(Gfx &g, int xr, int base, const char *s, const Font &f, uint16_t c) { put(g, xr - Gfx::numW(s, f), base, s, f, c); }
LCD_CODE void putC(Gfx &g, int cx, int base, const char *s, const Font &f, uint16_t c) { put(g, cx - Gfx::numW(s, f) / 2, base, s, f, c); }

constexpr uint16_t kDim = Gfx::rgb(0x6E, 0x6E, 0x6E);

// Anti-aliased shapes: 4 x 4 sub-samples per pixel, integer maths, units of 1/8 px.
// Capsule (radius = h / 2) ring of 1 px, and a filled disc.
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

LCD_CODE void capsule(Gfx &g, int x, int y, int w, int h, uint16_t c)
{
    for (int py = y; py < y + h; py++) {
        for (int px = x; px < x + w; px++) {
            const int o = capCover(px, py, x, y, w, h, h * 4);
            const int i = capCover(px, py, x, y, w, h, h * 4 - 8);
            const int a = o - i;
            if (a > 0) {
                g.pixelA(px, py, c, (uint8_t)(a >= 16 ? 15 : a));
            }
        }
    }
}

LCD_CODE void disc(Gfx &g, int x, int y, uint16_t c)       // 7 px dot
{
    for (int py = y; py < y + 7; py++) {
        for (int px = x; px < x + 7; px++) {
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

// Card: surface fill, 1 px border, 2 px radius.
LCD_CODE void box(Gfx &g, int x, int y, int w, int h, uint16_t border, uint16_t fill = kSurface)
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

// UTF-8 of one code point (up to 3 bytes), returns the length.
LCD_CODE int utf8(uint32_t cp, char *o)
{
    if (cp < 0x80u) {
        o[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800u) {
        o[0] = (char)(0xC0u | (cp >> 6));
        o[1] = (char)(0x80u | (cp & 0x3Fu));
        return 2;
    }
    o[0] = (char)(0xE0u | (cp >> 12));
    o[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
    o[2] = (char)(0x80u | (cp & 0x3Fu));
    return 3;
}

LCD_CODE int numStr(int v, char *o)
{
    char d[6];
    int  m = 0, n = 0;
    do {
        d[m++] = (char)('0' + v % 10);
        v /= 10;
    } while (v && m < 5);
    while (m) {
        o[n++] = d[--m];
    }
    return n;
}

}  // namespace

namespace TestScreens {

LCD_CODE void draw_bars(Gfx &g)
{
    const int w = g.w(), h = g.h();
    static const uint16_t kBars[8] = {kWhite, 0xFFE0u, 0x07FFu, kGreen, 0xF81Fu, kRed, kBlue, kBlack};
    const int bh = h / 2;
    for (int i = 0; i < 8; i++) {
        g.fill(i * w / 8, 0, (i + 1) * w / 8 - i * w / 8, bh, kBars[i]);
    }
    // ramps: 64 steps across, each 6-bit level of the panel once (R and B are 5-bit in RGB565: 32 levels)
    const int rh = (h - bh) / 4;
    for (int x = 0; x < w; x++) {
        const uint8_t v = (uint8_t)(x * 255 / (w - 1));
        g.vline(x, bh, rh, Gfx::rgb(v, 0, 0));
        g.vline(x, bh + rh, rh, Gfx::rgb(0, v, 0));
        g.vline(x, bh + 2 * rh, rh, Gfx::rgb(0, 0, v));
        g.vline(x, bh + 3 * rh, h - bh - 3 * rh, Gfx::rgb(v, v, v));
    }
    g.text(4, bh + 2, "R", kWhite);
    g.text(4, bh + rh + 2, "G", kWhite);
    g.text(4, bh + 2 * rh + 2, "B", kWhite);
    g.text(4, bh + 3 * rh + 2, "GREY", kRed);
    g.text(4, 4, "BARS: W Y C G M R B K", kBlack, kWhite);
}

// One sample line per font: the font drawn in itself, then its name, weight and size at the right.
LCD_CODE void draw_font(Gfx &g)
{
    g.clear(kGround);
    struct L { const Font *f; const char *s; const char *tag; };
    const L l[] = {
        {&Fonts::kXL, "0123456789", "xl 700 54"},
        {&Fonts::kValue, "Ag 0123 mV " U_MICRO "A " U_OHM U_DELTA U_ARROW, "value 600 32"},
        {&Fonts::kLabel, "VOLTAGE 12.462 mA " U_MICRO "A " U_PM U_DEG "C", "label 600 23"},
        {&Fonts::kSmall, "OUT ON CV REC USB3 34 " U_DEG "C", "small 600 19"},
        {&Fonts::kTiny, "AUTO 30 mA ENERGY OFF", "tiny 600 17"},
        {&Fonts::kMono, "0O 1lI 5S 8B -" U_MINUS "", "mono 500 18"},
    };
    int y = 4;
    for (const L &r : l) {
        const Font &f = *r.f;
        put(g, 4, y + f.asc, r.s, f, kText);
        putR(g, 476, y + f.asc, r.tag, Fonts::kSmall, kAccent);
        y += f.h + 4;
    }
}

LCD_CODE void draw_sheet(Gfx &g, const Font &f)
{
    g.clear(kGround);
    char hdr[48];
    int  n = 0;
    for (const char *p = f.name; *p && n < 12; p++) {
        hdr[n++] = *p;
    }
    hdr[n++] = ' ';
    n += numStr(f.cap, &hdr[n]);
    hdr[n++] = ' ';
    n += numStr(f.count, &hdr[n]);
    hdr[n] = '\0';
    int y = 0;
    put(g, 4, y + Fonts::kSmall.asc, hdr, Fonts::kSmall, kAccent);
    put(g, 4 + Gfx::numW(hdr, Fonts::kSmall) + 8, y + Fonts::kSmall.asc, "cap  glyphs", Fonts::kSmall, kMuted);
    y += Fonts::kSmall.h + 2;
    // every glyph, wrapped
    int  x = 4;
    char one[4];
    for (uint16_t i = 0; i < f.count; i++) {
        const int len = utf8(f.cp[i], one);
        one[len] = '\0';
        if (f.cp[i] == ' ') {
            continue;
        }
        const int adv = f.glyph[i].adv + f.track;
        if (x + adv > 476) {
            x = 4;
            y += f.h;
        }
        g.num(x, y, one, f, kText);
        x += adv + (f.h > 30 ? 2 : 1);
    }
    y += f.h + 2;
    if (f.digitAdv != 0 && y + 2 * f.h <= (int)g.h()) {            // tabular figures: both rows end at the same x
        g.num(4, y, "1111111111", f, kOk);
        y += f.h;
        g.num(4, y, "0000000000", f, kOk);
        y += f.h;
    }
    if (f.count > 30 && y + f.h <= (int)g.h()) {                    // confusable pairs
        g.num(4, y, "0O 1lI| 5S 8B Z2 -" U_MINUS U_ENDASH, f, kText);
    }
}

LCD_CODE void sheet_xl(Gfx &g) { draw_sheet(g, Fonts::kXL); }
LCD_CODE void sheet_value(Gfx &g) { draw_sheet(g, Fonts::kValue); }
LCD_CODE void sheet_label(Gfx &g) { draw_sheet(g, Fonts::kLabel); }
LCD_CODE void sheet_small(Gfx &g) { draw_sheet(g, Fonts::kSmall); }
LCD_CODE void sheet_tiny(Gfx &g) { draw_sheet(g, Fonts::kTiny); }
LCD_CODE void sheet_mono(Gfx &g) { draw_sheet(g, Fonts::kMono); }

LCD_CODE void draw_grid(Gfx &g)
{
    const int w = g.w(), h = g.h();
    g.clear(kBlack);
    const uint16_t gr = Gfx::rgb(0x50, 0x50, 0x50);
    for (int x = 40; x < w; x += 40) {
        g.vline(x, 0, h, gr);
    }
    for (int y = 40; y < h; y += 40) {
        g.hline(0, y, w, gr);
    }
    g.rect(0, 0, w, h, kWhite);                          // outermost pixel ring: every edge must show
    g.line(0, 0, w - 1, h - 1, kMuted);
    g.line(w - 1, 0, 0, h - 1, kMuted);
    // 1 px corner marks: 10 px L plus the corner pixel, a colour per corner
    struct C { int x, y, dx, dy; uint16_t c; const char *s; };
    const C k[4] = {{0, 0, 1, 1, kRed, "TL red"}, {w - 1, 0, -1, 1, kGreen, "TR green"},
                    {0, h - 1, 1, -1, kBlue, "BL blue"}, {w - 1, h - 1, -1, -1, kAccent, "BR orange"}};
    for (int i = 0; i < 4; i++) {
        for (int t = 0; t < 10; t++) {
            g.pixel(k[i].x + k[i].dx * t, k[i].y, k[i].c);
            g.pixel(k[i].x, k[i].y + k[i].dy * t, k[i].c);
        }
        const int tx = k[i].dx > 0 ? 14 : w - 14 - Gfx::textW(k[i].s);
        const int ty = k[i].dy > 0 ? 14 : h - 14 - Fonts::kMono.h;
        g.text(tx, ty, k[i].s, k[i].c, kBlack);
    }
    g.hline(w / 2 - 10, h / 2, 21, kAccent);
    g.vline(w / 2, h / 2 - 10, 21, kAccent);
    char s[16];
    // "WWW x HHH": no printf in the portable layer
    int n = 0;
    const int v[2] = {w, h};
    for (int i = 0; i < 2; i++) {
        char d[6];
        int  m = 0, x = v[i];
        do {
            d[m++] = (char)('0' + x % 10);
            x /= 10;
        } while (x && m < 5);
        while (m) {
            s[n++] = d[--m];
        }
        if (i == 0) {
            memcpy(&s[n], " x ", 3);
            n += 3;
        }
    }
    s[n] = '\0';
    putC(g, w / 2, h / 2 + 16 + Fonts::kMono.asc, s, Fonts::kMono, kText);
}

// SCREEN-01 home, one for one with pc/board/home-v2.src.html (positions are its absolute CSS boxes; baselines are
// box top + 0.9 em for Barlow, line-height 1).
LCD_CODE void draw_home(Gfx &g)
{
    g.clear(kGround);
    // status bar, y 0-23
    int x = 4;
    pill(g, x, "OUT ON", true, kOk);
    x += pillW("OUT ON", true) + 6;
    pill(g, x, "CV", false, 0);
    const char *r[3] = {"REC", "USB3", "34 " U_DEG "C"};
    x = 476;
    for (int i = 2; i >= 0; i--) {
        const bool d = i == 0;
        x -= pillW(r[i], d);
        pill(g, x, r[i], d, kDanger);
        x -= 6;
    }

    readout(g, 28, true, "VOLTAGE", "3.3002", "V", "SET", "3.3000", " V");
    readout(g, 116, false, "CURRENT", "12.462", "mA", "LIMIT", "1.500", " A");

    tile(g, 4, "POWER", "AVG", "41.12", " mW");
    tile(g, 207, "ENERGY", "05:12", "3.564", " mWh");

    sideKey(g, 28, 84, 55, 78, 101, "RANGE", "AUTO", "30 mA");
    sideKey(g, 116, 84, 154, 177, 0, "RESET", "ENERGY", nullptr);
    sideKey(g, 204, 82, 241, 264, 0, "HOLD", "OFF", nullptr);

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

const Screen kScreens[] = {
    {"bars", draw_bars, "colour bars, RGB ramps"},
    {"font", draw_font, "every font, one line each"},
    {"font-xl", sheet_xl, "glyph set: Barlow 700 54 px"},
    {"font-value", sheet_value, "glyph set: Barlow 600 32 px"},
    {"font-label", sheet_label, "glyph set: Barlow 600 23 px"},
    {"font-small", sheet_small, "glyph set: Barlow 600 19 px"},
    {"font-tiny", sheet_tiny, "glyph set: Barlow 600 17 px"},
    {"font-mono", sheet_mono, "glyph set: JetBrains Mono 500"},
    {"grid", draw_grid, "grid, border, corner marks"},
    {"home", draw_home, "SCREEN-01 home, static"},
};
const uint8_t kCount = (uint8_t)(sizeof(kScreens) / sizeof(kScreens[0]));

LCD_CODE const Screen *find(const char *name)
{
    for (uint8_t i = 0; i < kCount; i++) {
        if (strcmp(kScreens[i].name, name) == 0) {
            return &kScreens[i];
        }
    }
    return nullptr;
}

}  // namespace TestScreens
