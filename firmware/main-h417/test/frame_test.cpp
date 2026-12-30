// frame_test - the frame pacing on a timed model: the real display/Frame, Ili9488 and PanelScreen, the 8-bit bus at its measured
// speed, and a panel that scans its rows. Every rectangle written is checked against every refresh: all its rows new or all
// old. Then the frames a second of each screen while readings change. Build: test/host_tests.bat.
//
// Times: bus 67.6 ns a byte [V bench FP.35]; drawing 105 ns a pixel and 0.1 ms a band (130 ns where the
// columns are shaded), a new list 1.0 ms, new graph lines as in kCost (tools/rv32cycles on this code, 12-27, conservative cycles at
// 200 MHz, code in flash 8 cycles a word more), the scale of one lane a frame at a reading in it. The loop runs on a 1 ms tick and
// at every DMA end, as the V3F does.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "LcdBus.h"
#include "board_config.h"
#define private public   // the clip of a band: its size sets the drawing time
#include "display/Gfx.h"
#undef private
#include "display/FontPack.h"
#include "display/Frame.h"
#include "display/Ili9488.h"
#include "display/PanelScreen.h"
#include "shared_ui.hpp"

using namespace UiShare;

static int  g_bad;
static void check(bool ok, const std::string &what) { g_bad += ok ? 0 : 1; printf("  %s %s\n", ok ? "ok  " : "FAIL", what.c_str()); fflush(stdout); }

// ---- time and the panel's scan
static double   g_now, g_hz = 62.0, g_drift;   // us; drift: the refresh time swings by this part of itself
static uint32_t us() { return (uint32_t)(uint64_t)g_now; }
static std::vector<double> g_te, g_line;       // start of each refresh (its blank), time of a row in it
static uint32_t g_edges, g_false;              // counted by the interrupt; edges that are not the panel's
static size_t   g_seen;
static bool     g_stop;                        // no TE any more
static double   g_nextFalse = 1e18, g_falseEvery;
static void edges()
{
    while (g_te.empty() || g_te.back() < g_now + 1e5) {
        const double t = g_te.empty() ? 0.0 : g_te.back(), p = 1e6 / g_hz * (1.0 + g_drift * sin(t / 1e7));
        g_line.push_back(p / 504.0);
        g_te.push_back(t + p);
    }
    for (; g_seen < g_te.size() && g_te[g_seen] <= g_now; g_seen++) g_edges += g_stop ? 0u : 1u;
    if (g_falseEvery > 0 && g_now >= g_nextFalse) { g_edges++; g_false++; g_nextFalse = g_now + g_falseEvery * (0.5 + (rand() % 1000) / 1000.0); }
}

// ---- the bus: windows and the time each row of them was written
struct Win { int c0, c1, r0, r1; uint32_t frame; std::vector<double> at, end; };
static std::vector<Win> g_win;
static uint8_t  g_cmd, g_par[8];
static bool     g_busy;
static double   g_busAt;
static uint64_t g_bytes, g_wrong;
static size_t   g_got;
namespace LcdBus {
void begin() {}
void reset(bool) {}
void cmd(uint8_t c)
{
    if (g_busy) g_wrong++;
    g_cmd = c;
    if (c == 0x2A || c == 0x2B) return;
    if (c == 0x2C) {
        if (!g_win.empty() && g_got != g_win.back().at.size() * (size_t)(g_win.back().c1 - g_win.back().c0 + 1) * 2u) g_wrong++;   // cut short
        Win w; w.frame = Frame::stats().frames; w.c0 = g_par[0] << 8 | g_par[1]; w.c1 = g_par[2] << 8 | g_par[3]; w.r0 = g_par[4] << 8 | g_par[5]; w.r1 = g_par[6] << 8 | g_par[7];
        w.at.assign((size_t)(w.r1 - w.r0 + 1), 0); w.end = w.at; g_win.push_back(w); g_got = 0;
    }
}
void data(const uint8_t *p, uint32_t n)
{
    if (g_busy) g_wrong++;
    if (g_cmd == 0x2A) memcpy(g_par, p, 4);
    if (g_cmd == 0x2B) memcpy(g_par + 4, p, 4);
    const double t = g_now + 0.5, per = CFG_LCD_WRITE_PS * 1e-6;
    if (g_cmd == 0x2C && !g_win.empty()) {
        Win &w = g_win.back(); const uint32_t row = (uint32_t)(w.c1 - w.c0 + 1) * 2u;
        if (n % row != 0u || g_got % row != 0u) g_wrong++;
        for (uint32_t i = 0; i < n / row; i++) { const size_t r = g_got / row + i; if (r < w.at.size()) { w.at[r] = t + i * row * per; w.end[r] = t + (i + 1) * row * per; } else g_wrong++; }
        g_got += n; g_bytes += n;
    }
    g_busy = true; g_busAt = t + n * per + 0.5;
}
bool     busy() { g_busy = g_busy && g_busAt > g_now; return g_busy; }   // interrupts: they come during a pass too
uint32_t frames_te() { edges(); return g_edges; }
}  // namespace LcdBus

