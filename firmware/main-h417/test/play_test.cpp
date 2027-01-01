// play_test.cpp - host test of v3f/Play: a clip on a FAT32 image through the real Fat32, Play and Ili9488 code, with a
// timed model of the card and of the panel bus. Every byte the panel gets is checked. Build: test/host_tests.bat.
//
// Timing model: card clock 25 or 50 MHz, 4 bits, 1041 clocks a block, command and stop 60 us, a wait before every read
// (0.1 - 0.8 ms, and a long one now and then); bus 67.6 ns a byte (bench FP.35); main loop on a 1 ms tick and on every DMA end.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "LcdBus.h"
#include "board_config.h"
#include "display/Ili9488.h"
#include "v3f/Fat32.h"
#include "v3f/Play.h"
#include "v3f/SdCard.h"

static int g_bad;
static void check(bool ok, const std::string &what)
{
    g_bad += ok ? 0 : 1;
    printf("  %s %s\n", ok ? "ok  " : "FAIL", what.c_str());
}

// ---- time
static double   g_now;   // us
static uint32_t us() { return (uint32_t)(uint64_t)g_now; }
static uint32_t g_rnd = 1;
static uint32_t rnd() { g_rnd ^= g_rnd << 13; g_rnd ^= g_rnd >> 17; g_rnd ^= g_rnd << 5; return g_rnd; }

// ---- card: sparse image
static std::map<uint32_t, std::vector<uint8_t>> g_blk;
static uint8_t *blk(uint32_t lba) { auto &v = g_blk[lba]; if (v.empty()) v.assign(512, 0); return v.data(); }
static void p16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void p32(uint8_t *p, uint32_t v) { p16(p, v); p16(p + 2, v >> 16); }
static uint8_t px(uint32_t frame, uint32_t i) { return (uint8_t)((frame * 37u + i * 7u + (i >> 8) * 13u + (i >> 16)) & 255u); }

static double   g_mhz = 25, g_slowUs = 0;
static int      g_slowEvery = 0, g_failAt = -1, g_failN = 1, g_reads;
static bool     g_rd, g_rdEnd, g_rdOk, g_noCard;
static double   g_rdAt;
static uint32_t g_rdLba;
static uint16_t g_rdN;
static uint8_t *g_rdDst;
static uint64_t g_clipBlk;
static std::map<uint32_t, uint32_t> g_clip;   // lba -> file block
static uint32_t g_clipFrames;

static void fill(uint32_t lba, uint8_t *d)
{
    auto c = g_clip.find(lba);
    if (c != g_clip.end() && c->second != 0u) {
        const uint32_t b = c->second - 1u, f = b / 600u, o = (b % 600u) * 512u;
        for (uint32_t i = 0; i < 512u; i++) d[i] = px(f, o + i);
        return;
    }
    auto it = g_blk.find(lba);
    if (it == g_blk.end()) memset(d, 0, 512); else memcpy(d, it->second.data(), 512);
}

namespace SdCard {
State state() { return g_noCard ? State::NoCard : g_rd ? State::Reading : State::Ready; }
bool again() { return false; }
bool read(uint32_t lba, uint16_t n, uint8_t *dst)
{
    if (g_rd || n == 0 || n > CFG_SD_MAX_BLOCKS || ((uintptr_t)dst & 15u)) return false;
    double t = 120.0 + 100.0 + rnd() % 700u + n * 1041.0 / g_mhz;
    g_reads++;
    if (g_slowEvery && g_reads % g_slowEvery == 0) t += g_slowUs;
    g_rd = true; g_rdEnd = false; g_rdAt = g_now + t; g_rdLba = lba; g_rdN = n; g_rdDst = dst;
    memset(dst, 0xEE, n * 512u);   // the DMA owns it now
    return true;
}
bool readDone(bool &ok) { if (!g_rdEnd) return false; g_rdEnd = false; ok = g_rdOk; return true; }
}
static void cardEnd()
{
    g_rd = false; g_rdEnd = true;
    g_rdOk = !(g_failAt >= 0 && g_reads >= g_failAt && g_reads < g_failAt + g_failN);
    if (g_rdOk) for (uint16_t i = 0; i < g_rdN; i++) fill(g_rdLba + i, g_rdDst + i * 512u);
}

