/* softrange_test.cpp - host test of board/SoftRange.h on a model of the output: 47 uF on OUT+ after the shunts, noise as
 * measured at 15 V (HW-26 26.21), one current sample every 2.5 us, the trip 3 us after the sample, 7.5 us blind after a
 * change. Checks: never more than one range per change, no bouncing on any load whose own noise stays under the limit, the time
 * down, and that nothing holds a range. A load whose noise passes the limit goes up and down with it: the owner took the wait
 * against that out on 2026-12-27, it kept MID with no load at all (HW26-run-log 26.1264, 26.1265). */
#include <initializer_list>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "board/SoftRange.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static const double kR[3] = {202., 2.02, .022}, kNoise[3] = {2e-6, 45e-6, 3.5e-3};
static const double kLsb[3] = {2.5 / 65536 / 4000., 2.5 / 65536 / 40., 2.5 / 65536 / .4};   /* A per code */
static const double kZero = 2621.;   /* 100 mV pedestal */
static double gauss() { double s = 0; for (int i = 0; i < 12; i++) s += rand() / (double)RAND_MAX; return s - 6.; }

static constexpr double kStep = 2e6 / CFG_ACQ_SPS;   /* us between the samples the range change sees */

struct Sim {
    SoftRange s;
    int       r = 2, ups = 0, downs = 0, blind = 0, n = 0;
    double    v = 0., c = 47e-6, t = 0., tr = 0., limLow = 400e-6, limMid = 40e-3, tLow = -1., tMid = -1., tHigh = -1., tOver = -1., tdn = -1e9, wob = 0., slow = 0., sway = 0.;
    bool      gate = false;    /* the gate takes its time: RangeCmp's softSettled() after the change */
    bool      kick = false;    /* MID to HIGH: OUT+ goes up by the drop of the 2 R, the load takes 40 % for 60 us [V] 26.710 */
    bool      bulk = false;    /* 1000 uF on the posts: LOW comes in and its current sags, runs over at 5 ms; back in MID it takes mA for a ms [V] 26.881 */
    double    inPct = CFG_FINE_IN_PCT;
    bool      fresh = false;   /* MID just out of LOW, as s_midNew in RangeCmp */
    uint16_t  w[4] = {};
    static uint16_t code(int rg, double i) { const double k = kZero + i / kLsb[rg]; return (uint16_t)(k < 1. ? 1. : k > 65535. ? 65535. : k); }
    SoftRange::Lim lim(int rg) const
    {
        const double l = rg == 1 ? limLow : limMid, m = rg == 1 ? CFG_SOFT_FAST_LOW_UA * 1e-6 : CFG_SOFT_FAST_MID_UA * 1e-6;
        const bool   mean = rg == 2 && l < 36e-3;
        const bool   tail = rg == 1 && inPct < 80.;   /* after a charge, as RangeCmp::downLim */
        const double f = fmin(l * (tail ? CFG_SOFT_QUICK_PCT : CFG_SOFT_FAST_PCT) / 100., l - (mean ? m / 3. : m));
        return {code(rg, 0.), code(rg, f), code(rg, l * inPct / 100.),
                tail ? (uint16_t)0u : code(rg, fmin(l * CFG_SOFT_QUICK_PCT / 100., l - CFG_SOFT_QUICK_LOW_UA * 1e-6)),
                code(rg, -CFG_SOFT_FLOOR_LOW_NA * 1e-9 * (rg == 2 ? 100. : 1.)), mean};
    }
    void go(int to, bool down)
    {
        CHECK(abs(to - r) == 1, "skipped a range");
        if (!down) s.wentUp(to == 1); else tdn = t;
        s.enter(down && r == 2 ? SoftRange::From::High : SoftRange::From::Other);
        if (down && gate) s.settled();
        r = to; tr = t; blind = CFG_ACQ_FIVE ? 4 : 3; n = 0; w[0] = w[1] = w[2] = w[3] = 0;
        if (down) { downs++; if (to == 0) tLow = t; else tMid = t; } else { ups++; if (to == 2) tHigh = t; }
        fresh = !down && to == 1;
    }
    void run(double load0, double us)
    {
        for (const double end = t + us; t < end; t += kStep) {
            if (wob > 0.) slow += (wob * gauss() * sqrt(2. * kStep / 100.) - slow * kStep / 100.);   /* the load's own noise, 1.6 kHz */
            const double wave = sway * sin(2e-6 * 3.14159265 * 4.6 * t), k0 = kick && r == 2 && tHigh > 0. && t - tHigh > 15. && t - tHigh < 80. ? .4 : 1.;
            const double since = t - tr, big = !bulk ? 0. : r == 0 && downs > 0 ? load0 * (.45 * exp(-(since - 5000.) * (since - 5000.) / 4e6) - .6 * exp(-since / 2000.)) : r == 1 && ups > 0 ? 5e-3 * exp(-since / 800.) : 0.;
            const double load = (load0 + slow + wave) * k0;
            const double vf = load * kR[r];
            v = vf + (v - vf) * exp(-kStep * 1e-6 / (kR[r] * c));
            if (blind) { blind--; continue; }
            const double i = (bulk ? load + big : v / kR[r]) + kNoise[r] * gauss();   /* big: as measured on the unit, no filter over it */
            const double up = r == 0 ? limLow : r == 1 ? (fresh ? 58e-3 : limMid) : 1e9;
            if (r == 1 && load > limMid && tOver < 0. && i > limMid) tOver = t;
            if (i > up) { go(r + 1, false); continue; }
            w[n & 3] = code(r, i);
            n++;
            if (fresh && (n & 1) == 0) {
                const uint16_t a = w[(n - 2) & 3], b = w[(n - 1) & 3], l = code(1, limMid);
                if (b > l) { if (SoftRange::loadOver(a, b, l)) go(2, false); continue; }
                fresh = false;
            }
            if (r != 0 && (n & 1) == 0 && s.step(w, (n & 3) == 0, r == 1, lim(r))) go(r - 1, true);
        }
    }
};

