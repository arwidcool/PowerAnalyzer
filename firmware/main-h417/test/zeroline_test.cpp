// ZeroLine: integer line fit against the same fit in double, and against a known line with one stop far off
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "board/ZeroLine.h"
static int s_bad;
#define CHECK(c, ...) do { if (!(c)) { s_bad++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static double rnd() { return rand() / (double)RAND_MAX; }
int main()
{
    double worst = 0, off = 0, out = 0;
    for (int t = 0; t < 20000; t++) {
        ZeroLine::Stops s = {};
        const double A = 600 * (rnd() - .5), B = 40 * (rnd() - .5);
        const int n = CFG_ZSWEEP_MIN_N + rand() % 11;
        for (int i = 0; i < n; i++) {
            const uint32_t mv = i == 0 ? 500u : i == 1 ? 13000u : (uint32_t)(15000 * rnd());
            ZeroLine::add(s, mv, (int32_t)lround(A + B * (mv / 1000. - 7) + 20 * (rnd() - .5) + (t % 3 == 0 && i == 2 ? 400 : 0)));
        }
        ZeroLine::Line l = {1, 2};
        CHECK(ZeroLine::fit(s, l), "no fit");
        double a = 0, b = 0;
        for (int k = 0; k < (int)CFG_ZSWEEP_PASSES; k++) {
            double s0 = 0.01, s1 = 0, s2 = 225. / 400, t0 = 0, t1 = 0;
            for (int i = 0; i < s.n; i++) {
                const double u = s.mv[i] / 1000. - 7, e = fabs(s.na[i] - a - b * u), w = k == 0 || e <= 25 ? 1 : 25 / e;
                s0 += w; s1 += w * u; s2 += w * u * u; t0 += w * s.na[i]; t1 += w * u * s.na[i];
            }
            const double d = s0 * s2 - s1 * s1;
            a = (t0 * s2 - t1 * s1) / d; b = (s0 * t1 - s1 * t0) / d;
        }
        for (uint32_t mv = 0; mv <= 15000; mv += 2500) {
            const double e = fabs(ZeroLine::at(l, mv) - a - b * (mv / 1000. - 7));
            if (t % 3) worst = e > worst ? e : worst; else out = e > out ? e : out;   /* out: one stop 400 nA off */
        }
        if (t % 3 && n >= 8) { const double e = fabs(ZeroLine::at(l, 7000) - A); off = e > off ? e : off; }
    }
    CHECK(worst < 2, "integers against double %.2f nA", worst);
    CHECK(out < 8, "integers against double with a far-off stop %.2f nA", out);
    CHECK(off < 12, "against the true line %.1f nA", off);
    ZeroLine::Stops s = {}; ZeroLine::Line l = {7, 8};
    for (int i = 0; i < 6; i++) ZeroLine::add(s, 1000u + 500u * i, 50);
    CHECK(!ZeroLine::fit(s, l) && l.a == 7 && l.b == 8, "short span must leave the line");
    s.n = 0; for (int i = 0; i < 20; i++) ZeroLine::add(s, 1000u * (i % 15), i & 1 ? 2000000 : -2000000);
    CHECK(s.n == CFG_ZSWEEP_N && ZeroLine::fit(s, l), "clip and full list");
    static const int32_t kOffs[4] = {-19000, -3400, 3400, 19000};
    for (int32_t offs : kOffs) {   /* a first auto-zero that far off: the line takes all of it */
        s.n = 0; for (int i = 0; i < 9; i++) ZeroLine::add(s, 1000u + 3000u * (uint32_t)(i < 5 ? i : 8 - i), offs);
        CHECK(ZeroLine::fit(s, l) && abs(ZeroLine::at(l, 1000) - offs) <= 30 && abs(ZeroLine::at(l, 13000) - offs) <= 30, "%d nA off, line %d and %d", (int)offs, (int)ZeroLine::at(l, 1000), (int)ZeroLine::at(l, 13000));
    }
    /* the quick line: 4 stops, against the same fit in double with the tighter slope */
    double qw = 0, qs = 0;   /* qs: stops scattered past CFG_ZSWEEP_HUBER_NA, where rounding decides which counts less */
    for (int t = 0; t < 20000; t++) {
        ZeroLine::Stops q = {}; const double A = 400 * (rnd() - .5), B = 16 * (rnd() - .5); static const uint32_t kQ[4] = {1000, 4000, 7000, 10000};
        for (uint32_t mv : kQ) ZeroLine::add(q, mv, (int32_t)lround(A + B * (mv / 1000. - 7) + (t & 1 ? 60 : 20) * (rnd() - .5)));
        ZeroLine::Line z = {5, 6}; CHECK(!ZeroLine::fit(q, z) && z.a == 5 && ZeroLine::fit(q, z, true), "4 stops only as a quick line");
        double a = 0, b = 0;
        for (int k = 0; k < (int)CFG_ZSWEEP_PASSES; k++) {
            double s0 = 0.01, s1 = 0, s2 = 225. / (CFG_ZSWEEP_QUICK_NA_V * CFG_ZSWEEP_QUICK_NA_V), t0 = 0, t1 = 0;
            for (int i = 0; i < q.n; i++) { const double u = q.mv[i] / 1000. - 7, e = fabs(q.na[i] - a - b * u), w = k == 0 || e <= 25 ? 1 : 25 / e; s0 += w; s1 += w * u; s2 += w * u * u; t0 += w * q.na[i]; t1 += w * u * q.na[i]; }
            const double d = s0 * s2 - s1 * s1; a = (t0 * s2 - t1 * s1) / d; b = (s0 * t1 - s1 * t0) / d;
        }
        for (uint32_t mv = 0; mv <= 15000; mv += 5000) { const double e = fabs(ZeroLine::at(z, mv) - a - b * (mv / 1000. - 7)); double &x = t & 1 ? qs : qw; x = e > x ? e : x; }
        q.n = 3; CHECK(!ZeroLine::fit(q, z, true), "3 stops are too few");
    }
    CHECK(qw < 1, "quick line, integers against double %.2f nA", qw);
    CHECK(qs < 4, "quick line, scattered stops, integers against double %.2f nA", qs);
    ZeroLine::Line m = {0, 0};
    const int32_t la[4] = {20000, 21000, 19000, -4000}, lb[4] = {300, -500, 700, 100};
    for (int i = 0; i < 4; i++) m = ZeroLine::mean(m, ZeroLine::Line{la[i], lb[i]}, i + 1);
    CHECK(abs(m.a - 14000) <= 4 && abs(m.b - 150) <= 4, "mean of 4 lines %ld %ld", (long)m.a, (long)m.b);
    printf("zeroline: integers against double worst %.2f nA (with a far-off stop %.2f), true line worst %.1f nA, %s\n", worst, out, off, s_bad ? "FAIL" : "PASS");
    return s_bad != 0;
}
