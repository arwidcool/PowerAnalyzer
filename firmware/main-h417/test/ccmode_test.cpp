/* ccmode_test.cpp - host test of CC mode while the set voltage moves by itself (battery, sequence): board/CcMark.h, CcTrim.h with
 * CcDamp.h. The output and the swinging load are ccdamp_test's model [V] 26.480.
 * Checks: never CC while the voltage loop has the output, no swing in CC whatever the setpoint does above it, no overshoot of the
 * limit into an overload, and the limit's correction with steps of a sequence. */
#include <initializer_list>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "board/CcDamp.h"
#include "board/CcMark.h"
#include "board/CcTrim.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static const double kPi = 3.14159265, kCode = 65536. * .159824 / 2.5, kC16 = 65536. * .153976 / 2.5 * 16.;
static uint32_t codeOf(double v) { const double c = v * kCode + .008501 / 2.5 * 65536.; return (uint32_t)(c < 0 ? 0 : c > 65535 ? 65535 : c); }
static void lineOf(CcMark &m) { m.line(codeOf(1.), 1000u, codeOf(15.), 15000u); }

enum Prof { kSquare, kSine, kRamp, kSteps, kBattery, kProfs };
static const char *const kName[] = {"square", "sine", "ramp", "random steps", "battery"};
/* where the mode wants the voltage at time t */
static double want(int p, double t, double T, double lo, double hi, double &hold, long k)
{
    const double x = fmod(t, T) / T;
    switch (p) {
    case kSquare: return x < .5 ? hi : lo;
    case kSine: return (lo + hi) / 2 + (hi - lo) / 2 * sin(2 * kPi * x);
    case kRamp: return x < .8 ? lo + (hi - lo) * x / .8 : lo;
    case kSteps: if (k % (long)(T * 1e6 / 5) == 0) hold = lo + (hi - lo) * rand() / RAND_MAX; return hold;
    default: return x < .3 ? hi : x < .6 ? hi - .4 * (hi - lo) : lo + (hi - lo) * x;   /* load on and off through the resistance */
    }
}
/* the ramp interrupt: 0.7 V/ms up, 21 (16) mV/ms down */
static void ramp(uint32_t &now, uint32_t to)
{
    if (to > now) now = to - now > 293u ? now + 293u : to;
    else { const uint32_t s = now < CFG_FALL_LOW_CODES ? CFG_FALL_LOW_STEP : CFG_FALL_SLOW_STEP; now = now - to > s ? now - s : to; }
}

/* the voltage loop has the output: longest false CC in ms. fixedMark: the mark of the highest voltage, never moved */
static double falseCc(int p, double T, double lo, double hi, double t1, double t2, double off, bool fixedMark)
{
    CcMark m; CcDamp d; lineOf(m); uint32_t w = codeOf(lo); m.reset(w);
    double a = lo, v = lo, hold = lo; uint32_t worst = 0; srand(1);
    for (long k = 0; k < 1000000; k += 5) {
        if (k % 100 == 0) ramp(w, codeOf(want(p, k * 1e-6, T, lo, hi, hold, k)));
        const double s = (w - .008501 / 2.5 * 65536.) / kCode;
        a += (s - a) * 5e-6 / t1; v += (a - v) * 5e-6 / t2;
        if (k % 25 == 0) {
            const double o = v + off + .006 * (rand() / (double)RAND_MAX - .5);
            const uint32_t below = m.step(w);
            (void)d.step((uint32_t)(fmax(0., o) * kC16), fixedMark ? (uint32_t)((hi - .05) * kC16) : below, CFG_CC_GAIN_MA_V, CFG_CC_STEEP_MA_V, 100);
            worst = d.ticks() > worst ? d.ticks() : worst;
        }
    }
    return worst * CFG_CC_TICK_US * 1e-3;
}

