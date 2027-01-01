/*
 * calunit_serve.cpp - the guided calibration of the firmware as a program of its own, for the app's tests: the real net/Scpi.cpp, net/ScpiCal.cpp,
 * board/CalGuide.cpp, Cal.cpp, CurCal.cpp and OutputSeq.cpp on the model of calunit.h. One line in, one line out:
 *   scpi <line>        the answer, or "! <error>"
 *   ms <n>             time goes on, ".". Nothing moves without it
 *   wires off | ohm <R> | amps <A> | short        what is on the posts beside the meter
 *   meter <R>          what its V sockets draw, 0: not on the posts, or the dial on amps
 *   true               volts at the posts and amps of the load, without error
 *   worth              most volts OUT+ reads wrong from 0.3 to 15 V, mV
 * Linked with /FORCE:UNRESOLVED: the rest of the instrument is not there. Argument "new": never calibrated.
 */
#define CALUNIT_SERVE 1   /* the real system/Fmt.cpp */
#include "calunit.h"
#include "../src/net/Scpi.h"
#include "../src/net/CardOps.h"
#include "../src/net/ScpiDig.h"

namespace ScpiDig { bool unit(Scpi::Session &, const char *, bool, char *) { return false; } void end(Scpi::Session &) {} void pins(Scpi::Session &, bool, bool, char *) {} bool waited(Scpi::Session &) { return true; } }
namespace CardOps { void end(const void *) {} }
namespace Hal { void uid(uint32_t out[3]) { out[0] = 0x5E6F7788u; out[1] = 0x1A2B3C4Du; out[2] = 0u; } }
namespace ScpiDev {
const char *calGuideSave() { return CalGuide::save(20270101u); }
uint32_t volt() { return OutputSeq::mv() * 1000u; }
uint32_t curr() { return OutputSeq::ua(); }
uint32_t ovp() { return g_ovp * 1000u; }
const char *setVolt(uint32_t uv) { return CurCal::busy() ? "calibrating" : OutputSeq::setMv(uv / 1000u); }
const char *setCurr(uint32_t ua) { return CurCal::busy() ? "calibrating" : OutputSeq::setUa(ua); }
const char *setOvp(uint32_t uv) { g_ovp = uv / 1000u; return nullptr; }
Out  out() { return OutputSeq::state() == OutputSeq::St::Off ? Out::Off : OutputSeq::state() == OutputSeq::St::On ? Out::On : Out::Starting; }
bool settled() { return true; }
uint8_t fault(uint8_t, const char *&) { return 0u; }
uint16_t questionable() { return 0u; }
void limits(uint32_t &n, uint64_t &us) { n = 0u; us = 0u; }
const char *output(bool on) { if (!on && CurCal::busy()) { CurCal::stop(); } else if (!on) { OutputSeq::off(); } return nullptr; }
void curCalNow(CurCalNow &c) { c = {}; c.upS = 5000u; }
bool measStart(uint32_t) { return false; }
bool acqOn() { return true; }
bool sense() { return g_sense; }
uint32_t get(Par p) { return p == Par::MaxVolt ? OutputSeq::maxMv() * 1000u : p == Par::MaxCurr ? OutputSeq::maxUa() : 0u; }
}

int main(int argc, char **argv)
{
    (void)Cal::begin();
    wait(1500u);
    g_u = Unit{};
    if (argc > 1 && !strcmp(argv[1], "new")) {
        g_u.dac = {0.008, 12e-3, 6e-3, 0.3}; g_u.slow = {-0.006, 5e-3, 2e-3, 1.1}; g_u.fast = {0.009, -11e-3, 4e-3, 2.0};
        g_u.sense = 0.001; g_u.cur[0] = 0.008; g_u.cur[1] = -0.007; g_u.cur[2] = 0.012; g_u.iset = 0.03;
        setDefaults();
        for (uint16_t k = 0u; k < s_d.zlN; k++) for (uint8_t r = 0u; r < 3u; r++) s_d.zl[r][k] = (int16_t)lround(rangeRaw(r, 0.0, s_d.zlV[k] * 1e-3) * 1e9 / zlUnit(r));
    } else {
        g_u.dac = {0.003, 4e-3, 6e-3, 0.3}; g_u.slow = {0.002, 1e-3, 3e-3, 1.1}; g_u.fast = {-0.004, -3e-3, 4e-3, 2.0};
        g_u.cur[0] = 0.004; g_u.cur[1] = -0.003; g_u.cur[2] = 0.006;
        benchTables();
        g_u.dac.gain += 200e-6; g_u.slow.gain += 120e-6; g_u.slow.off += 0.3e-3; g_u.fast.gain -= 300e-6;
        g_u.cur[0] += 0.0008; g_u.cur[1] -= 0.0006; g_u.cur[2] += 0.001;
    }
    derive();
    toRom();
    (void)OutputSeq::setMv(3600u);
    (void)OutputSeq::setUa(600000u);
    static Scpi::Session s;
    Scpi::reset(s);
    static char l[2000];
    while (fgets(l, sizeof(l), stdin)) {
        l[strcspn(l, "\r\n")] = '\0';
        if (!strncmp(l, "scpi ", 5)) {
            s.outN = 0u; s.ready = false;
            const uint32_t n = (uint32_t)strlen(l + 5);
            (void)Scpi::feed(s, (const uint8_t *)l + 5, n, true);
            for (int k = 0; k < 50 && Scpi::busy(s) && !s.ready; k++) Scpi::task(s);
            if (s.errN != 0u) printf("! %d,\"%s\"\n", s.err[0].code, s.err[0].why ? s.err[0].why : "");
            else printf("%.*s\n", (int)(s.outN != 0u && s.out[s.outN - 1u] == '\n' ? s.outN - 1u : s.outN), s.out);
            s.errN = 0u;
            Scpi::taken(s);
            Scpi::clear(s);
        } else if (!strncmp(l, "ms ", 3)) {
            wait((uint32_t)atoi(l + 3)); puts(".");
        } else if (!strncmp(l, "wires ", 6)) {
            g_w.shorted = false; g_w.rLoad = 0.0; g_w.cc = -1.0; g_w.burden = 0.0;
            if (!strncmp(l + 6, "ohm ", 4)) { g_w.rLoad = atof(l + 10); g_w.burden = g_w.rLoad > 1000.0 ? 100.0 : g_w.rLoad > 50.0 ? 2.0 : 0.05; }
            if (!strncmp(l + 6, "amps ", 5)) g_w.cc = atof(l + 11);
            g_w.shorted = !strcmp(l + 6, "short");
            puts(".");
        } else if (!strncmp(l, "meter ", 6)) {
            g_w.rIn = atof(l + 6); puts(".");
        } else if (!strcmp(l, "true")) {
            printf("%.9f %.12f\n", g_v, g_iLoad);
        } else if (!strcmp(l, "worth")) {
            printf("%.4f\n", worst(eSlow, 0.3) * 1e3);
        } else {
            puts("?");
        }
        fflush(stdout);
    }
    return 0;
}