// ---- panel bus
static const uint8_t *g_p;
static uint32_t g_torn, g_n, g_px, g_frame, g_wrong, g_wins, g_teN;
static double   g_first, g_busAt, g_tePeriod, g_frameT0, g_worst;
static bool     g_busy, g_ram;
static std::vector<double> g_start;
namespace SdIo {
bool busy() { return false; }   // no web file operation in this test
}  // namespace SdIo

namespace LcdBus {
void begin() {}
void reset(bool) {}
void cmd(uint8_t c)
{
    if (g_busy) g_wrong++;
    if (c == 0x2Cu) {
        if (g_px % (320u * 480u * 2u) != 0u) g_wrong++;   // a frame cut short
        g_wins++; g_frameT0 = g_now; g_start.push_back(g_now);
    }
    g_ram = c == 0x2Cu;
}
void data(const uint8_t *p, uint32_t n)
{
    if (g_busy) g_wrong++;
    if (g_ram && g_tePeriod > 0) {   // the panel reads row r after 24 blank lines and r more, 504 in all
        const uint32_t r0 = (g_px % 307200u) / 640u, r1 = r0 + n / 640u - 1u;
        const double   line = g_tePeriod / 504.0, row = 640.0 * CFG_LCD_WRITE_PS * 1e-6;
        for (uint32_t r : {r0, r1}) {        // the refresh that shows a new row first must be the same for every row of a frame
            const double at = g_now + (r - r0) * row, k = ceil((at - (24.0 + r) * line) / g_tePeriod);
            if (r == 0u) g_first = k;
            g_torn += k != g_first ? 1u : 0u;
        }
    }
    g_busy = true; g_p = p; g_n = n; g_busAt = g_now + n * CFG_LCD_WRITE_PS * 1e-6 + 1.0;
}
bool busy() { return g_busy; }
uint32_t frames_te() { return g_tePeriod > 0 ? 1u + (uint32_t)(g_now / g_tePeriod) : 0u; }
}
static void busEnd()
{
    g_busy = false;
    if (!g_ram) return;
    for (uint32_t i = 0; i < g_n; i++) g_wrong += g_p[i] != px(g_frame % g_clipFrames, g_px % 307200u + i);   // at the end: the buffer stood still
    g_px += g_n;
    if (g_px % 307200u == 0u) {
        g_frame++;
        const double t = g_now - g_frameT0;
        g_worst = t > g_worst ? t : g_worst;
    }
}

static void run(double ms)
{
    const double end = g_now + ms * 1000.0;
    while (g_now < end) {
        double t = (uint64_t)(g_now / 1000.0) * 1000.0 + 1000.0;
        int    e = 0;
        if (g_rd && g_rdAt < t) { t = g_rdAt; e = 1; }
        if (g_busy && g_busAt < t) { t = g_busAt; e = 2; }
        g_now = t > g_now ? t : g_now;
        if (e == 1) cardEnd();
        if (e == 2) busEnd();
        g_now += 15.0;   // the pass
        Ili9488::task(us() / 1000u);
        Play::task();
    }
}

