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

struct Case { double limitMa, cDutUf, rLoad, kp; uint32_t fromMv, toMv; bool fix; double shortAtMs; double esr = 0.1; double rShort = 0.05; double ripUs = 7000; double clampV = 0, offMs = 1e9; double sinkMa = 0, holdMs = 0, sway = 0; };   // sway: the electronic load's own, +- of its current   // sinkMa: a constant current, from 50 mV on
#if CFG_HW_NOISE_FIX
static double z;   // second slow pole
#endif
struct Out { double tripMs = -1, peakMa = 0, doneMs = -1, t63Ms = -1, overMv = 0, endMa = 0, refMv = 0; int backs = 0, writes = 0; double dropMa = 0, turnMa = 0, midMa = 0, topMa = 0, lowMa = 1e9; int turns = 0; };   // writes: of the last 100 ms
static const double kMvPerCode = CFG_VSET_RAMP_UV_PER_MS / 1000.0 * CFG_VSET_RAMP_TICK_US / 1000.0 / CFG_VSET_RAMP_STEP_CODES;

static bool     noFold = false;   // Q13 off (HW-28)
static int      noiseMv = 1;      // +- this on every OUT+ reading; 17 is the unit's 10 mV rms
static uint32_t seed0 = 1;
static uint32_t easeA = CFG_RAMP_EASE_Q4;
static Out sim(const Case &c, double maxMs, bool instant = false)
{
    Out o; const double dt = 1e-6, kp = c.kp, ki = kp * 5000.0;
    double v = c.fromMv / 1000.0, y = v, vb = v, vc = v, integ = c.rLoad > 0 ? v / c.rLoad : 0, i = integ;
    const uint16_t from = (uint16_t)(c.fromMv / kMvPerCode), to = (uint16_t)(c.toMv / kMvPerCode);
    uint16_t want = from, dac = from; VsetShape sh; sh.reset(from); RampRate rl; RampEase re; re.a = easeA; RampPark pk; ChargeWatch cw; FoldTrip f; f.reset();
    double cc = 5.0; int lowUs = 0; uint32_t seed = seed0; cw.start(0, c.fromMv);
    uint32_t full = (uint32_t)(CFG_VSET_RAMP_STEP_CODES * c.limitMa * CFG_VSET_RAMP_LIMIT_PCT * 10.0 / (CFG_OUT_CAP_UF * (CFG_VSET_RAMP_UV_PER_MS / 1000.0)));
    full = full > CFG_VSET_RAMP_STEP_CODES ? CFG_VSET_RAMP_STEP_CODES : full < 1 ? 1 : full;
    uint32_t tick = 0, samp = 0;
    for (uint32_t t = 1; t < maxMs * 1000; t++) {
        if (t - tick >= 115) {                       // 100 us tick plus loop and SPI time
            const uint32_t step = instant ? 65535u : c.fix && want < to ? re.step(rl.step(full), to - want) : c.fix ? rl.step(full) : full;
            if (!pk.on) want = (uint32_t)(to - want) > step ? (uint16_t)(want + step) : to;
            const bool rest = pk.on ? dac == want && sh.settled(want) : want == to && dac == want && sh.settled(want);
            if (!rest) { dac = c.fix ? sh.update(want, true, t - tick) : want; o.writes += t > (maxMs - 100) * 1000 ? 1 : 0; }
            tick = t;
        }
        if (t - samp >= 250) {
            samp = t; const uint32_t ma = (uint32_t)(i * 1000);
            seed = seed * 1103515245u + 12345u;
            const uint32_t mv = (uint32_t)(vb * 1000 + noiseMv + (double)((seed >> 16) % (2 * noiseMv + 1)) - noiseMv);
            bool charging = false;
            if (c.fix) {                             // Setpoints::rampCurrent
                const uint32_t b = (uint32_t)(mv / kMvPerCode), lead = (uint32_t)(CFG_RAMP_LEAD_MV / kMvPerCode);
                if (want < to) {
                    const bool     near = rl.sample(ma, (uint32_t)c.limitMa, mv, want > b ? (uint32_t)((want - b) * kMvPerCode) : 0u);
                    const uint32_t top = b + lead;
                    const bool     was = pk.on;
                    const uint32_t m = pk.mean(mv);
                    if (!(pk.update(t, near && want >= (uint32_t)((m + CFG_RAMP_AHEAD_MV) / kMvPerCode), m) && was) && near && top < want && want > from) {
                        want = (uint16_t)(b + lead > from ? b + lead : from); o.backs++;
                    }
                } else { rl.stop(); pk.stop(t); }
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
        lowUs = vb < 0.6 && !noFold ? lowUs + 1 : 0;
        const double lim = lowUs > 4000 ? 0.07 : c.limitMa / 1000;
        cc += (lim - iWas) * 18000.0 * dt; cc = cc < 0 ? 0 : cc > 5 ? 5 : cc;
        // in a folded short the full board model swings 13-280 mA around a 72 mA mean, several ms per swing
        const double cap = lowUs > 4000 ? cc * (1 + 0.8 * sin(t * 6.2832 / c.ripUs)) : cc;
        if (i > cap) { i = cap; integ = integ > cc ? cc : integ; }
        double out = c.rLoad > 0 ? vb / c.rLoad : 0;
        if (t < c.holdMs * 1000 && vb > 0) out += vb / 0.02;   // an electronic load holds 0 V at first
        if (c.sinkMa > 0 && vb > 0) out += c.sinkMa / 1000 * (vb < 0.05 ? vb / 0.05 : 1.0) * (1. + c.sway * sin(t * 6.2832 / 5300.) * sin(t * 6.2832 / 1700.));
        if (c.clampV > 0 && t < c.offMs * 1000 && vb > c.clampV) out += (vb - c.clampV) / 0.2;   // a load in CV
        if (c.shortAtMs >= 0 && t > c.shortAtMs * 1000) out += vb / c.rShort;
        if (i <= 0 && vb > 0) out += 0.009;
        const double ic = c.cDutUf > 0 ? (vb - vc) / c.esr : 0;
        if (c.cDutUf > 0) vc += ic * dt / (c.cDutUf * 1e-6);
        vb += (i - out - ic) * dt / (CFG_OUT_CAP_UF * 1e-6);
        o.endMa += (i * 1000 - o.endMa) * 1e-3;      // 1 ms average
        if (i * 1000 > o.peakMa) o.peakMa = i * 1000;
        {   // every sample, no mean: how far the charging current drops on the way up, from its start to 90 %
            static double hi, dn; static bool on; if (t == 1) { hi = dn = 0; on = false; }
            const double x = i * 1000; on = on || x > 20;
            if (on && vb * 1000 < 0.9 * c.toMv) { hi = x > hi ? x : hi; dn = hi - x > dn ? hi - x : dn; o.dropMa = dn; }
        }
        {   // the charging current between 30 and 80 % of the way: how far it goes up and down
            const double part = (vb * 1000 - c.fromMv) / ((double)c.toMv - c.fromMv);
            static double hi, lo; static int dir; if (t == 1) { hi = lo = 0; dir = 0; }
            if (part > 0.3 && part < 0.8 && o.doneMs < 0) {
                const double m = o.endMa; o.midMa = m; o.topMa = m > o.topMa ? m : o.topMa; o.lowMa = m < o.lowMa ? m : o.lowMa;
                if (dir == 0) { hi = lo = m; dir = 1; }
                if (dir > 0) { hi = m > hi ? m : hi; if (m < hi * 0.95) { dir = -1; lo = m; o.turns++; o.turnMa = hi - lo > o.turnMa ? hi - lo : o.turnMa; } }
                else { lo = m < lo ? m : lo; o.turnMa = hi - lo > o.turnMa ? hi - lo : o.turnMa; if (m > lo * 1.05) { dir = 1; hi = m; } }
            }
        }
        const double mv = vb * 1000; if (mv - c.toMv > o.overMv) o.overMv = mv - c.toMv;
        if (o.t63Ms < 0 && mv > c.fromMv + 0.632 * ((double)c.toMv - c.fromMv)) o.t63Ms = t / 1000.0;
        if (o.doneMs < 0 && mv > c.toMv - 10.0) o.doneMs = t / 1000.0;
    }
    return o;
}
int main()
{
    /* RampEase: every way ends on the target, never past it, the speed changes by a tick's share at most, and the end is soft */
    int bad = 0; uint32_t longest = 0, slowest = 0;
    for (uint32_t most : {1u, 20u, 100u, (uint32_t)CFG_VSET_RAMP_STEP_CODES}) for (uint32_t way = 1; way < 65536; way += way < 3000 ? 1 : 97) {
        RampEase e; uint32_t left = way, n = 0, was = 0, end = 0;
        while (left != 0 && n++ < 70000) {
            const uint32_t v0 = e.v, st = e.step(most, left);
            if ((e.v > v0 ? e.v - v0 : v0 - e.v) > e.a || st > most + 1u) bad++;
            was = st; end = left < st ? left : st; left -= end;
        }
        if (left != 0) bad++;
        slowest = was > slowest ? was : slowest;
        longest = n > longest && most == CFG_VSET_RAMP_STEP_CODES ? n : longest;
    }
    printf("RampEase: %d bad, longest way %lu ticks, fastest last tick %lu codes\n", bad, (unsigned long)longest, (unsigned long)slowest); CHECK(bad == 0 && slowest <= 3u * CFG_RAMP_EASE_Q4 / 16u);
    for (double kp : {1.0, 3.0, 20.0}) for (double lim : {20., 100., 1000.}) {
        Case c = {lim, 0, 0, kp, 300, 8000, true, -1}; c.clampV = 6.0;
        const Out r = sim(c, 500);
        c.offMs = 300;
        const Out g = sim(c, 900);
        printf("kp %.1f  a load holds 6 V at the %.0f mA limit, 8 V set: %d DAC writes in 100 ms, end %.0f mA; load off: up at %.0f ms, over %.0f mV\n",
               kp, lim, r.writes, r.endMa, g.doneMs, g.overMv);
        CHECK(r.writes == 0 && r.tripMs < 0 && fabs(r.endMa - lim) < 0.05 * lim + 2);
        CHECK(g.tripMs < 0 && g.doneMs > 300 && g.doneMs < 800);
        CHECK(lim > 500. || g.overMv < 100);   // at 1 A the current loop itself runs over, the same without the rest (744 mV at kp 1)
    }
    {   // the swing of the bench record 26.546: 1.55 V with 0.24 V dips, one reading in four under 75 % of the limit
        RampPark p; bool on = false; uint32_t at = 0;
        for (uint32_t t = 0; t < 100000 && !on; t += 250) {
            const uint32_t n = t / 250, mv = n % 4 == 3 ? 1310 : 1545 + n % 3 * 5;
            on = p.update(t, n % 4 != 0, p.mean(mv)); at = t;
        }
        printf("swinging output: rests after %u ms\n", at / 1000);
        CHECK(on && at < 40000);
        for (uint32_t t = 0; t < 6000; t += 250) on = p.update(at + t, false, p.mean(1550));
        CHECK(!on);   // the load let go
    }
    if (CFG_HW_NOISE_FIX) {   // the owner, 12-25: no swinging while a capacitor charges. 101 mA of drop before, 1000 uF and the unit's noise
        noFold = true; noiseMv = 17; double worst = 0;
        struct { double lim; uint32_t to, from; double cd; } k[] = {{2000,9210,20,1000},{500,9210,20,1000},{2000,9210,340,1000},{300,3000,20,1000},{100,3000,20,1000},{100,3000,20,1200},{50,3000,20,1000},{20,3000,20,1000},{50,9210,20,2200},{100,5000,20,2200},{2000,9210,20,470},{2000,9210,20,2200},{2000,9210,20,220},{1000,12000,20,1000},{2000,3000,1000,1000}};
        for (double kp : {3.0, 20.0}) for (auto &x : k) { const Out r = sim({x.lim, x.cd, 0, kp, x.from, x.to, true, -1, 0.03}, 700); worst = r.dropMa > worst ? r.dropMa : worst; CHECK(r.dropMa < 25 && r.doneMs > 0 && r.overMv < 30 && r.peakMa < x.lim * 1.05 + 2); }
        printf("charging current, every sample: drops by %.0f mA at most on the way up\n", worst); noFold = false; noiseMv = 1;
    }
    // a capacitor on the posts: OUT+ may not run over the set voltage. 3.44 V at 3 V set on the bench, 1000 uF, 0.5 A (26.830)
    if (CFG_HW_NOISE_FIX) for (bool nf : {true}) {   // the board as it is: Q13 off since 12-25 (HW-28). With it the even speed runs 157 mV over: refit Q13 only with the ramp of m98
        double worst = 0; noFold = nf;
        for (double kp : {1.0, 3.0, 20.0}) for (double cd : {47., 100., 470., 1000., 2200., 4700.}) for (double lim : {20., 100., 300., 500., 1000., 2000., 3000.}) for (uint32_t to : {1000u, 3000u, 12000u}) for (uint32_t from : {60u, 900u}) {
            const Out r = sim({lim, cd, 0, kp, from, to, true, -1, 0.03}, 300 + 6 * (cd + 47) * 1e-3 * to / lim);
            worst = r.overMv > worst && kp > 1.0 ? r.overMv : worst;   // kp 1: slower than any real case
            CHECK(cd != 1000. || kp < 2. || lim < 300. || to < 3000u || r.turns <= 1);   // the charging current is one smooth line, it had 12 turns (26.838)
            CHECK(r.doneMs > 0 && r.tripMs < 0 && r.overMv < 100 && (cd > 1000. || r.overMv < 30));
        }
        printf("capacitors 47 to 4700 uF, 20 mA to 3 A%s: OUT+ over the set voltage by %.0f mV at most\n", nf ? ", no fold-back" : "", worst);
        CHECK(worst < 90);
    }
    noFold = false;
    // The output is on and a load draws: it rises as fast as with nothing on the posts (owner, 12-26). A capacitor beside it charges as alone.
    if (CFG_HW_NOISE_FIX) {
        noFold = true; int n = 0, fast = 0;
        for (int nz : {1, 17}) for (uint32_t from : {1000u, 3300u}) for (uint32_t to : {5000u, 12000u}) for (double lim : {300., 1000., 3000.}) for (double part : {0.1, 0.3, 0.5, 0.7}) for (double sway : {0., 0.03}) {
            noiseMv = nz; Case c = {lim, 0, 0, 20.0, from, to, true, -1}; c.sinkMa = lim * part; c.sway = sway * (c.sinkMa > 300. ? 300. / c.sinkMa : 1.);   // 10 mA at any current, measured
            const Out x = sim(c, 500), e = sim({lim, 0, 0, 20.0, from, to, true, -1}, 400);
            n++; fast += x.doneMs > 0 && x.doneMs < e.doneMs + 6;
            CHECK(x.doneMs > 0 && x.tripMs < 0 && x.overMv < 40);
        }
        printf("loads with the output on: %d of %d as fast as with nothing on the posts\n", fast, n);
        CHECK(fast * 100 >= n * 85);
        for (uint32_t sd = 1; sd <= 3; sd++) for (double lim : {300., 1000., 3000.}) for (double cd : {330., 1000., 4700.}) for (double ld : {0., 0.3}) for (uint32_t from : {20u, 1000u, 5000u}) {
            noiseMv = 17; seed0 = sd * 7919u; Case c = {lim, cd, 0, 20.0, from, 9200, true, -1, 0.03}; c.sinkMa = from > 20u ? lim * ld : 0;
            const Out x = sim(c, 300 + 9 * cd * 1e-3 * 9200 / lim);
            CHECK(x.doneMs > 0 && x.tripMs < 0 && x.overMv < 90 && x.peakMa - c.sinkMa < 0.125 * (cd + 47) + 60);   // 120 V/s and not more
        }
        noFold = false; noiseMv = 1; seed0 = 1;
    }
    // a load just under the limit must reach the set voltage: the ramp may not rest there
    for (double lim : {1., 5., 20., 100., 1000.}) for (double pct : {70., 76., 80., 90., 97.}) {
        const Out r = sim({lim, 0, 8.0 / (lim / 1000 * pct / 100), 3.0, 300, 8000, true, -1}, lim < 10. ? 6000 : 1500);
        printf("load %2.0f %% of a %4.0f mA limit: 8 V at %.0f ms\n", pct, lim, r.doneMs);
        CHECK(r.doneMs > 0 && r.tripMs < 0);
    }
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
        for (uint32_t to : {5010u, 5100u, 6000u, 8000u, 15000u}) {
            easeA = 0; const Out p = sim({3000, 0, 0, kp, 5000, to, true, -1}, 80);
            printf("kp %.1f 5 V to %lu mV: 63 %% / done at %.2f / %.1f ms before; eased by", kp, (unsigned long)to, p.t63Ms, p.doneMs);
            for (uint32_t e : {70u, 90u, 110u, 140u}) { easeA = e; const Out g = sim({3000, 0, 0, kp, 5000, to, true, -1}, 80); printf("  %lu: %.2f / %.1f, over %.1f mV", (unsigned long)e, g.t63Ms, g.doneMs, g.overMv); }
            printf("\n"); easeA = CFG_RAMP_EASE_Q4;
        }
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