// Rectangles a refresh showed half old and half new. The pieces of one, same columns in one frame, count together.
static int crossed()
{
    int n = 0; size_t k0 = 0;
    std::vector<Win> all;
    for (const Win &w : g_win) {
        if (w.at.empty() || w.end.back() == 0) continue;
        Win *m = nullptr;
        for (size_t i = all.size(); i-- > 0 && all[i].frame == w.frame;) if (all[i].c0 == w.c0 && all[i].c1 == w.c1 && all[i].r1 + 1 == w.r0) { m = &all[i]; break; }
        if (!m) { all.push_back(w); continue; }
        m->r1 = w.r1; m->at.insert(m->at.end(), w.at.begin(), w.at.end()); m->end.insert(m->end.end(), w.end.begin(), w.end.end());
    }
    for (const Win &w : all) {
        while (k0 + 1 < g_te.size() && g_te[k0 + 1] < w.at[0] - 40000) k0++;
        bool bad = false;
        for (size_t k = k0; k + 1 < g_te.size() && g_te[k] < w.end.back(); k++) {
            int newer = 0, older = 0;
            for (size_t r = 0; r < w.at.size(); r++) {   // the row is read for g_line, 24 lines after TE and on
                const double a = g_te[k] + (24.0 + w.r0 + (double)r) * g_line[k + 1], b = a + g_line[k + 1];
                if (a >= w.end[r]) newer++; else if (b <= w.at[r]) older++; else { newer++; older++; }
            }
            bad |= newer != 0 && older != 0;
        }
        if (bad && getenv("FT_SHOW")) { size_t k = 0; while (g_te[k + 1] < w.at[0]) k++; printf("    rows %d-%d cols %d: written %.0f to %.0f us after TE, scan there %.0f to %.0f, refresh %.0f\n", w.r0, w.r1, w.c1 - w.c0 + 1, w.at[0] - g_te[k], w.end.back() - g_te[k], (24 + w.r0) * g_line[k + 1], (25 + w.r1) * g_line[k + 1], g_te[k + 1] - g_te[k]); }
        n += bad ? 1 : 0;
    }
    return n;
}

// ---- the loop
static double g_px = 0.105, g_band = 100.0, g_list = 1000.0, g_curve = 5200.0;
static void (*g_each)(uint32_t ms);
static void (*g_frame)();
static void loop(double ms)
{
    const double end = g_now + ms * 1000.0;
    while (g_now < end) {
        const double tick = floor(g_now / 1000.0) * 1000.0 + 1000.0;
        const bool   dma  = g_busy && g_busAt < tick;
        const double t    = dma ? g_busAt : tick;
        static uint32_t s_ms;
        g_now = t > g_now ? t : g_now;
        edges();
        if (g_busy && g_busAt <= g_now) g_busy = false;
        g_now += 8.0;
        const uint32_t m = us() / 1000u;
        if (m != s_ms) { if (g_each) g_each(m - s_ms); s_ms = m; }
        Ili9488::task(m);
        if (g_frame) g_frame();
        Frame::task();
        edges();
        if (g_busy && g_busAt <= g_now) g_busy = false;
    }
}
static void took(const Gfx &g, double k = 1.0) { g_now += g_band + k * g_px * (double)(g.cx1_ - g.cx0_ + 1) * (g.cy1_ - g.cy0_ + 1); }

