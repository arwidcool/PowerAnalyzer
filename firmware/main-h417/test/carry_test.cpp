// carry_test.cpp - host test: board/ChannelCarry.h takes off what the ADC input keeps of the channel before, sample by
// sample. A model of the input adds the carry in double; the correction must give the true codes back within 1 code.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "board/ChannelCarry.h"
#include "board/SlotOrder.h"

static int g_bad;
static void check(const char *n, bool ok, double v) { printf("  %-46s %10.3f %s\n", n, v, ok ? "ok" : "FAIL"); g_bad += ok ? 0 : 1; }
/* the table read in double: straight lines between its points */
static double tab(double v, double i)
{
    const int    n = (int)ChannelCarry::kRows, m = (int)ChannelCarry::kCols;
    const double x = std::fmin(i / 4096, m - 1 - 1e-6), y = v < 49152 ? v / 8192 : 6 + (v - 49152) / 1024;
    const int    j = (int)x, k = std::min((int)y, n - 2);
    const auto  &t = ChannelCarry::kVolt;
    const double a = t[k][j] + (t[k][j + 1] - t[k][j]) * (x - j), b = t[k + 1][j] + (t[k + 1][j + 1] - t[k + 1][j]) * (x - j);
    return (a + (b - a) * (y - k)) / 8;
}
static double rawOf(double v, double i)   /* the code the ADC gives for a true v after i (i < 0: after a pause) */
{
    double r = v;
    for (int k = 0; k < 40; k++) { r = v - tab(r, i < 0 ? r : i); }
    return r;
}
static bool isI(size_t k) { return k % 2u == 0u || (SlotOrder::kVolt >> k / 2u % SlotOrder::kPairs & 1u) == 0u; }

int main()
{
    srand(7);
    const double q1 = CFG_ACQ_CARRY_1 / 65536.0, q2 = CFG_ACQ_CARRY_2 / 65536.0;
    double worst = 0, worstRaw = 0, worstTop = 0;
    for (int run = 0; run < 2000; run++) {
        const double I = 1300 + (run % 4 ? rand() * 2 % 60000 : 63650 + rand() % 60), V = 300 + rand() * 2 % 61000;   /* slowly moving levels, noise on each sample */
        std::vector<double> t(500), r(500);
        double pi = -1, pv = 0;
        int    a  = 0;
        for (size_t k = 0; k < t.size(); k++) {
            t[k] = (isI(k) ? I : V) + rand() % 41 - 20;
            if (!isI(k)) {
                r[k] = rawOf(t[k], pi);
                pv = t[k]; pi = -1; a = 1;
            } else {
                r[k] = a == 1 ? (t[k] + q1 * pv) / (1 + q1) : a == 2 ? (t[k] - q2 * pv) / (1 - q2) : t[k];
                a = a == 1 ? 2 : 0; pi = t[k];
            }
        }
        ChannelCarry::State s;
        for (size_t k = 0; k < t.size(); k++) {
            const double raw = std::fmin(65535, std::fmax(0, std::floor(r[k] + 0.5)));
            const uint16_t c = ChannelCarry::next(s, (uint16_t)raw, isI(k));
            if (raw < CFG_ACQ_SAT_CODE && raw > 0 && isI(k) && t[k] >= CFG_ACQ_SAT_CODE) {
                /* read under full scale, truly over it: kept one code under the mark, a sample never becomes "full scale" here */
                worstTop = std::fmax(worstTop, c == CFG_ACQ_SAT_CODE - 1 ? t[k] - raw : 1e9);
            } else if (raw < CFG_ACQ_SAT_CODE && raw > 0) {
                worst    = std::fmax(worst, std::fabs(c - t[k]));
                worstRaw = std::fmax(worstRaw, std::fabs(raw - t[k]));
            }
        }
    }
    check("worst error uncorrected, codes (must be large)", worstRaw > 100, worstRaw);
    check("worst error corrected, codes", worst <= 1.5, worst);

    check("at the top: one under full scale, never worse", worstTop > 0 && worstTop <= worstRaw, worstTop);

    double way = 0;   /* the lookup itself, every corner of the codes */
    for (int v = 0; v < 65536; v += 37) {
        for (int i = 0; i < 65536; i += 911) { way = std::fmax(way, std::fabs(ChannelCarry::volt(v, i) - tab(v, i))); }
    }
    way = std::fmax(way, std::fabs(ChannelCarry::volt(65535, 65535) - tab(65535, 65535)));
    check("table lookup against double, codes", way <= 0.51, way);

    ChannelCarry::State s;   /* full scale stays: the range trip and the short guard look for it */
    bool same = true;
    for (uint32_t k = 0; k < 100; k++) {
        const uint16_t in = isI(k) ? (k & 1u ? 65535u : (uint16_t)CFG_ACQ_SAT_CODE) : 30000u;
        const uint16_t c  = ChannelCarry::next(s, in, isI(k));
        same = same && (!isI(k) || c == in);
    }
    check("full scale stays", same, 0);
    s = ChannelCarry::State();
    ChannelCarry::next(s, 50000u, false);
    ChannelCarry::settled(s);
    check("nothing taken off after a pause", ChannelCarry::next(s, 1300u, true) == 1300u, 0);
    s = ChannelCarry::State();   /* one step in the current stays one sample: nothing smeared */
    bool sharp = true;
    for (uint32_t k = 0; k < 60; k++) {
        const uint16_t in = k < 33u ? 2000u : 40000u;   /* past the first two after a voltage */
        const uint16_t c  = ChannelCarry::next(s, in, true);
        sharp = sharp && c == in;
    }
    check("a step stays between two samples", sharp, 0);
    printf("carry_test %s\n", g_bad ? "FAIL" : "PASS");
    return g_bad ? 1 : 0;
}