// FAT32 card with CLIP.PAV: pieces = how many runs of clusters it is in
static void card(uint32_t frames, uint32_t spc, uint32_t pieces, uint32_t fps100, int broken)
{
    g_blk.clear(); g_clip.clear();
    g_clipFrames = frames;
    const uint32_t size = (1u + frames * 600u) * 512u, n = (size + spc * 512u - 1u) / (spc * 512u);
    const uint32_t clusters = n * 2u + 70000u, rsvd = 32u, fatSz = (clusters + 2u) * 4u / 512u + 1u, data = rsvd + 2u * fatSz;
    uint8_t *v = blk(0);
    v[0] = 0xEB; p16(v + 11, 512); v[13] = (uint8_t)spc; p16(v + 14, rsvd); v[16] = 2; p32(v + 32, data + clusters * spc);
    p32(v + 36, fatSz); p32(v + 44, 2); memcpy(v + 82, "FAT32   ", 8); v[510] = 0x55; v[511] = 0xAA;
    auto setFat = [&](uint32_t c, uint32_t x) { p32(blk(rsvd + c / 128u) + (c % 128u) * 4u, x); };
    setFat(2, 0x0FFFFFFFu);
    std::vector<uint32_t> chain;
    const uint32_t per = (n + pieces - 1u) / pieces;
    for (uint32_t i = 0; i < n; i++) chain.push_back(5u + i + (i / per) * 3u);
    uint8_t *e = blk(data);
    memcpy(e, "CLIP    PAV", 11); e[11] = 0x20; p16(e + 20, chain[0] >> 16); p16(e + 26, chain[0]); p32(e + 28, broken == 2 ? size - 512u : size);
    for (uint32_t i = 0; i < n; i++) {
        setFat(chain[i], broken == 3 && i == n / 2u ? 0u : i + 1u < n ? chain[i + 1u] : 0x0FFFFFFFu);
        for (uint32_t s = 0; s < spc; s++) g_clip[data + (chain[i] - 2u) * spc + s] = i * spc + s;
    }
    uint8_t *h = blk(data + (chain[0] - 2u) * spc);
    memcpy(h, broken == 1 ? "PAVX" : "PAV1", 4); p16(h + 4, 320); p16(h + 6, 480); p32(h + 8, frames); p16(h + 12, fps100); h[14] = CFG_LCD_ROTATION;
    g_rd = g_rdEnd = g_noCard = false; g_reads = 0; g_failAt = -1; g_slowEvery = 0;
    g_px = g_frame = g_wrong = g_wins = g_torn = 0; g_worst = 0; g_start.clear();
}

static std::string text(const char *what)
{
    char s[240];
    const Play::Stats &p = Play::stats();
    snprintf(s, sizeof(s), "%s: %u frames, %u.%02u fps, %u late, %u torn (model %u), longest frame %.1f ms, wrong bytes %u", what, p.frames,
             p.fps100 / 100u, p.fps100 % 100u, p.late, p.torn, g_torn, g_worst / 1000.0, g_wrong);
    return s;
}

static const uint8_t s_other[19200] = {};

