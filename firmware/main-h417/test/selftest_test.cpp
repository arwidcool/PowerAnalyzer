// selftest_test: the real board/SelfTest.cpp with sense leads, a stepping load and a dead OUT+ buffer. PC only.
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <initializer_list>
enum { PD3 = 0x33, OUTPUT = 1 };
#ifndef SELFTEST_CPP
#define SELFTEST_CPP "board/SelfTest.cpp"
#endif
#include SELFTEST_CPP

static uint32_t g_ms;
static bool     g_cos, g_k1, g_scan, g_verbose;
static uint32_t g_scanAt, g_faults, g_closedMs;
static uint8_t  g_mask;
static Ads1115::ScanFn g_fn;
static void    *g_ctx;
static double   g_tap[2], g_read[2], g_swMax;

// the board: taps 41 k x 100 nF, switch 4 ohm
struct Case { const char *n; double out; bool leads; double leadOhm; double (*drop)(uint32_t ms); uint32_t deadAt; double bufErr; bool k1; bool trips; };
static const Case *g_c;
static bool     g_swDead, g_start;   // the photo-MOS never closes; a start: VSET 0, relay open
static double   g_posts, g_pump;
static double outTrue() { if (g_start) return !g_cos ? 0 : g_c->deadAt == 0 ? 4.8 : .07;
    return g_ms >= g_c->deadAt && g_cos ? 15.5 : g_cos ? g_c->out + g_c->bufErr : 0; }
static double outBuf()  { if (g_start) return g_c->deadAt == 0 || !g_cos ? 0 : .07;
    return g_ms >= g_c->deadAt ? 0 : g_cos ? g_c->out : 0; }
static double sensePlus() {
    const double o = outTrue();
    const bool sw = SelfTest::calOn() && !g_swDead;
    if (g_start) return !g_c->leads ? (sw ? o : outBuf()) : sw ? (g_posts + o) / 2 : g_posts;
    if (!g_c->leads) return sw ? o : outBuf();
    const double dut = o - g_c->drop(g_ms);
    if (!sw) return dut;
    const double i = (o - dut) / (4 + g_c->leadOhm); if (i > g_swMax) g_swMax = i;
    return dut + i * g_c->leadOhm;
}
static void tick() {
    g_ms++; { const double o = outTrue(), want = o + 10.8 - o * .153; g_pump = want > g_pump ? want : g_pump + (want - g_pump) / 400; }
    const double k = 1 - exp(-1 / 4.1);
    g_tap[0] += (sensePlus() - g_tap[0]) * k; g_tap[1] += (outBuf() - g_tap[1]) * k;
    if (SelfTest::calOn()) g_closedMs++;
    if (g_scan && g_ms == g_scanAt) g_read[0] = g_tap[0];
    if (g_scan && g_ms == g_scanAt + 2) g_read[1] = g_tap[1];
    if (g_scan && g_ms == g_scanAt + 4) { g_scan = false; g_fn(true, g_ctx); }
}
uint32_t millis() { return g_ms; }
uint32_t micros() { return g_ms * 1000; }
int digitalRead(uint32_t) { return SelfTest::calOn(); }
ExtiStub g_exti;
namespace Fault { void raise(uint8_t, uint16_t, Sev) { g_faults++; } }
Fault::Sev faultRuntimeSeverity(uint8_t) { return Fault::Error; }
namespace Debug { void print(const char *) {} void printf(const char *, ...) {} char *fixed(char *b, size_t, int32_t, uint8_t) { b[0] = 0; return b; } }
namespace Ads1115 {
bool up() { return true; }
bool scan(uint8_t m, ScanFn f, void *c) { if (g_scan) return false; g_scan = true; g_scanAt = g_ms + 10; g_mask = m; g_fn = f; g_ctx = c; return true; }
int32_t uv(uint8_t ch) { return (int32_t)lround(g_read[ch] * 125000); }
}
bool PumpMon::mv(uint32_t &mv, bool &sat, uint32_t) { mv = (uint32_t)lround(g_pump * 1000); sat = g_pump > 27.5; return true; }
uint32_t PumpMon::outThen() { return (uint32_t)lround(outBuf() * 1000); }
bool Relay::k1Closed() { return g_k1; }
bool Ovp::outMv(uint32_t &mv, uint32_t) { mv = (uint32_t)lround(outBuf() * 1000); return true; }
bool Ovp::ready() { return true; }
void Ovp::openK1() { g_k1 = false; }
bool SourceEnable::cosOn() { return g_cos; }
const char *SourceEnable::cos(bool on) { g_cos = on; return nullptr; }
const char *SourceEnable::cosApply() { g_cos = true; return nullptr; }
void Setpoints::vsetNow0() {}
OutputSeq::St OutputSeq::state() { return OutputSeq::St::On; }

