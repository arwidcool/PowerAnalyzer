// Host test: setpoint ramp, RampRate, ChargeWatch, VsetShape and FoldTrip against a simple model of the output (S10.7, S11).
// Model: VSET -> 3.3 ms pole with 1/6.26 feed-through (3.3 nF across 1 M) -> CV loop (PI) -> 47 uF + the DUT.
// CC loop: takes over about 1 ms after the current passes the limit (S11 11.1), then holds it. Fold as built: under 0.6 V
// out for 4 ms it pulls the limit to 70 mA, also for a lower limit (S9 9.1). The board draws 9 mA from OUT+ when the LDO
// sources nothing. OUT+ readings have +-1 mV of noise.
// kp in A/V: the BetterSPICE loop crosses 47 uF at 8.9 kHz in MID (kp 2.6) and 257 kHz in HIGH (kp 75). LOW cannot carry
// these currents. 1 is slower than any real case, 20 is the fastest this time step can run.
#include <stdio.h>
#include <math.h>
#include <initializer_list>
#include "board/ProtectLogic.h"
using namespace ProtectLogic;
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

struct Case { double limitMa, cDutUf, rLoad, kp; uint32_t fromMv, toMv; bool fix; double shortAtMs; double esr = 0.1; double rShort = 0.05; double ripUs = 7000; };
#if CFG_HW_NOISE_FIX
static double z;   // second slow pole
#endif
struct Out { double tripMs = -1, peakMa = 0, doneMs = -1, t63Ms = -1, overMv = 0, endMa = 0, refMv = 0; int backs = 0; };
static const double kMvPerCode = 1000.0 * CFG_VSET_RAMP_TICK_US / 1000.0 / CFG_VSET_RAMP_STEP_CODES;

