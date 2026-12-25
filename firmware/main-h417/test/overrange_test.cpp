/*
 * overrange_test.cpp - a fixed range over its end: the amplifier read, on a model of the three amplifiers with their
 * measured noise (LOW 0.4 uA, MID 33 uA, HIGH 2.5 mA rms a sample).
 */
#include <math.h>
#include <stdio.h>

#include <random>

#include "../src/board/OverRange.h"

static int g_bad;
static void check(bool ok, const char *what)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    g_bad += !ok;
}

static std::mt19937 g_r(7);
/* code of range r at i uA: 4000, 40 and 0.4 uV per uA on 50.08 mV */
static double uvPerUa(int r) { return r == 0 ? 4000.0 : r == 1 ? 40.0 : 0.4; }
static uint16_t code(int r, double ua, bool noise = true)
{
    static const double kRms[3] = {0.4, 33.0, 2500.0};
    std::normal_distribution<double> n(0.0, noise ? kRms[r] : 0.0);
    double c = (50080.0 + (ua + (noise ? n(g_r) : 0.0)) * uvPerUa(r)) * 65536.0 / 2.5e6;
    return (uint16_t)(c < 1.0 ? 1.0 : c > 65535.0 ? 65535.0 : c);
}

struct Run {
    OverRange      o;
    OverRange::Lim to[2] = {{code(1, 360, false), code(1, -8, false)}, {code(2, 36000, false), code(2, -800, false)}};
    int            changes = 0;
    void pairs(double ua, int n)
    {
        for (int k = 0; k < n; k++) {
            changes += o.step(code(o.read, ua), code(o.read, ua), to) ? 1 : 0;
        }
    }
};

int main()
{
    Run r;
    r.o.start(0);
    r.pairs(300, 40000);
    check(r.o.read == 0 && r.changes == 0, "LOW fixed, 0.3 mA: LOW is read, no change in 0.1 s");
    r.pairs(1000, 2);
    check(r.o.read == 1, "1 mA: MID is read after two pairs");
    r.pairs(1000, 40000);
    check(r.o.read == 1 && r.changes == 1, "1 mA: stays there");
    r.pairs(1e6, 4);
    check(r.o.read == 2, "1 A: HIGH is read");
    r.pairs(1e6, 40000);
    check(r.o.read == 2 && r.changes == 2, "1 A: stays there");
    r.pairs(100, 260);
    check(r.o.read == 0 && r.changes == 4, "0.1 mA again: back in LOW within 0.7 ms");
    r.pairs(100, 40000);
    check(r.o.read == 0 && r.changes == 4, "0.1 mA: stays there");

    r.o.start(1); r.changes = 0;
    r.pairs(30000, 40000);
    check(r.o.read == 1 && r.changes == 0, "MID fixed, 30 mA: MID is read");
    r.pairs(1e5, 4);
    check(r.o.read == 2, "100 mA: HIGH is read");
    r.pairs(5000, 200);
    check(r.o.read == 1, "5 mA again: back in MID");
    r.pairs(0, 40000);
    check(r.o.read == 1, "0 mA: MID, never under the fixed range");

    r.o.start(0); r.changes = 0;
    r.pairs(-300, 8);
    check(r.o.read == 1, "current back into the unit, 0.3 mA: MID is read");
    r.pairs(-20000, 40);
    check(r.o.read == 2, "20 mA back: HIGH is read");
    r.pairs(-20000, 40000);
    check(r.o.read == 2, "20 mA back: stays there");
    r.pairs(5, 300);
    check(r.o.read == 0, "over: LOW again");

    /* the current at LOW's lower end: LOW cannot read it, MID says it fits. Few changes, and LOW again once it can */
    r.o.start(0); r.pairs(1000, 4); r.to[0].floor = code(1, -40, false); r.changes = 0;
    r.pairs(-11, 400000);
    printf("      at LOW's lower end: %d changes in 1 s\n", r.changes);
    check(r.changes <= 14, "at LOW's lower end: 14 changes at most in 1 s");
    r.pairs(5, 210000);
    check(r.o.read == 0, "over: LOW within 0.5 s");
    r.pairs(5, 40000); r.changes = 0; r.pairs(1000, 100); r.pairs(5, 260);
    check(r.o.read == 0 && r.changes == 2, "a pulse after a quiet time: back in LOW within 0.7 ms as before");
    r.to[0].floor = code(1, -8, false);
    /* MID's own zero 11 uA off, true current 0: LOW is tried after 0.5 s and stays */
    r.o.start(0); r.pairs(1000, 4); r.to[0].floor = code(1, 11, false); r.changes = 0;
    for (int k = 0; k < 400000 && r.o.read != 0; k++) r.pairs(0, 1);
    r.pairs(0, 40000);
    check(r.o.read == 0 && r.changes == 1, "MID's zero 11 uA off: back in LOW all the same");
    r.to[0].floor = code(1, -8, false);

    r.o.start(0); r.changes = 0;
    for (double ua : {380.0, 450.0, 550.0, 600.0}) {   /* near the end of LOW: no going back and forth */
        r.pairs(ua, 80000);
    }
    check(r.changes <= 1, "0.38 to 0.6 mA: one change at most in 0.8 s");
    r.o.start(1); r.changes = 0;
    for (double ua : {38000.0, 45000.0, 55000.0, 60000.0}) {
        r.pairs(ua, 80000);
    }
    check(r.changes <= 1, "38 to 60 mA in MID: one change at most in 0.8 s");
    OverRange o;
    o.start(0);
    check(!o.step(65535, 0, r.to) && !o.step(65535, 40000, r.to) && o.read == 0, "one sample alone changes nothing");
    check(overLeaveMs(249) == 0 && overLeaveMs(250) == 1000 && overLeaveMs(999) == 1000 && overLeaveMs(1000) == 300, "a fixed range is left at 0.25 A after 1 s, at 1 A after 0.3 s");
    printf("%d failed\n", g_bad);
    return g_bad != 0;
}