static double d0(uint32_t) { return 0; }
static double d15(uint32_t) { return .015; }
static double d300(uint32_t) { return .3; }
static double d950(uint32_t) { return .95; }
static double d1200(uint32_t) { return 1.2; }
static double pulse(uint32_t t) { return t % 577 < 60 ? .4 : .002; }
static double steps(uint32_t t) { return (t / 1370) % 2 ? .5 : 0; }
static double noise(uint32_t) { static double v; if (rand() % 90 == 0) v = rand() % 2 ? .6 * rand() / RAND_MAX : 0; return v; }

int main()
{
    const uint32_t never = UINT32_MAX;
    const Case cs[] = {
        {"no leads", 5, false, 0, d0, never, 0, true, false},
        {"leads, no drop", 5, true, .1, d0, never, 0, true, false},
        {"leads, 15 mV", 5, true, .1, d15, never, 0, true, false},
        {"leads, 0.3 V", 5, true, .1, d300, never, 0, true, false},
        {"leads, 0.3 V, thin leads 2 ohm", 3.3, true, 2, d300, never, 0, true, false},
        {"leads, 0.95 V", 12, true, .1, d950, never, 0, true, false},
        {"leads, load pulses 0.4 V", 5, true, .1, pulse, never, 0, true, false},
        {"leads, load steps 0.5 V", 5, true, .1, steps, never, 0, true, false},
        {"leads, load at random to 0.6 V", 5, true, .1, noise, never, 0, true, false},
        {"leads, 1.2 V: over the largest drop", 5, true, .1, d1200, never, 0, true, true},
        {"dead buffer, no leads", 5, false, 0, d0, 25000, 0, true, true},
        {"dead buffer, leads, no drop", 5, true, .1, d0, 25000, 0, true, true},
        {"dead buffer, leads, 0.95 V", 5, true, .1, d950, 25000, 0, true, true},
        {"dead buffer, leads, load at random", 5, true, .1, noise, 25000, 0, true, true},
        {"buffer reads 60 mV low, no leads", 5, false, 0, d0, never, .06, true, true},
        {"buffer reads 60 mV high, no leads", 5, false, 0, d0, never, -.06, true, true},
    };
    int bad = 0;
    for (const bool dead : {false, true}) for (const Case &c : cs) {
        g_swDead = dead; g_pump = 0;
        if (dead && c.bufErr != 0) continue;   // 60 mV without leads: only a working switch shows it
        srand(1); g_c = &c; g_cos = true; g_k1 = c.k1; g_faults = 0; g_swMax = 0; g_closedMs = 0; g_scan = false;
        SelfTest::safe(); g_ms = 1000; g_tap[0] = sensePlus(); g_tap[1] = outBuf(); s_lastMs = g_ms; s_runs = 0;
        const uint32_t end = c.trips ? 60000u : 3600000u;
        uint32_t at = 0;
        while (g_ms < end && g_cos) { tick(); SelfTest::task(); if (!g_cos) at = g_ms; }
        const bool tripped = !g_cos;
        bool ok = tripped == c.trips;
        if (tripped && c.deadAt != never && at - c.deadAt > CFG_SELFTEST_PERIOD_MS + 300u) ok = false;
        bad += !ok;
        printf("%-4s %-40s %s at %.2f s, %u runs, switch %.0f mA at most\n", ok ? "ok" : "FAIL", c.n, tripped ? "OUTPUT OFF" : "stays on  ", (tripped ? at : g_ms) / 1e3, (unsigned)s_runs, g_swMax * 1e3);
    }
    /* starts: relay open, the device at any voltage on the leads, the pump's capacitor as an output of 15 V left it */
    for (const bool dead : {false, true}) for (const bool leads : {false, true}) for (const bool buf : {false, true})
        for (double posts : {0., .02, .05, .1, .2, .5, 1., 2., 3.3, 4.2, 12.}) for (double pump : {0., 23.5}) {
            if (!leads && posts > 0) continue;
            const Case c = {"start", 0, leads, .1, d0, buf ? 0 : never, 0, false, buf};
            g_c = &c; g_start = true; g_swDead = dead; g_posts = posts; g_pump = pump; g_cos = false; g_k1 = false; g_faults = 0; g_scan = false;
            SelfTest::safe(); g_ms += 1000; g_tap[0] = sensePlus(); g_tap[1] = 0; s_passed = false;
            const char *why = SelfTest::requestEnable();
            const uint32_t t0 = g_ms;
            while (g_ms - t0 < 4000 && (SelfTest::running() || g_ms == t0)) { tick(); SelfTest::task(); }
            const bool started = g_cos && SelfTest::passed() && g_faults == 0, right = buf ? !g_cos && g_faults == 1 : started;
            if (!right || why) { bad++; printf("FAIL start: switch %s, %s, device at %.2f V, buffer %s: %s, %u faults\n", dead ? "dead" : "good", leads ? "leads" : "no leads", posts, buf ? "dead" : "good", started ? "on" : "refused", g_faults); }
            else if (posts == .2 || (!leads && dead)) printf("ok   start: switch %s, %s, device at %.2f V, pump from %.1f V, buffer %s: %s after %u ms\n", dead ? "dead" : "good", leads ? "leads" : "no leads", posts, pump, buf ? "dead" : "good", started ? "on" : "refused", (unsigned)(g_ms - t0));
        }
    /* a start that takes 3 s (a small limit charges the capacitor), then the set voltage falls just as the next test comes: the pump's
     * capacitor is high for a moment, that is no dead buffer. A dead one is still found. */
    for (const bool dead : {false, true}) for (uint32_t open : {100u, 1500u, 3000u, 4500u}) for (uint32_t fall = 9000; fall < 10400; fall += 50) {
        Case c = {"slow start", 15, false, 0, d0, never, 0, false, false};
        g_c = &c; g_start = false; g_swDead = false; g_pump = 0; g_cos = false; g_k1 = false; g_faults = 0; g_scan = false;
        SelfTest::safe(); s_passed = false; g_ms += 1000; g_tap[0] = g_tap[1] = 0;
        const char *why = SelfTest::requestEnable();
        const uint32_t t0 = g_ms;
        while (g_ms - t0 < open) { tick(); SelfTest::task(); }
        g_k1 = true;
        const uint32_t t1 = g_ms;
        while (g_ms - t1 < fall) { tick(); SelfTest::task(); }
        c.out = 1; if (dead) c.deadAt = g_ms;
        while (g_ms - t1 < 40000 && g_cos) { tick(); SelfTest::task(); }
        if (why || g_cos == dead) { bad++; printf("FAIL slow start: relay open %u ms, %s %u ms later: %s\n", open, dead ? "buffer dead" : "15 to 1 V", fall, why ? why : g_cos ? "stays on" : "OUTPUT OFF"); }
    }
    puts(bad ? "SELFTEST FAIL" : "SELFTEST PASS");
    return bad != 0;
}
