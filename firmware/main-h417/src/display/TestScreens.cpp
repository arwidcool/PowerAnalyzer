#include "Place.h"
#include "TestScreens.h"

#include <string.h>

#include "Frame.h"
#include "Home.h"
#include "Ui.h"

// The bring-up screens (bars, fonts, glyph sheets, grid) are debug code: only with PA_TEST_SCREENS (env
// main_v3f_debug and the PC build). The release image has the home screen only.
#if PA_TEST_SCREENS
namespace {

using namespace Ui;
using Fonts::Font;

constexpr uint16_t kBlack = 0x0000u;
constexpr uint16_t kRed = 0xF800u, kGreen = 0x07E0u, kBlue = 0x001Fu, kWhite = 0xFFFFu;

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
#endif  // PA_TEST_SCREENS

namespace TestScreens {

#if PA_TEST_SCREENS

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
    for (const char *p = f.name; p != nullptr && *p && n < 12; p++) {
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

// Frame time readout of display/Frame (the last frame, worst, drawing, frames over budget, skipped TE edges), ms.
LCD_CODE void statsLine(Gfx &g, int y)
{
    const Frame::Stats &st = Frame::stats();
    struct F { const char *k; uint32_t v; bool ms; };
    const F f[] = {{"F ", st.frames, false}, {"  LAST ", st.lastUs, true}, {"  MAX ", st.worstUs, true},
                   {"  DRAW ", st.drawWorstUs, true}, {"  OVER ", st.over, false}, {"  SKIP ", st.skipped, false}};
    char s[96];
    int  n = 0;
    for (const F &e : f) {
        for (const char *p = e.k; *p; p++) {
            s[n++] = *p;
        }
        if (e.ms) {
            n += numStr((int)(e.v / 1000u), &s[n]);
            s[n++] = '.';
            s[n++] = (char)('0' + (e.v / 100u) % 10u);
        } else {
            n += numStr((int)(e.v % 100000u), &s[n]);
        }
    }
    s[n] = '\0';
    g.fill(0, y, g.w(), Fonts::kSmall.h, kGround);
    put(g, 4, y + Fonts::kSmall.asc, s, Fonts::kSmall, kAccent);
}

LCD_CODE void draw_anim(Gfx &g)
{
    Home::draw(g, Home::kMockup);
    const int t = (int)(Frame::frameUs() / 1000u);           // ms: the same for every band of a frame
    const int x = (t / 4) % ((int)g.w() + 80) - 80;          // 250 px/s
    g.fill(x, 24, 80, 266, kAccent);
    statsLine(g, 0);
}

LCD_CODE void draw_animFill(Gfx &g)
{
    const int t = (int)(Frame::frameUs() / 1000u);
    for (int y = 0; y < (int)g.h(); y++) {                   // a gradient that scrolls one full height per 2 s
        if (!g.visible(0, y, g.w(), 1)) {
            continue;
        }
        const int v = (y + t * (int)g.h() / 2000) % (int)g.h();
        const uint8_t c = (uint8_t)(v * 255 / (int)g.h());
        g.hline(0, y, g.w(), Gfx::rgb((uint8_t)(c / 2), (uint8_t)(c / 3), c));
    }
    const int x = 40 + ((t / 8) % 300);
    put(g, x, 190, "30.0", Fonts::kXL, kText);
    put(g, x + 130, 190, "FPS", Fonts::kValue, kAccent);
    disc(g, 460 - (t / 8) % 300, 240, kOk);
    capsule(g, 20 + (t / 16) % 200, 260, 220, 24, kText);
    statsLine(g, 0);
}
#endif  // PA_TEST_SCREENS

#if PA_TEST_SCREENS
LCD_CODE void draw_home(Gfx &g) { Home::draw(g, Home::kMockup); }
#else
LCD_CODE void draw_home(Gfx &) {}   // 'home' is the live screens (v3f/Panel): only its name is used
#endif

const Screen kScreens[] = {
#if PA_TEST_SCREENS
    {"bars", draw_bars, "colour bars, RGB ramps", false},
    {"font", draw_font, "every font, one line each", false},
    {"font-xl", sheet_xl, "glyph set: Barlow 700 54 px", false},
    {"font-value", sheet_value, "glyph set: Barlow 600 32 px", false},
    {"font-label", sheet_label, "glyph set: Barlow 600 23 px", false},
    {"font-small", sheet_small, "glyph set: Barlow 600 19 px", false},
    {"font-tiny", sheet_tiny, "glyph set: Barlow 600 17 px", false},
    {"font-mono", sheet_mono, "glyph set: JetBrains Mono 500", false},
    {"grid", draw_grid, "grid, border, corner marks", false},
    {"anim", draw_anim, "home redrawn every frame, frame times", true},
    {"fill", draw_animFill, "full-screen moving gradient, frame times", true},
#endif
    {"home", draw_home, "SCREEN-01 home", false},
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
