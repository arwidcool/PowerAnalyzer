// Host test: setpoint ramp, RampLimit, VsetShape and FoldTrip against a simple model of the output (S10.7, S11).
// Model: VSET -> 3.3 ms pole with 1/6.26 feed-through (3.3 nF across 1 M) -> CV loop (PI) -> 47 uF + the DUT.
// The CC loop is left out: on the bench it needs over 1 ms, so the guard sees the CV loop alone (worst case).
// kp in A/V: the BetterSPICE loop crosses 47 uF at 8.9 kHz in MID (kp 2.6) and 257 kHz in HIGH (kp 75). LOW cannot carry
// these currents. 1 is slower than any real case, 20 is the fastest this time step can run.
#include <stdio.h>
#include <initializer_list>
#include "board/ProtectLogic.h"
using namespace ProtectLogic;
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

struct Case { double limitMa, cDutUf, rLoad, kp; uint32_t fromMv, toMv; bool fix; double shortAtMs; };
struct Out { double tripMs = -1, peakMa = 0, doneMs = -1, t63Ms = -1, overMv = 0; int backs = 0; };
static const double kMvPerCode = 1000.0 * CFG_VSET_RAMP_TICK_US / 1000.0 / CFG_VSET_RAMP_STEP_CODES;

static Out sim(const Case &c, double maxMs, bool instant = false)
{
    Out o; const double dt = 1e-6, kp = c.kp, ki = kp * 5000.0;
    double v = c.fromMv / 1000.0, y = v, vb = v, vc = v, integ = c.rLoad > 0 ? v / c.rLoad : 0, i = integ;
    const uint16_t from = (uint16_t)(c.fromMv / kMvPerCode), to = (uint16_t)(c.toMv / kMvPerCode);
    uint16_t want = from, dac = from; VsetShape sh; sh.reset(from); RampLimit rl; FoldTrip f; f.reset();
    uint32_t full = (uint32_t)(CFG_VSET_RAMP_STEP_CODES * c.limitMa * CFG_VSET_RAMP_LIMIT_PCT / (100.0 * CFG_OUT_CAP_UF));
    full = full > CFG_VSET_RAMP_STEP_CODES ? CFG_VSET_RAMP_STEP_CODES : full < 1 ? 1 : full;
    uint32_t tick = 0, samp = 0;
    for (uint32_t t = 1; t < maxMs * 1000; t++) {
        if (t - tick >= 115) {                       // 100 us tick plus loop and SPI time
            const uint32_t step = instant ? 65535u : c.fix ? rl.step(full) : full;
            want = (uint32_t)(to - want) > step ? (uint16_t)(want + step) : to;
            dac = c.fix ? sh.update(want, true, t - tick, rl.cut) : want; tick = t;
        }
        if (t - samp >= 250) {
            samp = t; const uint32_t ma = (uint32_t)(i * 1000);
            if (want >= to) rl.stop();
            else if (c.fix) {                        // Setpoints::rampCurrent
                const RampLimit::Act a = rl.sample(ma, (uint32_t)c.limitMa);
                const uint16_t b = (uint16_t)(vb * 1000 / kMvPerCode), d = (uint16_t)(CFG_RAMP_CUT_MV / kMvPerCode);
                if (a == RampLimit::Act::Resume && b > want) want = b < to ? b : to;
                if (a == RampLimit::Act::Cut) {
                    const uint16_t top = b > from ? b : from, n = top > d ? (uint16_t)(top - d) : 0;
                    if (n < want) { want = n; o.backs++; }
                }
            }
            if (f.sample(t, ma, (uint32_t)c.limitMa) && o.tripMs < 0) { o.tripMs = t / 1000.0; return o; }
        }
        v = dac * kMvPerCode / 1000.0; y += (v - y) * dt / 3.3e-3;
        const double T = v / 6.26 + y * (1 - 1 / 6.26), e = T - vb;
        integ += ki * e * dt; integ = integ < 0 ? 0 : integ > 5 ? 5 : integ;
        i = kp * e + integ; i = i < 0 ? 0 : i > 5 ? 5 : i;
        double out = c.rLoad > 0 ? vb / c.rLoad : 0;
        if (c.shortAtMs >= 0 && t > c.shortAtMs * 1000) out += vb / 0.05;
        const double ic = c.cDutUf > 0 ? (vb - vc) / 0.1 : 0;
        if (c.cDutUf > 0) vc += ic * dt / (c.cDutUf * 1e-6);
        vb += (i - out - ic) * dt / (CFG_OUT_CAP_UF * 1e-6);
        if (i * 1000 > o.peakMa) o.peakMa = i * 1000;
        const double mv = vb * 1000; if (mv - c.toMv > o.overMv) o.overMv = mv - c.toMv;
        if (o.t63Ms < 0 && mv > c.fromMv + 0.632 * ((double)c.toMv - c.fromMv)) o.t63Ms = t / 1000.0;
        if (o.doneMs < 0 && mv > c.toMv - 10.0) o.doneMs = t / 1000.0;
    }
    return o;
}
int main()
{
    for (double kp : {1.0, 3.0, 20.0}) {
        Out b = sim({100, 1000, 0, kp, 300, 15000, false, -1}, 60);
        printf("kp %.1f  as built, 1000 uF, 100 mA: trip %.2f ms, peak %.0f mA (bench: trip, 371 mA)\n", kp, b.tripMs, b.peakMa);
        CHECK(b.tripMs > 0);
        for (double lim : {20., 100., 500., 3000.}) for (double cd : {0., 10., 100., 1000., 4700.}) for (double ld : {0., 0.5}) {
            const double r = ld > 0 ? 15.0 / (lim / 1000 * ld) : 0;
            const double ideal = (cd + 47) * 1e-6 * 14.7 / (lim / 1000 * (1 - ld)) * 1000;
            Out o = sim({lim, cd, r, kp, 300, 15000, true, -1}, 200 + 12 * ideal);
            const bool ok = o.tripMs < 0 && o.doneMs > 0;
            printf("kp %.1f limit %4.0f mA  C %4.0f uF  load %2.0f %%: %s peak %.0f mA, done %.0f ms (at the limit %.0f), back %d\n",
                   kp, lim, cd, ld * 100, ok ? "ok  " : o.tripMs > 0 ? "TRIP" : "SLOW", o.peakMa, o.doneMs, ideal, o.backs);
            CHECK(ok);
        }
        // a real short: during the ramp (from 5 V) and after it
        Out s = sim({100, 0, 0, kp, 5000, 10000, true, 2}, 60);
        Out a = sim({100, 0, 0, kp, 5000, 6000, true, 50}, 90);
        printf("kp %.1f short during the ramp: trip %.2f ms after, after the ramp: %.2f ms after\n", kp, s.tripMs - 2, a.tripMs - 50);
        CHECK(s.tripMs > 2 && s.tripMs < 5); CHECK(a.tripMs > 50 && a.tripMs < 53);
        // shaping on a 100 mV step
        Out n = sim({3000, 0, 0, kp, 5000, 5100, false, -1}, 60, true), w = sim({3000, 0, 0, kp, 5000, 5100, true, -1}, 60, true);
        printf("kp %.1f 100 mV step: 63 %% at %.2f ms as built, %.2f ms shaped, overshoot %.1f mV\n", kp, n.t63Ms, w.t63Ms, w.overMv);
        const Out q = sim({3000, 0, 0, kp, 5000, 5100, true, -1}, 60);
        printf("kp %.1f 100 mV step with the ramp: 63 %% at %.2f ms, overshoot %.1f mV\n", kp, q.t63Ms, q.overMv);
        CHECK(w.t63Ms < 1.0 && n.t63Ms > 2.0 && q.t63Ms < 1.5);
    }
    printf(fails ? "FAILED %d\n" : "ALL PASS\n", fails);
    return fails != 0;
}