struct R { double swing, mean, cc; };
/* ccdamp_test's load that holds its voltage and swings, with the setpoint moving above it */
static R swing(int p, double T, double lim, double vload, double lo, double hi, unsigned gain)
{
    CcMark m; CcDamp d; lineOf(m); uint32_t w = codeOf(hi); m.reset(w);
    double v = vload + .02, il = lim, fb = 0., vs = v, s = 0., s2 = 0., integ = lim, hold = hi; int32_t term = 0; long n = 0, in = 0;
    const double dt = 1e-6, C = 47e-6, yn = .15, wl = 2 * kPi * 1300.;
    const int32_t cap = (int32_t)(fmin(lim * 1e3 * CFG_CC_CAP_PCT / 100., CFG_CC_CAP_MA) / .84);
    for (long k = 0; k < 800000; k++) {
        if (k % 100 == 0) ramp(w, codeOf(want(p, k * 1e-6, T, lo, hi, hold, k)));
        if (k % 25 == 0) term = d.step((uint32_t)(v * kC16), m.step(w), gain, gain != 0u ? CFG_CC_STEEP_MA_V : 0u, cap);
        vs += (v - vs) * dt / 2e-3;
        fb += (yn * (v - vs) - fb) * dt / 50e-6;
        double i = lim + fb + term * .84e-3; if (i < 0) i = 0; if (i > 3.8) i = 3.8;
        const double e = v - vload; integ += e * wl * wl * C * dt; il = integ + e * wl * C * .28; if (il < 0) { il = 0; if (integ < 0) integ = 0; }
        v += (i - il) / C * dt; if (v < 0) v = 0;
        if (k >= 400000) { s += i; s2 += i * i; n++; in += d.ticks() != 0u; }
    }
    const double a = s / n; return {sqrt(fmax(0., s2 / n - a * a)), a, (double)in / n};
}

/* a load over the limit while the setpoint moves: longest time over it by the guard's 15 mA (256 us mean), ms */
static double overload(int p, double T, double lim, double take, double ohm)
{
    CcMark m; CcDamp d; lineOf(m); uint32_t w = codeOf(12.); m.reset(w);
    double v = 11.94, mean = lim, slow = 0, worst = 0, ref = lim, hold = 12.; int32_t term = 0;
    const double dt = 1e-6, C = 47e-6; const int32_t cap = (int32_t)(fmin(lim * 1e3 * CFG_CC_CAP_PCT / 100., CFG_CC_CAP_MA) / .84);
    for (long k = 0; k < 200000; k++) {
        if (k % 100 == 0) ramp(w, codeOf(want(p, k * 1e-6, T, 8., 12., hold, k)));
        if (k % 25 == 0) term = d.step((uint32_t)(v * kC16), m.step(w), CFG_CC_GAIN_MA_V, CFG_CC_STEEP_MA_V, cap);
        ref += (lim + term * .84e-3 - ref) * dt / 50e-6;
        const double set = (w - .008501 / 2.5 * 65536.) / kCode, need = ohm > 0 ? v / ohm : take;
        double i = ref; if (v >= set) i = fmin(ref, fmax(0., need + (set - v) * 5.));   /* the voltage loop takes over */
        v += (i - need) / C * dt; if (v < 0) v = 0;
        mean += (i - mean) * dt / 256e-6; slow = mean > lim + .015 ? slow + dt : 0; worst = fmax(worst, slow * 1e3);
    }
    return worst;
}

/* A sequence of two limits, `ms` each, in CC all the time. The hardware gives `off` uA too little. Largest correction error, uA */
static double trims(double ms, uint32_t l1, uint32_t l2, int32_t off, bool counted, int32_t &end)
{
    CcTrim t; uint32_t step = 0, lim = l1; double worst = 0, i = l1 + off;
    for (uint32_t us = 0; us < 4000000u; us += 250u) {
        const uint32_t now = (uint32_t)(us / (ms * 1000.)) & 1u ? l2 : l1;
        if (now != lim) { lim = now; step += counted; }
        i += ((double)lim + off + t.ua() - i) * .25 / 2.;   /* 2 ms */
        if (t.sample(us, (uint32_t)i, lim, step, true)) worst = fmax(worst, fabs((double)t.ua() + off));
    }
    end = t.ua(); return worst;
}