static uint16_t s_buf[2u * CFG_LCD_BAND_PX];
static void start(double hz, Frame::Scene s)
{
    g_hz = hz; g_te.clear(); g_line.clear(); g_seen = 0; g_edges = g_false = 0; g_now = 0; g_busy = false; g_win.clear(); g_got = 0; g_bytes = 0; g_wrong = 0; g_stop = false; g_falseEvery = 0;
    g_drift = 0; g_each = nullptr; g_frame = nullptr; g_line.push_back(1e6 / hz / 504.0); edges();
    const Ili9488::Config c = {CFG_LCD_W, CFG_LCD_H, CFG_LCD_ROTATION, 1, 1, 0, CFG_LCD_FRMCTR1, CFG_LCD_RTNA, 1, 120, 120};
    Ili9488::begin(c, 0);
    Frame::begin(s_buf, sizeof(s_buf) / 2u, 480, 320, CFG_LCD_ROTATION, true, us);
    Frame::show(s, nullptr);
    loop(1700);   // up, and the refresh time measured
    g_win.clear(); g_got = 0; g_bytes = 0; Frame::clearStats();
}
static std::string text(const char *what, double s)
{
    char b[240]; const Frame::Stats &f = Frame::stats();
    snprintf(b, sizeof(b), "%s: %.1f frames/s, %.0f B a frame, longest %.1f ms, crossed %d (counted %u), refresh %u us, odd edges %u", what, f.frames / s, (double)g_bytes / (f.frames ? f.frames : 1), f.worstUs / 1000.0,
             crossed(), f.torn, f.scanUs, f.teOdd);
    return b;
}

// ---- 1: plain rectangles
static std::vector<Frame::Rect> g_rects;
static bool g_random;
static void plain(Gfx &g, const void *) { g.clear(0); took(g); }
static void mark()
{
    if (!Frame::next()) return;
    if (g_random) { g_rects.clear(); for (int i = rand() % 4 + 1; i > 0; i--) { const int w = rand() % 300 + 4, h = rand() % 200 + 4; g_rects.push_back({(int16_t)(rand() % (480 - w)), (int16_t)(rand() % (320 - h)), (int16_t)w, (int16_t)h}); } }
    for (const auto &r : g_rects) Frame::dirty(r);
}