int main()
{
    for (int c = 0; c < 3; c++) {
        const double ll = c == 1 ? 200e-6 : c == 2 ? 450e-6 : 400e-6, lm = c == 1 ? 20e-3 : c == 2 ? 50e-3 : 40e-3;
        for (double i = 1e-6; i < .2; i *= 1.07) {
            Sim q; q.limLow = ll; q.limMid = lm;
            q.run(1., 200.); q.run(i, 200000.);   /* 1 A, then a steady load */
            const int want = i < ll * .85 ? 0 : i > ll * 1.05 && i < lm * .85 ? 1 : i > lm * 1.05 ? 2 : -1;
            CHECK(want < 0 || q.r == want, "%.4g mA, limits %.0f uA %.0f mA: range %d, wanted %d", i * 1e3, ll * 1e6, lm * 1e3, q.r, want);
            CHECK(q.ups <= 2, "%.4g mA, limits %.0f uA %.0f mA: %d ups, bounces", i * 1e3, ll * 1e6, lm * 1e3, q.ups);
        }
    }
    {   /* a setpoint move: a fall gives -4 mA back through HIGH. No finer range until it can read it, then straight to LOW */
        Sim q; q.r = 2;
        const SoftRange::Lim h = q.lim(2), m = q.lim(1);
        auto feed = [&](int r, double i, int blocks, bool ramp) {
            SoftRange::Held d = SoftRange::Held::Stay;
            for (int k = 0; k < blocks * (int)CFG_SOFT_SLOW_HALVES; k++) {
                const uint16_t w[4] = {Sim::code(r, i + kNoise[r] * gauss()), Sim::code(r, i + kNoise[r] * gauss()), 0, 0};
                const SoftRange::Held e = q.s.held(w, false, r == 2 ? h : m, ramp);
                d = e != SoftRange::Held::Stay ? e : d;
            }
            return d;
        };
        q.s.enter(SoftRange::From::Other);
        CHECK(feed(2, 0., 50, true) == SoftRange::Held::Stay, "went down on the ramp");
        CHECK(feed(2, -4e-3, 50, false) == SoftRange::Held::Stay, "MID cannot read -4 mA");
        CHECK(feed(2, -.2e-3, 1, false) == SoftRange::Held::Down, "HIGH kept at -0.2 mA");
        CHECK(feed(1, -40e-6, 200, false) == SoftRange::Held::Stay, "LOW cannot read -40 uA");
        CHECK(feed(1, 5e-6, 1, false) == SoftRange::Held::Down, "MID kept at 5 uA");
        CHECK(feed(1, 5e-3, 1, false) == SoftRange::Held::Free, "a 5 mA load does not end the move");
        CHECK(feed(2, .1, 1, false) == SoftRange::Held::Free, "a 100 mA load does not end the move");
        {   /* the try after a failed one: 40 of them made OUT+ a saw for a second [V] 26.875. -15 uA never, 0 and more in one long mean */
            const uint16_t sure = Sim::code(1, -4e-6);
            auto long_ = [&](double i, int halves) { int down = 0; for (int k = 0; k < halves; k++) { const uint16_t w[4] = {Sim::code(1, i + kNoise[1] * gauss()), Sim::code(1, i + kNoise[1] * gauss()), 0, 0}; down += q.s.held(w, false, m, false, true, sure) == SoftRange::Held::Down; } return down; };
            const int kLong = (int)(CFG_BACK_LONG * CFG_SOFT_SLOW_HALVES);
            q.s.enter(SoftRange::From::Other);
            const int never = long_(-15e-6, 200 * kLong), all = long_(1e-6, 200 * kLong);
            printf("  the try after a failed one: %d of 200 at -15 uA, %d of 200 at 1 uA\n", never, all);
            CHECK(never == 0 && all >= 190, "%d of 200 at -15 uA, %d at 1 uA", never, all);
        }
        {   /* LOW after a move: back only when it reads at its lower end */
            SoftRange s;
            const uint16_t lim = 107u, low[4] = {5u, 5u, 5u, 5u}, rest[4] = {520u, 520u, 520u, 520u};
            uint32_t up = 0u, stay = 0u;
            s.enter(SoftRange::From::Other);
            for (uint32_t i = 0u; i < CFG_BACK_HALVES * 4u; i++) {
                up += s.under(low, (i & 1u) != 0u, lim) ? 1u : 0u;
            }
            for (uint32_t i = 0u; i < CFG_BACK_HALVES * 4u; i++) {
                stay += s.under(rest, (i & 1u) != 0u, lim) ? 1u : 0u;
            }
            CHECK(up == 4u && stay == 0u, "LOW at its lower end not seen, or -7.5 uA taken for it");
        }
    }
    double sumM = 0, maxM = 0, sumL = 0, maxL = 0;
    for (double i : {12e-3, 15e-3, 17e-3, 23e-3}) {   /* limit 20 mA, noise that just stays on its side of it */
        Sim q; q.limMid = 20e-3; q.gate = q.kick = true; q.wob = fabs(20e-3 - i) / 5.5; q.run(1., 200.); q.run(i, 4000000.);
        printf("  limit 20 mA, %.1f mA +- %.1f: %d ups in 4 s\n", i * 1e3, q.wob * 1e3, q.ups);
        CHECK(q.ups <= 3 && q.r == (i > 20e-3 ? 2 : 1), "%.1f mA at a 20 mA limit: %d ups, range %d", i * 1e3, q.ups, q.r);
    }
    /* never held: after any number of trips by noise or by spikes the finer range comes as fast as after none */
    for (double rest : {5e-6, 320e-6}) for (int spikes : {0, 1, 5, 50, 500}) {   /* 5 uA: 340 us, the 47 uF through the 2 R. 0.32 mA: by the mean, 2 x 0.64 ms more */
        Sim q; q.r = 0; q.v = rest * kR[0]; q.run(rest, 1000.);
        for (int k = 0; k < spikes; k++) { q.run(5e-3, 1000.); q.run(rest, 4000.); }
        q.run(5e-3, 1000.); const int ups = q.ups; const double t0 = q.t; q.tLow = -1.; q.run(rest, 4000.);
        CHECK(ups == spikes + 1 && q.r == 0 && q.tLow - t0 <= (rest < 1e-4 ? 360. : 1700.), "%.3g mA after %d spikes: range %d, LOW after %.0f us, %d ups", rest * 1e3, spikes + 1, q.r, q.tLow - t0, ups);
    }
    for (bool gate : {false, true}) {
        Sim q; q.gate = gate; q.wob = 2.9e-3; q.r = 1; q.tr = -5000.; q.v = 38e-3 * kR[1]; q.run(38e-3, 8e6); const int trips = q.ups;
        q.wob = 0.; q.slow = 0.; q.run(.1, 300.); const double t0 = q.t; q.tMid = q.tLow = -1.; q.run(5e-6, 3000.);
        printf("  38 mA +- 2.9 for 8 s: %d trips, then asleep: MID after %.1f us, LOW after %.1f us\n", trips, q.tMid - t0, q.tLow - t0);
        CHECK(trips > 10 && q.r == 0 && q.tMid - t0 <= 200. && q.tLow - t0 <= 400., "held after %d trips: range %d, MID %.0f us, LOW %.0f us", trips, q.r, q.tMid - t0, q.tLow - t0);
    }
    for (int k = 0; k < 300; k++) {   /* the same limit: 100 mA, then asleep */
        Sim q; q.limMid = 20e-3; q.run(.1, 200.); const double t0 = q.t; q.run(5e-6, 3000.);
        CHECK(q.r == 0 && q.ups == 0, "sleep at 20 mA: range %d, %d ups", q.r, q.ups); maxM = fmax(maxM, q.tMid - t0);
    }
    printf("  limit 20 mA, 100 mA to 5 uA: MID after %.1f us at worst\n", maxM); CHECK(maxM <= 60., "too slow at 20 mA"); maxM = 0;
    for (int k = 0; k < 500; k++) {   /* 100 mA for 200 us, then asleep at 5 uA */
        Sim q; q.run(.1, 200.);
        const double t0 = q.t;
        q.run(5e-6, 3000.);
        CHECK(q.r == 0 && q.ups == 0, "sleep: range %d, %d ups", q.r, q.ups);
        sumM += q.tMid - t0; maxM = fmax(maxM, q.tMid - t0); sumL += q.tLow - t0; maxL = fmax(maxL, q.tLow - t0);
    }
    printf("  100 mA to 5 uA: MID after %.1f us (worst %.1f), LOW after %.1f us (worst %.1f)\n", sumM / 500, maxM, sumL / 500, maxL);
    CHECK(maxM <= 15. && maxL <= 80., "too slow");
    for (double cx : {30e-6, 150e-6, 500e-6}) {   /* more or less capacitance, the DUT's own */
        for (double i : {.6e-3, 1e-3, 3e-3, 10e-3}) {
            Sim q; q.c = cx; q.run(.2, 500.); q.run(i, 300000.);
            CHECK(q.r == 1 && q.ups <= 2, "%.0f uF, %.1f mA: range %d, %d ups", cx * 1e6, i * 1e3, q.r, q.ups);
        }
    }
    maxL = 0;
    for (int k = 0; k < 500; k++) {   /* MID to LOW: 5 mA, then asleep at 5 uA; a DAC write hides 5 us around the drop */
        Sim q; q.r = 1; q.tr = -5000.; q.v = 5e-3 * kR[1]; q.run(5e-3, 3000. + kStep * (k & 7)); const double t0 = q.t;
        if (k & 1) { q.blind = 2; q.w[0] = q.w[1] = q.w[2] = q.w[3] = 0; }
        q.v = 5e-6 * kR[1]; q.run(5e-6, 100.);
        CHECK(q.r == 0 && q.ups == 0, "5 mA to sleep: range %d, %d ups", q.r, q.ups);
        maxL = fmax(maxL, q.tLow - t0);
    }
    printf("  5 mA to 5 uA, step: LOW after %.1f us at most\n", maxL);
    CHECK(maxL <= 12.5, "too slow");
    for (double i : {.43e-3, .6e-3}) {   /* just over the limit for 60 s: never down */
        Sim q; q.r = 1; q.tr = -5000.; q.v = i * kR[1]; q.run(i, 6e7);
        CHECK(q.downs == 0, "%.2f mA: %d downs in 60 s", i * 1e3, q.downs);
    }
    for (bool gate : {false, true}) for (double i : {31e-3, 34e-3, 35.5e-3, 38e-3, 41e-3, 355e-6}) {   /* a load with noise of its own at the edge: no bouncing */
        const double lim = i > 1e-3 ? 40e-3 : 400e-6; const bool over = i + 3. * (i > 1e-3 ? 2.9e-3 : 0.) > lim;   /* its noise passes the limit: it follows */
        Sim q; q.gate = gate; q.wob = i > 1e-3 ? 2.9e-3 : 29e-6; q.r = 1; q.tr = -5000.; q.v = i * kR[1]; q.run(i, 4e6); const int a = q.ups + q.downs; q.run(i, 4e6);
        printf("  noisy load %.2f mA: %d changes in 4 s, then %d in 4 s, range %d\n", i * 1e3, a, q.ups + q.downs - a, q.r);
        CHECK(over || q.ups + q.downs - a <= 2, "%.2f mA bounces: %d", i * 1e3, q.ups + q.downs - a);
        if (over && i < lim) { Sim z; z.gate = gate; z.wob = (lim - i) / 5.5; z.r = 1; z.tr = -5000.; z.v = i * kR[1]; z.run(i, 8e6); CHECK(z.ups + z.downs <= 2, "%.2f mA +- %.2f, under the limit, bounces: %d", i * 1e3, z.wob * 1e3, z.ups + z.downs); }
        if (i < 40e-3 && i > 33e-3) { Sim z = q; z.run(i - 7e-3, 200e3); CHECK(z.r == 1, "%.2f mA less 7 mA: range %d after 0.2 s", i * 1e3, z.r); }
        q.wob = 0.; q.slow = 0.; const double t0 = q.t; q.tMid = -1.; q.run(i * .6, 3000.);   /* it drops: down at once all the same */
        CHECK(q.r == (i > 1e-3 ? 1 : 0), "%.2f mA to 60 %%: range %d after 3 ms", i * 1e3, q.r); (void)t0;
    }
    for (double i : {33e-3, 34e-3, 35e-3, 36e-3, 38e-3}) {   /* the KP184 near the edge: noise, a slow sway and the kick of the change, all of it under the limit */
        const double room = 40e-3 - i;
        Sim q; q.gate = true; q.kick = true; q.wob = fmin(2.2e-3, room / 8.); q.sway = fmin(1e-3, room / 8.); q.r = 1; q.tr = -5000.; q.v = i * kR[1];
        int most = 0; for (int k = 0; k < 5; k++) { const int a = q.ups + q.downs; q.run(i, 4e6); most = q.ups + q.downs - a > most ? q.ups + q.downs - a : most; }
        printf("  swaying load %.0f mA with the kick: %d changes at most in 4 s of 20, range %d\n", i * 1e3, most, q.r);
        CHECK(most <= 2, "%.0f mA with the kick bounces: %d", i * 1e3, most);
        q.wob = q.slow = q.sway = 0.; q.run(i - 7e-3, 200e3); CHECK(q.r == 1, "%.0f mA less 7 mA: range %d after 0.2 s", i * 1e3, q.r);
    }
    {   /* the first two samples after a DAC pause, 10 million pauses (17 minutes of ramp) */
        Sim q; const SoftRange::Lim l = q.lim(1); int low = 0;
        for (int k = 0; k < 10000000; k++) {
            const uint16_t a = Sim::code(1, .43e-3 + kNoise[1] * gauss()), b = Sim::code(1, .43e-3 + kNoise[1] * gauss());
            low += q.s.afterPause(0u, a, true, l) || q.s.afterPause(a, b, true, l);
        }
        CHECK(low == 0, "0.43 mA after a DAC pause: %d downs", low);
        CHECK(q.s.afterPause(0u, Sim::code(1, 5e-6), true, l), "sleep after a DAC pause: not down on the first sample");
        CHECK(q.s.afterPause(Sim::code(1, .2e-3), Sim::code(1, .2e-3), true, l), "0.2 mA after a DAC pause: not down on two");
        CHECK(!q.s.afterPause(0u, 0u, true, l), "no sample: down");
    }
    for (double cx : {18e-6, 24e-6, 47e-6}) {   /* asleep, then awake: HIGH only if the load needs it, and then at once */
        double worst = 0.;
        for (int k = 0; k < 3000; k++) {
            const double i = k % 3 == 0 ? 1e-3 * (1 + k % 30) : k % 3 == 1 ? 50e-3 + 1e-3 * (k % 60) : .2 + 1e-3 * k;
            Sim q; q.c = cx; q.r = 0; q.v = 5e-6 * kR[0]; q.run(5e-6, 100. + kStep * (k & 3));
            q.run(i, i < 35e-3 ? 20000. : 400.);   /* LOW takes ms to show a small load: 202 R x C */
            if (i < 35e-3) CHECK(q.ups == 1 && q.r == 1, "%.0f uF, awake at %.0f mA: range %d, %d ups", cx * 1e6, i * 1e3, q.r, q.ups);
            else { CHECK(q.r == 2, "%.0f uF, awake at %.0f mA: range %d", cx * 1e6, i * 1e3, q.r); worst = fmax(worst, q.tHigh - q.tOver); }
        }
        printf("  %.0f uF, asleep to over 50 mA: HIGH %.1f us after the first sample over the limit at most\n", cx * 1e6, worst);
        CHECK(worst <= 12.5, "too slow");
    }
    int most = 0;   /* a plain resistor right at the 40 mA limit, 0.5 s each, from asleep and from 1 A */
    for (int k = 0; k <= 160; k++) {
        const double i = 36e-3 + .05e-3 * k;
        Sim q; q.r = (k & 1) ? 2 : 0; q.v = ((k & 1) ? 1. : 5e-6) * kR[q.r]; q.run((k & 1) ? 1. : 5e-6, 100.);
        q.run(i, 500000.);
        CHECK(q.r != 0 && q.ups <= 4, "%.2f mA steady: range %d, %d ups in 0.5 s", i * 1e3, q.r, q.ups);
        most = q.ups > most ? q.ups : most;
    }
    printf("  36 to 44 mA steady, 161 loads: at most %d ups in 0.5 s\n", most);
    Sim p;   /* a load that wakes every 5 ms */
    for (int k = 0; k < 200; k++) { p.run(5e-6, 5000.); CHECK(p.r == 0, "pulse %d: not in LOW", k); p.run(.05, 300.); }
    for (double pct : {90., (double)CFG_SOFT_TAIL_PCT}) {   /* a charge ends: the current falls as 1 / t through LOW's limit. The owner, 12-26: no jumping there */
        Sim q; q.r = 1; q.tr = -5000.; q.v = .8e-3 * kR[1]; q.run(.8e-3, 5000.); q.bulk = true; q.inPct = pct; int first = 0;
        for (int k = 0; k < 400; k++) { q.run(80e-6 / (.1 + k * .005), 5000.); first = q.r == 0 && first == 0 ? k + 1 : first; }
        printf("  after a charge, LOW at %.0f %%: %d changes back up in 2 s, first in LOW at %d ms, range %d\n", pct, q.ups, first * 5, q.r);
        /* 90: without the rule for the time after a charge it does jump. 60 is what RangeCmp::downLim() uses */
        CHECK((pct > 80. ? q.ups > 0 : q.ups == 0) && q.r == 0, "LOW at %.0f %%: %d changes back up, range %d", pct, q.ups, q.r);
    }
    printf(fails ? "SOFTRANGE FAIL: %d\n" : "SOFTRANGE PASS\n", fails);
    return fails != 0;
}