int main()
{
    for (int p = 0; p < kProfs; p++) {
        double worst = 0, old = 0;
        for (double T : {.001, .004, .02, .1, .5}) for (double lo : {.5, 3., 9.}) for (double hi : {lo + .2, lo + 2., 14.8})
            for (auto tau : {0, 1, 2}) for (double off : {-.012, .012}) {
                static const double t1[] = {.0033, .0047, .0002}, t2[] = {.0052, .0002, .0002};
                worst = fmax(worst, falseCc(p, T, lo, hi, t1[tau], t2[tau], off, false));
                if (tau == 0 && off < 0) old = fmax(old, falseCc(p, T, lo, hi, t1[0], t2[0], off, true));
            }
        printf("  %s, voltage loop: false CC %.2f ms, with a mark that stands still %.0f ms\n", kName[p], worst, old);
        CHECK(worst == 0., "%s reads as CC", kName[p]);
        CHECK(old > 1., "the old mark shows nothing: the test is blind");
    }
    for (int p = 0; p < kProfs; p++) for (double T : {.01, .1}) for (double lim : {.1, .5, 2.}) {
        const R a = swing(p, T, lim, 5., 7., 12., 0u), b = swing(p, T, lim, 5., 7., 12., CFG_CC_GAIN_MA_V);
        printf("  %s %.0f ms, limit %.1f A: swing %.1f mA rms without, %.2f with, mean %.2f mA, in CC %.0f %%\n", kName[p], T * 1e3, lim,
               a.swing * 1e3, b.swing * 1e3, b.mean * 1e3, b.cc * 100);
        CHECK(a.swing > .02 * lim, "the model does not swing");
        CHECK(b.swing < .005 * lim + 1e-3 && fabs(b.mean - lim) < .5e-3 && b.cc == 1., "swings, moves the limit or falls out of CC");
    }
    double over = 0;
    for (int p = 0; p < kProfs; p++) for (double T : {.01, .1}) for (double lim : {.05, .1, .5, 1., 2.}) for (double x : {1.05, 1.5, 4.})
        over = fmax(over, fmax(overload(p, T, lim, lim * x, 0), overload(p, T, lim, 0, 8. / (lim * x))));
    printf("  overloads while the setpoint moves: over the limit %.1f ms at most (guard 5)\n", over);
    CHECK(over < 4., "the guard would trip");
    for (double ms : {5., 30., 60., 200., 500.}) for (int32_t off : {-10000, 0, 6000}) {
        int32_t e0, e1; const double a = trims(ms, 100000u, 104000u, off, false, e0), b = trims(ms, 100000u, 104000u, off, true, e1);
        printf("  limit 100 and 104 mA, %.0f ms each, hardware %+d uA: correction ends at %d (not counted %d), worst error %.0f (%.0f) uA\n",
               ms, (int)off, (int)e1, (int)e0, b, a);
        CHECK(ms < 150. ? e1 == 0 : abs(e1 + off) <= CFG_CC_TRIM_DEAD_UA, "correction wrong");
    }
    int32_t e; (void)trims(1e5, 100000u, 100000u, -10000, true, e);
    CHECK(abs(e - 10000) <= CFG_CC_TRIM_DEAD_UA, "fixed limit not corrected: %d", (int)e);
    {   /* a correction from before, larger than the new limit: the output gave nothing for good (12-23) */
        for (int32_t was : {-14000, 14000}) {
            CcTrim t; uint32_t us = 0u;
            for (; us < 3000000u; us += 100u) (void)t.sample(us, (uint32_t)(1000000 + was * -1 + t.ua()), 1000000u, 0u, true);
            const int32_t before = t.ua();
            for (; us < 6000000u; us += 100u) { const int32_t i = 20000 + t.ua() * 2; (void)t.sample(us, i < 0 ? 0u : (uint32_t)i, 20000u, 1u, true); }
            printf("  correction %d mA, then limit 20 mA on good hardware: ends at %d uA\n", (int)(before / 1000), (int)t.ua());
            CHECK(abs(before) == CFG_CC_TRIM_MAX_UA && abs(t.ua()) <= CFG_CC_TRIM_DEAD_UA, "a wrong correction stays");
        }
    }
    printf(fails ? "ccmode: %d FAILED\n" : "ccmode: all pass\n", fails);
    return fails != 0;
}
