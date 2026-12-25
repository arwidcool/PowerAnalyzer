/* driftfit_test.cpp - host test of board/DriftFit.h: corrections measured on the unit 12-23, and a cold start. */
#include <initializer_list>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "board/DriftFit.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main()
{
    static const int kMv[] = {3300, 5000, 8000, 11000, 12000, 13000, 15000, 13000, 12000, 11000, 8000, 5000, 3300, 4000, 6000, 7000, 9000, 10000, 14000, 3300, 5000, 8000, 12000, 15000};
    static const int kUv[] = {714, 714, 714, 476, 476, 1190, 238, 952, 238, 238, 238, 238, 238, 714, 714, 714, 476, 476, 0, 476, 476, 476, 238, 238};
    DriftFit f;
    double   worst = 0, sum = 0, oldW = 0, ppm = 0;
    for (int k = 0; k < 24; k++) {
        const double e = abs(kUv[k] - f.uv(kMv[k])), o = fabs(kUv[k] - ppm * kMv[k] / 1000.);
        printf("  %5d mV: off %4.0f uV, as ppm alone %4.0f\n", kMv[k], e, o);
        if (k) { worst = fmax(worst, e); sum += e; oldW = fmax(oldW, o); }
        ppm = kUv[k] * 1000. / kMv[k];
        f.learn((uint32_t)kMv[k], kUv[k]);
    }
    printf("  measured list: mean %.0f, worst %.0f uV (ppm alone: worst %.0f)\n", sum / 23, worst, oldW);
    CHECK(worst < 900. && sum / 23 < 300., "measured list");
    srand(1);
    worst = 0;
    for (int run = 0; run < 2000; run++) {   /* -200 ppm at a cold start going away over 40 voltages, offset, noise 0.12 mV */
        DriftFit g; const double a = rand() % 1000 - 500.;
        for (int k = 0; k < 60; k++) {
            const uint32_t mv = 500u + (uint32_t)(rand() % 14700);
            const double need = a - 200. * exp(-k / 13.) * mv / 1000. + (rand() % 400 - 200) * .6;
            if (k >= 8) worst = fmax(worst, fabs(need - g.uv(mv)));
            g.learn(mv, (int32_t)need);
        }
        CHECK(abs(g.ppm()) < 80, "slope %d", (int)g.ppm());
    }
    printf("  warm-up: worst %.0f uV from the 9th voltage on\n", worst);
    CHECK(worst < 1200., "warm-up");
    DriftFit h;
    for (int k = 0; k < 1000; k++) h.learn(k & 1 ? 15200u : 500u, k & 2 ? 60000 : -60000);
    CHECK(abs(h.uv(15200)) < 12000, "wild input: %d", (int)h.uv(15200));
    {   /* the fast ADC, corrections of six runs of acc2.py 12-23 (19:30 to 22:39): what it takes for the next voltage */
        static const int kVisit[][2] = {
        {2200, -87}, {5000, -262}, {7400, -150}, {9900, 369}, {12400, 195}, {13400, 346}, {14100, -127}, {14500, -40}, {15000, 32}, {13800, 402}, {9200, 571}, {5000, 67}, {3300, 718},
        {2200, -123}, {5000, -372}, {7400, -157}, {9900, 122}, {12400, -483}, {13400, -274}, {14100, -801}, {14500, 152}, {15000, 94}, {13800, 134}, {9200, 17}, {5000, -233}, {3300, 646},
        {2200, -136}, {5000, -233}, {7400, 216}, {9900, 475}, {12400, 249}, {13400, 319}, {14100, 55}, {14500, 335}, {15000, 438}, {13800, 695}, {9200, 58}, {5000, -45}, {3300, 519},
        {2200, -169}, {5000, -177}, {7400, 75}, {9900, 483}, {12400, 178}, {13400, 562}, {14100, -285}, {14500, 255}, {15000, 138}, {13800, 906}, {9200, 635}, {5000, 115}, {3300, 570},
        {2200, 111}, {5000, -260}, {7400, 259}, {9900, 956}, {12400, 776}, {13400, 1424}, {14100, 580}, {14500, 692}, {15000, 444}, {13800, 1217}, {9200, 707}, {5000, 78}, {3300, 657},
        {2200, -172}, {5000, -133}, {7400, 40}, {9900, 511}, {12400, 318}, {13400, 26}, {14100, -247}, {14500, 456}, {15000, -64}, {13800, 919}, {9200, 591}, {5000, -237}, {3300, 860}};
        DriftFit q{CFG_FAST_DRIFT_P_OFF, CFG_FAST_DRIFT_R};
        double   sq = 0;
        int      n = 0;
        for (const auto &x : kVisit) {
            const double e = q.uv((uint32_t)x[0]) - x[1];
            if (n++ >= 13) { sq += e * e; }
            q.learn((uint32_t)x[0], x[1], true);
            CHECK(abs(q.uv((uint32_t)x[0]) - x[1]) <= 3, "%d mV is not what was asked", x[0]);
        }
        const double rms = sqrt(sq / (n - 13));
        printf("  six runs: %.0f uV rms before each lesson\n", rms);
        CHECK(rms < 420., "six runs");   /* 446 before 12-24 */
    }
    for (bool known : {false, true}) {   /* 13 h at one voltage, a lesson every 1.2 s with 0.1 mV of scatter: no overflow, no wandering */
        double sq = 0;
        int    off = 0, n = 0;
        srand(3);
        for (int at : kMv) {
            DriftFit q{CFG_FAST_DRIFT_P_OFF, CFG_FAST_DRIFT_R};
            for (int k = 0; k < 40; k++) { q.learn((uint32_t)kMv[k % 24], 300 + kMv[k % 24] / 50 + rand() % 200 - 100, known); }
            for (int k = 0; k < 40000; k++) {
                q.learn((uint32_t)at, 300 + at / 50 + rand() % 200 - 100, known);
                if (k % 1000 != 999) { continue; }
                DriftFit z = q;
                for (int mv : {15000, 1000, 8000}) { z.learn((uint32_t)mv, 300 + mv / 50, known); }
                for (int mv = 1000; mv <= 15000; mv += 500) {
                    const int d = abs(z.uv((uint32_t)mv) - 300 - mv / 50);
                    off = d > off ? d : off;
                    sq += (double)d * d;
                    n++;
                }
            }
        }
        printf("  13 h at one voltage, then others: rms %.0f, worst %d uV\n", sqrt(sq / n), off);
        CHECK(off < 400 && sqrt(sq / n) < 60., "hours at one voltage");
    }
    printf(fails ? "DRIFTFIT FAIL: %d\n" : "DRIFTFIT PASS\n", fails);
    return fails != 0;
}