// ---- 2: the real screens
static SharedUi ui;
static State    st;
static void     fence() {}
static uint32_t g_ms; static int g_kind;
static bool     g_one;
static uint32_t g_upd;
static double   g_fit = 0;
static uint32_t g_asked;   // refreshes of the panel taken for a frame, also one without a change
static void core(uint32_t ms)
{
    double v = 3.3, i = 4.2e-6;
    for (uint32_t k = 0; k < ms; k++) {
        const double s = ++g_ms / 1000.0;
        if (g_kind == 0) { i = .05 + .04 * sin(s * 3); v = 3.3 + .3 * sin(s * 2); }
        else if (g_kind == 3) {   // tools/recheck/fps60.py, "moving": VOLT 5, 6, 4, 7 V, a new one every 150 ms, no load
            static const double kV[] = {5, 6, 4, 7}; static double at = 5; const double to = kV[(g_ms / 150) & 3]; at = at < to ? std::min(at + .2, to) : std::max(at - .2, to);
            v = at + (rand() % 400) * 1e-6; i = ((rand() % 600) - 100) * 1e-9 + (g_ms % 150 < 12 ? (12 - (int)(g_ms % 150)) * 3e-5 * ((g_ms / 150) & 1 ? 1 : -1) : 0);
        }
        else if (g_kind == 4) i = 4.2e-6 + (rand() % 100) * 1e-9;
        else if (g_kind == 2) { i = (g_ms % 20 < 10 ? .1 : .005) + (rand() % 1000) * 1e-6; v = 3.3 - i * .1; }
        else { i = g_ms % 1000 < 5 ? .118 : g_ms % 100 < 2 ? 2e-3 : 4.2e-6 * (1 + (rand() % 100) * 2e-4); v = 3.3 - i * .1; }
        /* the single readings of the ms: LOW reads 2.2 uA to both sides, HIGH 7 mA (noise of 0.7 uA and 2.5 mA rms [V] 26.868) */
        const double nz = (fabs(i) < 4e-4 ? 2.2e-6 : fabs(i) < .04 ? 1e-4 : 7e-3) * (.8 + (rand() % 100) * .004);
        ui.ms[ui.msWr % kMsRing] = {(uint32_t)(v * 1e6) / 4u | 1u << kMsShift, (int32_t)(i * 1e9), msVolt((uint32_t)(v * 1e6 - 300)), msVolt((uint32_t)(v * 1e6 + 300)), msKey((int64_t)((i - nz) * 1e9)), msKey((int64_t)((i + nz) * 1e9))};
        ui.msWr = ui.msWr + 1u;
        if (g_ms % 100 != 0) continue;
        st.n++; st.flags = kOn | kVoltOk | kAmpOk | kVinOk | kClockOk | kSettings; st.mode = kCv; st.set.mv = 3300; st.set.ua = 500000; st.vinMv = 23600; st.totalMs += 100;
        for (int q = 0; q < 3; q++) { st.r.v[q] = (uint32_t)(v * 1e6); st.r.i[q] = (int64_t)(i * 1e9 * (1 + (q - 1) * .01 * (q > 0))); st.r.p[q] = (int64_t)(v * i * 1e9); }
        g_upd++;
    }
    PanelScreen::tick(ms);
}
static void live()   // v3f/Panel.cpp: snapshot, then live()
{
    static uint32_t s_upd;
    if (Frame::busy()) return;
    if (g_upd != s_upd) { s_upd = g_upd; PanelScreen::update(st); }
    if (Frame::next()) { g_asked++; if (PanelScreen::refresh(false)) g_now += g_curve + (g_ms % 100 < 17 ? g_list : g_ms % 100 < 33 ? g_fit : 0); }
}
static void screen(Gfx &g, const void *c) { PanelScreen::scene(g, c); took(g); }
static double page(const char *name, std::vector<uint8_t> keys, int kind, double curve, bool must = true, double hz = 62.0)
{
    memset(&ui, 0, sizeof(ui)); st = State{}; g_kind = kind; g_curve = curve; g_ms = 0;
    PanelScreen::begin(&ui, fence, "1.0.0"); PanelScreen::update(st); PanelScreen::refresh(true);
    start(hz, screen);
    for (uint8_t k : keys) { if (k >= 100) PanelScreen::key(5, 0, (int8_t)(k - 110)); else { PanelScreen::key(1, k, 0); PanelScreen::key(2, k, 0); } PanelScreen::update(st); }
    g_each = core; g_frame = live;
    loop(11000); g_win.clear(); g_got = 0; g_bytes = 0; Frame::clearStats();
    // a window may be open: start counting at the next one
    g_asked = 0; loop(10000);
    const double f = Frame::stats().frames / 10.0;
    if (getenv("FT_LIST")) for (size_t i = 0, n = 0; i < g_win.size() && n < 400; i++, n++) { const Win &w = g_win[i]; size_t k = 0; while (g_te[k + 1] < w.at[0]) k++;   // every window: its frame, its place, when after TE, where the scan was
        printf("    f%u rows %d-%d cols %d-%d: %.1f to %.1f ms after TE %zu, scan at row %.0f to %.0f\n", w.frame, w.r0, w.r1, w.c0, w.c1, (w.at[0] - g_te[k]) / 1000, (w.end.back() - g_te[k]) / 1000, k, (w.at[0] - g_te[k]) / g_line[k + 1] - 24, (w.end.back() - g_te[k]) / g_line[k + 1] - 24); }
    const std::string s = text(name, 10);
    /* torn is Frame's own guess from its slowest row. On thin bands of noise it says so a few times where no row was crossed */
    if (must) check(crossed() == 0 && (kind == 4 ? Frame::stats().torn * 100u <= Frame::stats().frames : Frame::stats().torn == 0), s); else printf("  info %s\n", s.c_str());
    return f;
}