static Out sim(const Case &c, double maxMs, bool instant = false)
{
    Out o; const double dt = 1e-6, kp = c.kp, ki = kp * 5000.0;
    double v = c.fromMv / 1000.0, y = v, vb = v, vc = v, integ = c.rLoad > 0 ? v / c.rLoad : 0, i = integ;
    const uint16_t from = (uint16_t)(c.fromMv / kMvPerCode), to = (uint16_t)(c.toMv / kMvPerCode);
    uint16_t want = from, dac = from; VsetShape sh; sh.reset(from); RampRate rl; ChargeWatch cw; FoldTrip f; f.reset();
    double cc = 5.0; int lowUs = 0; uint32_t seed = 1; cw.start(0, c.fromMv);
    uint32_t full = (uint32_t)(CFG_VSET_RAMP_STEP_CODES * c.limitMa * CFG_VSET_RAMP_LIMIT_PCT / (100.0 * CFG_OUT_CAP_UF));
    full = full > CFG_VSET_RAMP_STEP_CODES ? CFG_VSET_RAMP_STEP_CODES : full < 1 ? 1 : full;
    uint32_t tick = 0, samp = 0;
    for (uint32_t t = 1; t < maxMs * 1000; t++) {
        if (t - tick >= 115) {                       // 100 us tick plus loop and SPI time
            const uint32_t step = instant ? 65535u : c.fix ? rl.step(full) : full;
            want = (uint32_t)(to - want) > step ? (uint16_t)(want + step) : to;
            dac = c.fix ? sh.update(want, true, t - tick) : want; tick = t;
        }
        if (t - samp >= 250) {
            samp = t; const uint32_t ma = (uint32_t)(i * 1000);
            seed = seed * 1103515245u + 12345u;
            const uint32_t mv = (uint32_t)(vb * 1000 + 1.0 + ((seed >> 16) % 3) - 1.0);
            bool charging = false;
            if (c.fix) {                             // Setpoints::rampCurrent
                const uint32_t b = (uint32_t)(mv / kMvPerCode), lead = (uint32_t)(CFG_RAMP_LEAD_MV / kMvPerCode);
                if (want < to) {
                    if (rl.sample(ma, (uint32_t)c.limitMa) && b + lead < want && want > from) {
                        want = (uint16_t)(b + lead > from ? b + lead : from); o.backs++;
                    }
                } else rl.stop();
                charging = cw.update(t, mv, b + (uint32_t)(CFG_RAMP_DONE_MV / kMvPerCode) >= to);
            }
            const uint32_t lim = (uint32_t)c.limitMa;
            if (f.sample(t, charging && ma > lim ? lim : ma, lim) && o.tripMs < 0) { o.tripMs = t / 1000.0; return o; }
        }
        v = dac * kMvPerCode / 1000.0; y += (v - y) * dt / 3.3e-3;
#if CFG_HW_NOISE_FIX
        if (t == 1) z = y;
        // HW-26: the two slow poles of the fitted board, nothing passes at once (full model: 63 % at 8.3 ms)
        z += (y - z) * dt / 5.2e-3;
        const double T = z, e = T - vb;
#else
        const double T = v / 6.26 + y * (1 - 1 / 6.26), e = T - vb;
#endif
        if (T * 1000 - c.toMv > o.refMv) o.refMv = T * 1000 - c.toMv;
        const double iWas = i;
        integ += ki * e * dt; integ = integ < 0 ? 0 : integ > 5 ? 5 : integ;
        i = kp * e + integ; i = i < 0 ? 0 : i > 5 ? 5 : i;
        lowUs = vb < 0.6 ? lowUs + 1 : 0;
        const double lim = lowUs > 4000 ? 0.07 : c.limitMa / 1000;
        cc += (lim - iWas) * 18000.0 * dt; cc = cc < 0 ? 0 : cc > 5 ? 5 : cc;
        // in a folded short the full board model swings 13-280 mA around a 72 mA mean, several ms per swing
        const double cap = lowUs > 4000 ? cc * (1 + 0.8 * sin(t * 6.2832 / c.ripUs)) : cc;
        if (i > cap) { i = cap; integ = integ > cc ? cc : integ; }
        double out = c.rLoad > 0 ? vb / c.rLoad : 0;
        if (c.shortAtMs >= 0 && t > c.shortAtMs * 1000) out += vb / c.rShort;
        if (i <= 0 && vb > 0) out += 0.009;
        const double ic = c.cDutUf > 0 ? (vb - vc) / c.esr : 0;
        if (c.cDutUf > 0) vc += ic * dt / (c.cDutUf * 1e-6);
        vb += (i - out - ic) * dt / (CFG_OUT_CAP_UF * 1e-6);
        o.endMa += (i * 1000 - o.endMa) * 1e-3;      // 1 ms average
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
        printf("kp %.1f  as built, 1000 uF, 100 mA: trip %.2f ms, peak %.0f mA (bench, 1 ms guard: trip, 371 mA)\n", kp, b.tripMs, b.peakMa);
        CHECK(b.tripMs < 0 && b.peakMa > 150);       // overshoots, but under 5 ms and 0.5 A over: the guard holds since 26.99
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
        // shorts while a capacitor charges, a short from the start, and a short through 1 Ohm. The limit is 20 mA:
        // at a higher limit the CC loop holds a short at the limit and the guard has nothing to see.
        for (double cd : {0., 1000., 4700.}) for (double rs : {0.02, 1.0}) for (double at : {0.0, 30.0}) for (double rip : {3000., 7000., 12000.}) {
            const Out x = sim({20, cd, 0, kp, 300, 15000, true, at, 0.1, rs, rip}, at + 100);
            printf("kp %.1f 20 mA, C %.0f uF, %.2f Ohm short at %.0f ms, ripple %.0f ms: trip %.2f ms after\n", kp, cd, rs, at, rip / 1000, x.tripMs - at);
            CHECK(x.tripMs > at && x.tripMs < at + 60);
        }
        // 100 mA: no trip is due, the CC loop must hold the short at the limit or under it
        printf("kp %.1f 100 mA short: during the ramp %.0f mA, after it %.0f mA\n", kp, s.endMa, a.endMa);
        for (const Out &x : {s, a}) CHECK(x.tripMs > 0 || (x.endMa > 10 && x.endMa < 105));
        // shaping on a 100 mV step
        Out n = sim({3000, 0, 0, kp, 5000, 5100, false, -1}, 60, true), w = sim({3000, 0, 0, kp, 5000, 5100, true, -1}, 60, true);
        printf("kp %.1f 100 mV step: 63 %% at %.2f ms as built, %.2f ms shaped, overshoot %.1f mV\n", kp, n.t63Ms, w.t63Ms, w.overMv);
        const Out q = sim({3000, 0, 0, kp, 5000, 5100, true, -1}, 60);
        printf("kp %.1f 100 mV step with the ramp: 63 %% at %.2f ms, overshoot %.1f mV\n", kp, q.t63Ms, q.overMv);
#if !CFG_HW_NOISE_FIX
        CHECK(w.t63Ms < 1.0 && n.t63Ms > 2.0 && q.t63Ms < 1.5);
#else
        CHECK(w.t63Ms < 4.0 && n.t63Ms > 7.0 && q.t63Ms < 4.0);   // poles left: 1.1 + 1.7 ms. Full model 8.3 plain, 2.2 shaped
        // the loop above overshoots by itself (with the single stage too): check what the shaping asks it for
        printf("kp %.1f two stages: reference over the target %.2f mV, with the ramp %.2f mV\n", kp, w.refMv, q.refMv);
        CHECK(w.refMv < 2.0 && q.refMv < 2.0);
#endif
    }
    printf(fails ? "FAILED %d\n" : "ALL PASS\n", fails);
    return fails != 0;
}
