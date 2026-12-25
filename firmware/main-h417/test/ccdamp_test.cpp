/* ccdamp_test.cpp - host test of board/CcDamp.h: the unit in CC against a load that holds its voltage with a slow loop of its own.
 * Unit [V] 26.480: shunt filter 47 us, CC amplifier 22 us. The output feeds the swing with 0.12 to 0.16 A per V.
 * Checks: it swings without the term (as measured), not with it, the mean current does not move, CV is left alone. */
#include <initializer_list>
#include <math.h>
#include <stdio.h>
#include "board/CcDamp.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

struct R { double swing, mean; };
static R run(double lim, double vload, unsigned gain, double wl)
{
    /* i = ref - y0 v' : the measured feed as a negative conductance with the measured lag, 47 uF, load loop: PI on the voltage */
    CcDamp d; double v = vload + .02, il = lim, fb = 0., vs = v, s = 0., s2 = 0., integ = lim; int32_t term = 0; long n = 0;
    const double dt = 1e-6, C = 47e-6, yn = .15, code16 = 65536. * .153976 / 2.5 * 16.;
    const uint32_t below = (uint32_t)((vload + 5.) * code16);
    const int32_t cap = (int32_t)(fmin(lim * 1e3 * CFG_CC_CAP_PCT / 100., CFG_CC_CAP_MA) / .84);
    for (long k = 0; k < 600000; k++) {
        if (k % 25 == 0) term = d.step((uint32_t)(v * code16), below, gain, gain != 0u ? CFG_CC_STEEP_MA_V : 0u, cap);
        vs += (v - vs) * dt / 2e-3;                          /* only the change counts for the unit's loop */
        fb += (yn * (v - vs) - fb) * dt / 50e-6;             /* the lag of 24 degrees at 1.3 kHz */
        double i = lim + fb + term * .84e-3; if (i < 0) i = 0; if (i > 3.8) i = 3.8;
        const double e = v - vload; integ += e * wl * wl * C * dt; il = integ + e * wl * C * .28; if (il < 0) { il = 0; if (integ < 0) integ = 0; }
        v += (i - il) / C * dt; if (v < 0) v = 0;
        if (k >= 400000) { s += i; s2 += i * i; n++; }
    }
    const double m = s / n; return {sqrt(fmax(0., s2 / n - m * m)), m};
}

/* the load takes more than the limit (kp: a constant current, ohm: a resistor): longest time the 256 us mean is over the limit
 * by the guard's margins, and where it ends */
struct O { double slowMs, fastMs, i, v; int most, late; };   /* most: largest term either way, ISET codes. late: after the first 4 ms */
static O fall(double lim, double v0, double take, double ohm, double grow = 0., double ring = 0.)   /* grow: A per s more, the KP184 coming on [V]. ring: V on OUT+ for 0.1 ms, the regulators changing over [V] 26.847 */
{
    CcDamp d; double v = v0 - .06, m = lim, slow = 0, fast = 0; O o{0, 0, 0, 0, 0, 0}; int32_t term = 0; double i = lim;
    const double dt = 1e-6, C = 47e-6, code16 = 65536. * .153976 / 2.5 * 16.;
    const int32_t cap = (int32_t)(fmin(lim * 1e3 * CFG_CC_CAP_PCT / 100., CFG_CC_CAP_MA) / .84);
    double ref = lim;
    for (long k = 0; k < 100000; k++) {
        if (k % 25 == 0) term = d.step((uint32_t)((v + (k < 100 ? ring * sin(k * dt * 2 * 3.14159 * 15e3) : 0.)) * code16), (uint32_t)((v0 - .05) * code16), CFG_CC_GAIN_MA_V, CFG_CC_STEEP_MA_V, cap);
        o.most = abs(term) > o.most ? abs(term) : o.most;
        o.late = k > 4000 && abs(term) > o.late ? abs(term) : o.late;
        ref += (lim + term * .84e-3 - ref) * dt / 50e-6; i = ref;
        v += (i - (ohm > 0 ? v / ohm : take + grow * k * dt)) / C * dt; if (v < 0) v = 0;
        m += (i - m) * dt / 256e-6;
        slow = m > lim + .015 ? slow + dt : 0; fast = m > lim + .5 ? fast + dt : 0;
        o.slowMs = fmax(o.slowMs, slow * 1e3); o.fastMs = fmax(o.fastMs, fast * 1e3);
    }
    o.i = i; o.v = v; return o;
}