int main(int argc, char **argv)
{
    static uint8_t fonts[400000]; FILE *f = argc > 1 ? fopen(argv[1], "rb") : nullptr; if (!f) { printf("usage: frame_test FONTS.BIN\n"); return 2; }
    const size_t n = fread(fonts, 1, sizeof(fonts), f); fclose(f); if (FontPack::load(fonts, (uint32_t)n) != FontPack::Status::Ok) { printf("fonts?\n"); return 2; }
    printf("three graph lanes, the whole 274 x 72 of each, every refresh\n");
    for (double hz : {58.0, 60.0, 62.0, 64.0}) {
        start(hz, plain); g_rects = {{12, 60, 274, 72}, {12, 140, 274, 72}, {12, 220, 274, 72}}; g_frame = mark; loop(10000);
        check(crossed() == 0 && Frame::stats().torn == 0 && Frame::stats().frames >= hz * 10 - 12, text((std::to_string((int)hz) + " Hz").c_str(), 10));
    }
    start(62, plain); g_drift = 0.01; g_frame = mark; loop(60000); check(crossed() == 0 && Frame::stats().frames >= 3650, text("refresh drifts 1 % and back in a minute", 60));
    printf("random rectangles, up to 300 x 200, up to 4 a frame\n");
    for (double hz : {58.0, 62.0, 64.0}) { g_random = true; start(hz, plain); g_frame = mark; loop(30000); const int c = crossed();
        check(c <= (int)Frame::stats().torn && Frame::stats().frames > 25 * 30, text((std::to_string((int)hz) + " Hz").c_str(), 30)); }
    g_random = false;
    printf("the whole screen, moving\n");
    start(62, plain); Frame::animate(true); loop(10000); check(crossed() == 0 && Frame::stats().frames >= 300, text("62 Hz", 10)); Frame::animate(false);
    printf("the TE line\n");
    start(62, plain); g_rects = {{12, 60, 274, 72}, {12, 140, 274, 72}, {12, 220, 274, 72}}; g_frame = mark; g_falseEvery = 3e5; g_nextFalse = g_now; loop(10000);
    check(Frame::stats().teOdd > 0 && Frame::stats().frames >= 550, text("a false edge three times a second: seen and counted", 10));
    start(62, plain); g_frame = mark; loop(1000); g_stop = true; loop(5000); check(Frame::stats().frames >= 300, text("TE stops: paced by the clock", 6));
    g_stop = false; loop(3000); g_win.clear(); g_got = 0; Frame::clearStats(); loop(5000); check(crossed() == 0 && Frame::stats().frames >= 300, text("TE is back", 5));
    check(g_wrong == 0, "every window filled to its last byte, no write on a busy bus");
    if (argc > 6) {   // try one: FONTS.BIN kind refresh_us list_us fit_us us_per_pixel [keys...]
        std::vector<uint8_t> keys = {1};
        for (int k = 7; k < argc; k++) keys.push_back((uint8_t)atoi(argv[k]));
        g_list = atof(argv[4]); g_fit = atof(argv[5]); g_px = atof(argv[6]);
        (void)page("tried", keys, atoi(argv[2]), atof(argv[3]));
        return g_bad ? 1 : 0;
    }
    printf("the real screens, readings change\n");
    check(page("home", {}, 0, 0) >= 9.5, "home: every reading");
    /* refresh() and tick() of a frame in ms, and us a pixel: sine, sensor, fast square, the set voltage moving, nothing but the
       noise of LOW. Three lanes, one trace. Counted 12-29 by tools/rv32cycles on this code, the lines of single readings (Now;
       Avg takes less), and 10 % more: with that the code of build m211 (5.7 ms, the scale
       2.0, 0.177 us on "moving") has the 37 ms and more, and the lost refreshes, that were measured on the unit. */
    struct Cost { const char *win; uint8_t turn; bool log; double ms[2][5], px[5]; };
    static const Cost kCost[] = {
        {"20 s", 110, false, {{3.03, 2.77, 3.39, 3.56, 3.31}, {1.75, 1.37, 1.72, 1.78, 1.66}}, {0.059, 0.053, 0.100, 0.094, 0.212}},
        {"20 s log", 110, true, {{3.98, 3.44, 3.74, 3.98, 3.29}, {1.94, 1.72, 1.88, 1.87, 1.66}}, {0.091, 0.058, 0.085, 0.087, 0.143}},
        {"200 ms", 108, false, {{3.21, 2.78, 2.98, 2.91, 3.08}, {1.41, 1.36, 1.74, 1.39, 1.35}}, {0.129, 0.081, 0.054, 0.061, 0.189}},
        {"200 ms log", 108, true, {{3.83, 3.40, 3.89, 3.68, 3.39}, {1.81, 1.70, 1.92, 1.81, 1.69}}, {0.145, 0.049, 0.083, 0.068, 0.152}},
        {"2 s", 109, false, {{3.42, 3.29, 4.09, 3.75, 3.61}, {1.87, 1.54, 1.97, 1.65, 1.52}}, {0.059, 0.044, 0.105, 0.055, 0.198}},
        {"2 s log", 109, true, {{4.59, 4.02, 4.62, 4.40, 3.99}, {2.12, 1.94, 2.22, 2.16, 1.93}}, {0.092, 0.044, 0.091, 0.060, 0.154}}};
    static const char *const kKind[] = {"sine", "sensor", "fast square", "moving", "noise"};
    for (const Cost &c : kCost) for (int one = 0; one < 2; one++) {
        double low = 1e9; uint32_t longest = 0;
        for (int k = 0; k < 5; k++) {
            std::vector<uint8_t> keys = {1};
            if (c.turn != 110) for (uint8_t x : {(uint8_t)8, c.turn, (uint8_t)8}) keys.push_back(x);
            if (c.log) keys.push_back(6);
            if (one) keys.push_back(5);
            const double more = 1.1;
            g_fit = 1200 * more; g_list = 1000 * more; g_band = 100 * more; g_px = c.px[k] * more;
            (void)page((std::string("graph ") + c.win + (one ? ", current, " : ", all three, ") + kKind[k]).c_str(), keys, k, c.ms[one][k] * 1000 * more);
            low = std::min(low, g_asked / 10.0); longest = std::max(longest, Frame::stats().worstUs);
        }
        g_fit = 0; g_list = 1000; g_band = 100; g_px = 0.105;
        const bool first = c.turn == 110 && !one;   // the window it starts with: with the moving voltage too under 14 ms
        check(low >= 60 && (!first || longest <= 14000), std::string("graph ") + c.win + (one ? ", one trace" : ", three lanes") + ": every refresh of the panel" + (first ? ", 14 ms a frame at most" : ""));
    }
    check(g_wrong == 0, "every window filled to its last byte, no write on a busy bus");
    printf("%s\n", g_bad ? "FRAME FAIL" : "FRAME PASS");
    return g_bad ? 1 : 0;
}