int main()
{
    const Ili9488::Config c = {320, 480, CFG_LCD_ROTATION, 1, 1, 0, CFG_LCD_FRMCTR1, CFG_LCD_RTNA, 1, 120, 120};
    Ili9488::begin(c, 0);
    run(400);
    const double teHz[] = {62.0, 60.0, 34.0, 0.0};
    for (double mhz : {50.0, 25.0}) {
        for (double te : teHz) {
            for (uint32_t pieces : {1u, 40u}) {
                g_mhz = mhz; g_tePeriod = te > 0 ? 1e6 / te : 0;
                card(90, pieces == 1u ? 64u : 8u, pieces, 3000, 0);
                Play::start("CLIP    PAV", true, us);
                run(10000);
                char w[100];
                snprintf(w, sizeof(w), "SD %.0f MHz, TE %.0f Hz, %u pieces, loop 10 s", mhz, te, pieces);
                const Play::Stats &p = Play::stats();
                check(Play::state() == Play::State::Playing && g_wrong == 0 && p.fps100 >= 2950 && p.fps100 <= 3050 && p.torn == 0 && g_torn == 0 &&
                          p.late == 0 && p.frames >= 296 && g_worst < 29000.0, text(w));
                Play::stop();
                run(50);
            }
        }
    }
    g_mhz = 50; g_tePeriod = 1e6 / 60.0;
    card(60, 64, 1, 3000, 0); g_slowEvery = 40; g_slowUs = 15000;
    Play::start("CLIP    PAV", true, us); run(10000);
    check(g_wrong == 0 && Play::stats().fps100 >= 2850, text("50 MHz, card pauses 15 ms twice a second"));
    Play::stop(); run(200);
    card(60, 64, 1, 3000, 0); g_slowEvery = 150; g_slowUs = 150000;
    Play::start("CLIP    PAV", true, us); run(10000);
    check(g_wrong == 0 && Play::state() == Play::State::Playing && Play::stats().frames > 230, text("card pauses 150 ms: picture stays right, goes on"));
    Play::stop(); run(300);
    card(60, 64, 1, 3000, 0);
    Play::start("CLIP    PAV", false, us); run(3000);
    check(Play::state() == Play::State::Done && !Play::active() && !Play::busy() && Play::stats().frames == 60 && g_wrong == 0, text("once: all frames, then done"));
    card(1, 64, 1, 3000, 0);
    Play::start("CLIP    PAV", false, us); run(300);
    check(Play::state() == Play::State::Held && Play::stats().frames == 1 && g_wrong == 0, text("one picture"));
    card(20, 64, 1, 1250, 0);
    Play::start("CLIP    PAV", true, us); run(5000);
    check(Play::stats().fps100 > 1150 && Play::stats().fps100 < 1350 && g_wrong == 0, text("12.5 fps clip"));
    card(60, 64, 1, 3000, 0);   // a new clip while the old one is going out
    Play::start("CLIP    PAV", true, us);
    g_rd = false;
    Play::stop(); run(100);
    card(60, 64, 1, 3000, 0); g_failAt = 30; g_failN = 2;
    Play::start("CLIP    PAV", true, us); run(3000);
    check(Play::state() == Play::State::Playing && g_wrong == 0, text("two failed reads: read again"));
    Play::stop(); run(100);
    card(60, 64, 1, 3000, 0); g_failAt = 30; g_failN = 100000;
    Play::start("CLIP    PAV", true, us); run(1000);
    check(Play::state() == Play::State::ReadError, "card gone: read error");
    Play::stop(); run(100);
    card(60, 64, 1, 3000, 0);
    Play::start("CLIP    PAV", true, us); run(1000);
    if (g_rd) { g_rd = false; g_rdEnd = true; g_rdOk = false; } g_noCard = true; run(1000); g_noCard = false; run(200);   // maybe another card by now
    check(Play::state() == Play::State::ReadError && g_wrong == 0, "card out and back in a clip: read error, not on with another card");
    card(2, 64, 1, 3000, 1); Play::start("CLIP    PAV", true, us); run(200);
    check(Play::state() == Play::State::BadFile, "wrong header: not a clip");
    card(2, 64, 1, 3000, 2); Play::start("CLIP    PAV", true, us); run(200);
    check(Play::state() == Play::State::BadFile, "cut file: not a clip");
    card(2, 64, 1, 3000, 3); Play::start("CLIP    PAV", true, us); run(200);
    check(Play::state() == Play::State::Broken, "chain ends early: damaged");
    card(2, 64, 1, 3000, 0); Play::start("NONE    PAV", true, us); run(200);
    check(Play::state() == Play::State::NoFile, "no such file");
    card(90, 1, 600, 3000, 0); Play::start("CLIP    PAV", true, us); run(3000);
    check(Play::state() == Play::State::Fragmented, "600 pieces: refused");
    card(2, 64, 1, 3000, 0); g_noCard = true; Play::start("CLIP    PAV", true, us); run(200);
    check(Play::state() == Play::State::NoCard, "no card");
    /* A key or the output ends the intro in the middle of a frame. The clip ring is free once the last piece has left: what the screens
     * send to the panel after it is not the clip's. Else the stream loses the RAM it waits in with every frame drawn. */
    card(60, 64, 1, 3000, 0);
    Play::start("CLIP    PAV", false, us); run(500);
    for (int i = 0; i < 200 && !(LcdBus::busy() && g_ram); i++) run(0.05);
    Play::stop();
    const bool still = !Play::ringFree();
    run(20);
    const bool idle = Play::ringFree();
    g_ram = false;
    LcdBus::data(s_other, sizeof(s_other));   /* a band of the home screen */
    check(still && idle && LcdBus::busy() && Play::ringFree(), "clip stopped: its ring is free, also while the home screen is drawn");
    run(20);
    printf("%s\n", g_bad ? "PLAY FAIL" : "PLAY PASS");
    return g_bad ? 1 : 0;
}