int main()
{
    for (double lim : {.05, .1, .5, 1., 2.}) for (double over : {1.05, 1.2, 1.5, 2., 4.}) {
        const O a = fall(lim, 12., lim * over, 0), b = fall(lim, 12., 0, 12. / (lim * over));
        printf("  limit %.2f A, load wants x%.2f: over it %.1f and %.1f ms (guard 5), resistor ends at %.2f mA %.3f V\n", lim, over, a.slowMs, b.slowMs, b.i * 1e3, b.v);
        CHECK(a.slowMs < 4. && b.slowMs < 4. && a.fastMs < .5 && b.fastMs < .5, "the guard would trip");
        CHECK(fabs(b.i - lim) < 1e-3 && fabs(b.v - 12. / over) < .02, "resistor: not at the limit");
        CHECK(a.most == 0 && b.most == 0, "an overload moved the limit by %d and %d codes", a.most, b.most);
    }
    for (double lim : {.3, 1., 3.}) for (double over : {1.5, 2.}) for (double ring : {.005, .01}) {
        const O a = fall(lim, 12., lim * over, 0, 0., ring);
        CHECK(a.late == 0, "%.1f A x%.1f, ring %.0f mV: the limit still moved by %d codes", lim, over, ring * 1e3, a.late);
    }
    for (double lim : {.3, .5, 1., 1.5}) for (double g : {14., 28., 56.}) {
        const O a = fall(lim, 12., lim + .1, 0, g);
        printf("  limit %.1f A, load 0.1 A over it and %.0f A/s more: over it %.1f ms\n", lim, g, a.slowMs);
        CHECK(a.slowMs < 3. && a.fastMs < .5, "the guard would trip");
    }
    for (double lim : {.1, .2, .5, 1., 2.}) {
        const R a = run(lim, 5., 0u, 2 * 3.14159 * 1300.), b = run(lim, 5., CFG_CC_GAIN_MA_V, 2 * 3.14159 * 1300.);
        printf("  limit %.1f A: swing %.1f mA rms without, %.2f with, mean %.2f mA\n", lim, a.swing * 1e3, b.swing * 1e3, b.mean * 1e3);
        CHECK(a.swing > .02 * lim, "the model does not swing");
        CHECK(b.swing < .005 * lim + 1e-3, "swings with the term: %.1f mA", b.swing * 1e3);
        CHECK(fabs(b.mean - lim) < .5e-3, "the limit moved %.2f mA", (b.mean - lim) * 1e3);
    }
    {
        CcWake w;
        for (int k = 0; k < 79; k++) CHECK(!w.step(300000u, 100u, 200u, 190u), "wake: under the limit");
        CHECK(!w.step(300000u, 201u, 200u, 190u), "wake: not armed yet");
        for (int k = 0; k < 80; k++) (void)w.step(300000u, 100u, 200u, 190u);
        CHECK(!w.step(300000u, 199u, 200u, 190u) && w.step(300000u, 201u, 200u, 190u), "wake: at the mark");
        CHECK(!w.step(300000u, 60000u, 0u, 190u), "wake: no limit set");
        CHECK(!w.step(300000u - CFG_CC_WAKE_FALL - 20u, 60000u, 200u, 190u), "wake: goes on in the fall");
        {
            CcWake j;
            for (int k = 0; k < 400; k++) (void)j.step(330000u, 100u, 200u, 190u);
            for (int k = 0; k < 3; k++) (void)j.step(333300u, 100u, 200u, 190u);
            for (int k = 0; k < 20; k++) (void)j.step(330000u, 100u, 200u, 190u);
            CHECK(j.step(330000u, 201u, 200u, 190u), "wake: the jolt of a range change switched it off");
        }
        for (int k = 0; k < 6; k++) (void)w.step(299000u, 60000u, 200u, 190u);
        CHECK(!w.step(300000u, 60000u, 200u, 190u), "wake: again without a rest");
        for (int k = 0; k < 2000; k++) CHECK(!w.step(299000u, k % 60 < 30 ? 100u : 300u, 200u, 190u), "wake: in a swing");
    }
    CcDamp d;
    CHECK(d.step(100000u, 90000u, 300u, 0u, 100) == 0 && d.ticks() == 0u, "CV touched");
    CHECK(d.step(80000u, 0u, 300u, 0u, 100) == 0, "no voltage set, still on");
    d.step(80000u, 90000u, 300u, 0u, 100);
    CHECK(d.step(89000u, 90000u, 1000u, 0u, 5) == -5, "rise: not down to the cap");
    CHECK(d.step(91000u, 90000u, 300u, 0u, 100) <= 0 && d.ticks() != 0u, "hysteresis");
    (void)d.step(92000u, 90000u, 300u, 0u, 100);
    CHECK(d.ticks() == 0u, "over the mark: not counted as CC");
    CHECK(d.step(80000u, 90000u, 300u, 0u, 100) > 0, "a touch of the set voltage dropped the term");
    for (uint32_t k = 0u; k < CFG_CC_OUT_TICKS; k++) (void)d.step(92000u, 90000u, 300u, 0u, 100);
    CHECK(d.step(95000u, 90000u, 300u, 0u, 100) == 0 && d.ticks() == 0u, "out of CC");
    { CcDamp f; CHECK(f.step(0u, 90000u, 1000u, 0u, 4000) == 0, "first call has no change");
    CHECK(f.step(89999u, 90000u, CFG_CC_GAIN_MAX_MA_V, 700u, 4000) < 0, "overflow"); }
    {   /* a new limit: there in 1 ms, never past it, even steps; a protection, zero and small steps at once */
        const uint16_t c[][2] = {{100u, 300u}, {300u, 100u}, {100u, 4095u}, {4095u, 60u}, {100u, 107u}};
        for (const auto &x : c) {
            LimitRamp r;
            r.to(x[0], false);
            CHECK(r.at() == x[0], "from 0: not at once");
            r.to(x[1], false);
            CHECK(r.at() == x[0] && r.moving(), "jumped");
            uint32_t n = 0u;
            for (uint16_t last = x[0]; r.moving() && n < 100u; n++, last = r.at()) {
                const uint16_t y = r.tick();
                CHECK(x[1] > x[0] ? y > last && y <= x[1] : y < last && y >= x[1], "%u to %u: %u after %u", x[0], x[1], y, last);
            }
            CHECK(r.at() == x[1] && n <= CFG_CC_RAMP_TICKS, "%u to %u in %u ticks", x[0], x[1], (unsigned)n);
        }
        LimitRamp r;
        r.to(2000u, false); r.to(500u, true);  CHECK(r.at() == 500u, "a protection waited");
        r.to(503u, false);                     CHECK(r.at() == 503u, "the correction waited");
        r.to(3000u, false); (void)r.tick(); r.to(0u, false); CHECK(r.at() == 0u && !r.moving(), "zero waited");
        r.to(100u, false); r.to(900u, false); (void)r.tick(); r.to(200u, true); CHECK(r.at() == 200u && !r.moving(), "a ramp went on under a protection");
    }
    printf(fails ? "ccdamp: %d FAILED\n" : "ccdamp: all pass\n", fails);
    return fails != 0;
}
