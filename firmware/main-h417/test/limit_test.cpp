// Host test: "At the limit" (board/LimitLogic.h) with the short guard, F22, the ramp and CcDamp's CC state on a model of the output.
// Model as in ramp_test.cpp with HW-26: two slow poles, CV loop (PI), CC loop, 47 uF. q13: under 0.6 V for 4 ms the current goes to
// 70 mA whatever the limit, with ripple. Not in it: the LDO's own limit, VPRE. The logic does not know which board it runs on.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <initializer_list>
#include "board/CcDamp.h"
#include "board/LimitLogic.h"
#include "board/ProtectLogic.h"
using namespace ProtectLogic;
using LimitLogic::Hold; using LimitLogic::Fold; using LimitLogic::Trip;
static int fails, runs;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static const double kMvPerCode = CFG_VSET_RAMP_UV_PER_MS / 1000.0 * CFG_VSET_RAMP_TICK_US / 1000.0 / CFG_VSET_RAMP_STEP_CODES;

struct Case {
    LimitLogic::Mode mode = Hold; bool q13 = false; uint32_t setMv = 5000; double limMa = 1000, ms = 1000;
    bool start = false;                        // the output ramps from 0, else it stands at the set voltage
    double shortR = 0, onMs = 50, offMs = 1e9; // the short
    double r = 0, cUf = 0, ccMa = 0, vf = 0, rs = 0.1, motR = 0, motJ = 0;   // resistor, capacitor, CC sink, LED or diode, motor
    double loadMs = 0;                         // the load is there from here on
    uint32_t delayMs = CFG_LIMOFF_MS; bool without = false; double kp = 3.0;   // without: the firmware as it is today
};
struct Out {
    double guardMs = -1, offMs = -1, upMs = -1, endMa = 0, endMv = 0, endW = 0, meanW = 0, joule = 0, joule100 = 0, overMv = -1e9; int folds = 0, shown = 0; bool folded = false;
    double minGapMs = 1e9; uint32_t hash = 2166136261u;
};
static Out sim(const Case &c)
{
    runs++;
    Out o; const double dt = 4e-6, kp = c.kp, ki = kp * 5000.0, C = CFG_OUT_CAP_UF * 1e-6;
    double vb = c.start ? 0.0 : c.setMv / 1000.0, y = vb, z = vb, vc = vb, emf = 0, i = 0, integ = 0, cc = 5;
    const uint16_t to = (uint16_t)(c.setMv / kMvPerCode + 0.5);
    uint16_t want = c.start ? 0 : to; VsetShape sh; sh.reset(want); uint16_t dac = want;
    RampRate rl; RampPark pk; ChargeWatch cw; FoldTrip g; g.reset(); PowerLimit pw; LimitLogic::Watch w; CcDamp damp; Mean<CFG_ILIM_AVG_SHIFT> mean;
    if (c.start) cw.start(0, 0);
    uint32_t setMa = (uint32_t)c.limMa, lim = setMa, held = 0, seed = 1, low = 0, rateT = 0; double foldT = -1e9; bool was = false, on1 = false, shown = false;   // on1: folded once, the short still there
    uint32_t full = (uint32_t)(CFG_VSET_RAMP_STEP_CODES * c.limMa * CFG_VSET_RAMP_LIMIT_PCT * 10.0 / (CFG_OUT_CAP_UF * (CFG_VSET_RAMP_UV_PER_MS / 1000.0)));
    full = full > CFG_VSET_RAMP_STEP_CODES ? CFG_VSET_RAMP_STEP_CODES : full < 1 ? 1 : full;
    const uint32_t below = c.setMv > CFG_CC_OUT_UNDER_MV ? ((c.setMv - CFG_CC_OUT_UNDER_MV) * CFG_CC_CODE16_MV_Q10) >> 10 : 0;
    const uint32_t end = (uint32_t)(c.ms * 250), tail = end > 125000 ? end - 125000 : 0;   // the last 0.5 s
    for (uint32_t n = 1; n < end; n++) {
        const uint32_t t = n * 4; const double tms = t / 1000.0;
        if (n % 25 == 0) {                                   // TIM2, 100 us
            if (!pk.on && want < to) { const uint32_t s = rl.step(full); want = (uint32_t)(to - want) > s ? (uint16_t)(want + s) : to; }
            if (!(dac == want && sh.settled(want))) dac = sh.update(want, true, 100);
        }
        if (n % 6 == 0) (void)damp.step((uint32_t)(vb * 1000 * CFG_CC_CODE16_MV_Q10 / 1024), want == to ? below : held, 0, 0, 0);   // TIM5
        if (n % 25 == 0) {                                   // a pass of the main loop: Protect::foldSample
            seed = seed * 1103515245u + 12345u;
            const uint32_t mv = (uint32_t)(vb * 1000 + 1.0 + ((seed >> 16) % 3) - 1.0);
            mean.add((int32_t)(i * 1e6), 100); const uint32_t ma = (mean.ua() + 500u) / 1000u;
            uint32_t cap = LimitLogic::kNone;
            if (!c.without && c.mode != Hold) {
                const LimitLogic::In in = {damp.ticks() != 0, ma, lim, setMa, mv, c.setMv};
                if (w.sample(100, {c.mode, (uint16_t)c.delayMs}, in)) { o.offMs = tms; return o; }
                cap = w.capMa();
                if (w.folded() != shown) { shown = w.folded(); o.shown++; }   // what the screens and CURR:LIM:STAT? show
                CHECK(!on1 || w.folded());
                if (cap != LimitLogic::kNone && !was) { o.folds++; if (tms - foldT < o.minGapMs) o.minGapMs = tms - foldT; foldT = tms; }
                was = cap != LimitLogic::kNone; on1 = on1 || was;
                if (tms > c.offMs || c.vf > 0) on1 = false;
            }
            const uint32_t p = pw.sample(100, ma, mv, setMa, CFG_LDO_P_MAX_MW);
            cap = p < cap ? p : cap; lim = cap < setMa ? cap : setMa;
            const uint32_t b = (uint32_t)(mv / kMvPerCode);
            if (want < to) {
                if (t - rateT >= CFG_RAMP_RATE_US) {
                    rateT = t;
                    const bool near = rl.sample(ma, lim, mv, want > b ? (uint32_t)((want - b) * kMvPerCode) : 0u); const uint32_t top = b + (uint32_t)(CFG_RAMP_LEAD_MV / kMvPerCode), m = pk.mean(mv); const bool wasP = pk.on;
                    const bool park = pk.update(t, near && want >= (uint32_t)((m + CFG_RAMP_AHEAD_MV) / kMvPerCode), m);
                    held = pk.held ? ((m + CFG_RAMP_HELD_MV) * CFG_CC_CODE16_MV_Q10) >> 10 : 0;
                    if (!(park && wasP) && near && top < want) want = (uint16_t)top;
                }
            } else { rl.stop(); pk.stop(t); held = 0; }
            const bool chg = cw.update(t, mv, b + (uint32_t)(CFG_RAMP_DONE_MV / kMvPerCode) >= to);
            if (g.sample(t, chg && ma > lim ? lim : ma, lim)) { o.guardMs = tms; return o; }
            uint32_t h[3] = {mv, ma, lim}; for (uint32_t x : h) o.hash = (o.hash ^ x) * 16777619u;
        }
        y += (dac * kMvPerCode / 1000.0 - y) * dt / 3.3e-3; z += (y - z) * dt / 5.2e-3;
        const double e = z - vb, iWas = i;
        integ += ki * e * dt; integ = integ < 0 ? 0 : integ > 5 ? 5 : integ;
        i = kp * e + integ; i = i < 0 ? 0 : i > 5 ? 5 : i;
        low = c.q13 && vb < 0.6 ? low + 4 : 0;
        const bool q = low > 4000;
        cc += ((q ? 0.07 : lim / 1000.0) - iWas) * 18000.0 * dt; cc = cc < 0 ? 0 : cc > 5 ? 5 : cc;
        const double cp = q ? cc * (1 + 0.8 * sin(t * 6.2832 / 7000)) : cc;
        if (i > cp) { i = cp; integ = integ > cc ? cc : integ; }
        double G = 0, I = i > 0 ? i : (vb > 0 ? -0.009 : 0);
        const bool sh1 = c.shortR > 0 && tms > c.onMs && tms < c.offMs;
        if (sh1) G += 1 / c.shortR;
        if (tms >= c.loadMs) {
            if (c.r > 0) G += 1 / c.r;
            if (c.ccMa > 0) G += c.ccMa / 1000 * tanh(vb / 0.05) / (vb > 1e-4 ? vb : 1e-4);
            if (c.vf > 0 && vb > c.vf) { G += 1 / c.rs; I += c.vf / c.rs; }
            if (c.motR > 0) { G += 1 / c.motR; I += emf / c.motR; const double im = (vb - emf) / c.motR; emf += (im - c.limMa * 1e-4 * tanh(emf / 0.05)) / c.motJ * dt; }
        }
        if (c.cUf > 0) { G += 10; I += vc * 10; }            // 0.1 ohm
        vb = (vb + dt / C * I) / (1 + dt / C * G);
        if (c.cUf > 0) vc += (vb - vc) * 10 * dt / (c.cUf * 1e-6);
        const double mv = vb * 1000, d = (mv + 400 > 4800 ? 0.4 : 4.8 - vb) * i;
        o.meanW += d * dt; if (sh1 && tms < c.onMs + 100) o.joule100 += d * dt;
        if (n > tail) { o.endMa += i * 1000 / 125000; o.endMv += mv / 125000; o.endW += d / 125000; }
        if (mv - c.setMv > o.overMv) o.overMv = mv - c.setMv;
        const double from = c.offMs < 1e8 ? c.offMs : 0;
        if (tms > from) { if (fabs(mv - c.setMv) > 0.01 * c.setMv + 5) o.upMs = -1; else if (o.upMs < 0) o.upMs = tms - from; }
    }
    o.joule = o.meanW; o.meanW /= c.ms / 1000; o.folded = w.folded();
    return o;
}
static const char *kM[] = {"hold", "fold", "trip"};

int main()
{
    // the saved byte
    for (uint32_t b = 0; b < 256; b++) {
        const LimitLogic::Set s = LimitLogic::unpack((uint8_t)b), a = LimitLogic::unpack(LimitLogic::pack(s));
        CHECK(s.mode < LimitLogic::kModes && s.ms >= CFG_LIMOFF_MIN_MS && s.ms <= CFG_LIMOFF_MAX_MS && a.mode == s.mode && a.ms == s.ms);
    }
    for (uint32_t ms = 0; ms < 12000; ms++) {
        const uint32_t n = LimitLogic::nearMs(ms);
        CHECK(LimitLogic::unpack(LimitLogic::pack({Trip, (uint16_t)n})).ms == n && LimitLogic::nearMs(n) == n);
        CHECK(ms < 1 || ms > 10000 || fabs((double)n - ms) <= 0.5 * n);
    }
    CHECK(LimitLogic::unpack(0).mode == Hold && LimitLogic::unpack(0).ms == 100 && LimitLogic::nearMs(96) == 100 && LimitLogic::nearMs(34) == 30);

    // 1. a short on a running output, held for 2.5 s, then taken away
    for (bool q : {false, true}) for (LimitLogic::Mode m : {Hold, Fold}) for (uint32_t v : {1000u, 3300u, 5000u, 12000u, 15000u})
    for (double lim : {20., 50., 100., 300., 1000., 3000.}) for (double rs : {0.05, 1.0}) {
        Case c; c.mode = m; c.q13 = q; c.setMv = v; c.limMa = lim; c.shortR = rs; c.ms = 2550;
        const Out a = sim(c); Case t = c; t.without = true; const Out was = sim(t);
        if (m == Hold) CHECK(a.hash == was.hash && a.guardMs == was.guardMs && a.endMa == was.endMa);   // Hold = the firmware of today, reading for reading
        c.ms = 3800; c.offMs = 2550; const Out b = sim(c);
        const bool folds = m == Fold && lim > 100 && v / 1000.0 / rs > lim / 1000;
        printf("%s %s %5.1f V %4.0f mA %.2f ohm: %s%6.1f mA %7.1f mV %5.2f W, mean %5.2f W, first 0.1 s %.2f J, folds %d; gone: back after %6.1f ms, over %.0f mV\n", q ? "Q13   " : "no Q13",
               kM[m], v / 1000.0, lim, rs, a.guardMs > 0 ? "GUARD " : "", a.endMa, a.endMv, a.endW, a.meanW, a.joule100, a.folds, b.upMs, b.overMv);
        if (q) {   // with Q13 nothing may be worse than today
            CHECK((a.guardMs > 0) == (was.guardMs > 0) && a.meanW <= was.meanW + 0.05);
            CHECK(was.guardMs > 0 || b.upMs > 0);
            continue;
        }
        CHECK(a.guardMs < 0 && b.guardMs < 0 && b.upMs > 0 && b.upMs < 1100 && b.overMv < 500 + 0.03 * v);
        CHECK(a.endW < 5.1);
        const double full = lim < v / rs ? lim : v / rs;
        if (m == Hold || !folds) CHECK(fabs(a.endMa - full) < 0.01 * full + 1 || (a.endW > 4.85 && a.endMa < full));
        if (a.folds > 0) CHECK(a.endMa < 100 + lim * 0.09 && a.meanW < 1.5 && a.minGapMs > 1000);
        if (rs < 0.1 && m == Fold && lim > 100) CHECK((a.folds == 3 || a.folds == 2) && a.shown == 1 && a.folded && b.shown == 2 && !b.folded);   // on once, off once
    }
    // 2. a short during the ramp, and one from the start
    for (bool q : {false, true}) for (LimitLogic::Mode m : {Hold, Fold}) for (uint32_t v : {1000u, 5000u, 15000u}) for (double lim : {20., 100., 1000., 3000.}) for (double at : {0., 4.}) {
        Case c; c.mode = m; c.q13 = q; c.setMv = v; c.limMa = lim; c.start = true; c.shortR = 0.05; c.onMs = at; c.offMs = 1500; c.ms = 4000;
        const Out a = sim(c); c.without = true; const Out was = sim(c);
        printf("%s %s %5.1f V %4.0f mA short at %.0f ms of the ramp: %s back after %.0f ms, folds %d, over %.0f mV\n", q ? "Q13   " : "no Q13", kM[m], v / 1000.0, lim, at, a.guardMs > 0 ? "GUARD" : "", a.upMs, a.folds, a.overMv);
        CHECK((a.guardMs > 0) == (was.guardMs > 0) && (q || a.guardMs < 0));
        CHECK(a.guardMs > 0 || (a.upMs > 0 && a.overMv < (q ? was.overMv + 1 : 500 + 0.03 * v)));   // this model's Q13 lets go with an overshoot, the board model does not
    }
    // 3. loads that must start, and never be taken for a short
    struct L { const char *name; Case c; };
    const auto mk = [](double r, double cUf, double cc, double vf, double motR, double motJ) { Case c; c.r = r; c.cUf = cUf; c.ccMa = cc; c.vf = vf; c.motR = motR; c.motJ = motJ; return c; };
    for (bool q : {false, true}) for (uint32_t v : {1000u, 3300u, 5000u, 12000u, 15000u}) for (double lim : {20., 120., 300., 1000., 3000.}) {
        const double hv = v / 1000.0, R = hv / (lim / 1000 * 0.9);
        const L loads[] = {{"1000 uF", mk(0, 1000, 0, 0, 0, 0)}, {"10 mF", mk(0, 10000, 0, 0, 0, 0)}, {"resistor 90 %", mk(R, 0, 0, 0, 0, 0)}, {"resistor 50 % + 1000 uF", mk(R * 1.8, 1000, 0, 0, 0, 0)},
                           {"CC sink 80 %", mk(0, 0, lim * 0.8, 0, 0, 0)}, {"CC sink 50 % + 1000 uF", mk(0, 1000, lim * 0.5, 0, 0, 0)}, {"LED string at 80 % of the voltage", mk(0, 0, 0, hv * 0.8, 0, 0)},
                           {"motor", mk(0, 0, 0, 0, 0.3 * hv / (lim / 1000), lim / 1000 * 0.3 / hv)}};
        for (const L &l : loads) {
            Case c = l.c; c.start = true; c.setMv = v; c.limMa = lim; c.q13 = q; c.ms = 700 + 2.3 * (c.cUf * 1e-6 * hv / (lim / 1000)) * 1000;
            if (q) c.ms += c.cUf * 1e-6 * 0.7 / 0.06 * 1000;
            if (c.ms > 4000) continue;                      // 10 mF at 20 mA: seconds, nothing new
            const Out h = sim(c); c.mode = Fold; const Out f = sim(c);
            const bool led = c.vf > 0;
            if (f.folds || h.guardMs > 0 || f.guardMs > 0 || (h.upMs < 0) != (f.upMs < 0) || (!led && f.upMs < 0) || q == false)
                printf("%s %4.1f V %4.0f mA %-34s hold: up at %5.0f ms, fold: up at %5.0f ms, folds %d%s%s\n", q ? "Q13   " : "no Q13", hv, lim, l.name, h.upMs, f.upMs, f.folds, h.guardMs > 0 ? " GUARD hold" : "", f.guardMs > 0 ? " GUARD fold" : "");
            CHECK((f.guardMs > 0) == (h.guardMs > 0) && (h.upMs < 0) == (f.upMs < 0));
            if (h.upMs > 0 || led) CHECK(f.folds == 0 && f.hash == h.hash);   // the same start as in Hold, reading for reading
            if (!q) CHECK(h.guardMs < 0 && (led || h.upMs > 0 || (v == 1000 && lim == 3000)));   // 1 V at 2 A and more is over 5 W in the LDO: F22
        }
    }
    // Q13 is off the board (HW-28), the ramp no longer has to be past 0.6 V in 4 ms: these loads start without it
    for (uint32_t v : {1000u, 3000u, 5000u, 12000u}) { Case c; c.start = true; c.q13 = false; c.setMv = v; c.limMa = 500; c.ccMa = 125; c.ms = 1000; CHECK(sim(c).upMs > 0); }
    { Case c; c.start = true; c.q13 = false; c.setMv = 3000; c.limMa = 2000; c.r = 3; c.ms = 1000; CHECK(sim(c).upMs > 0); c.setMv = 5000; c.r = 2.78; CHECK(sim(c).upMs > 0); }
    // 4. the load stays when the short goes: no latch-up. What pulls OUT+ down for good is tried once a second, never more
    for (bool q : {false, true}) for (double lim : {300., 1000., 3000.}) {
        Case c; c.mode = Fold; c.q13 = q; c.limMa = lim; c.shortR = 0.05; c.offMs = 1500; c.ms = 5000;
        Case r = c, k = c, cap = c; r.r = 5.0 / (lim / 1000 * 0.9); k.ccMa = lim * 0.8; cap.cUf = 10000; cap.ms = 6000;
        for (const Case &x : {r, k, cap}) {
            const Out o = sim(x);
            printf("%s limit %4.0f mA, short gone, %s stays: %s back after %.0f ms, folds %d\n", q ? "Q13   " : "no Q13", lim, x.r > 0 ? "resistor" : x.ccMa > 0 ? "CC sink" : "10 mF", o.guardMs > 0 ? "GUARD" : "", o.upMs, o.folds);
            Case hh = x; hh.mode = Hold; const Out h = sim(hh);
            CHECK(o.guardMs < 0 && (o.upMs > 0 || (q && h.upMs < 0)));   // Q13 itself may keep a load down, in Hold too
        }
        for (int j = 0; j < 4; j++) {
            Case h; h.mode = Fold; h.q13 = q; h.limMa = lim; h.ms = 4000; h.loadMs = 20;
            if (j < 2) { h.vf = j ? 0.9 : 0.6; h.rs = 0.15 / (lim / 1000); } else if (j == 2) h.ccMa = lim * 1.5; else h.r = 0.95 / (lim / 1000);
            const Out o = sim(h);
            printf("%s limit %4.0f mA, %s: folds %d in 4 s, shortest pause %.0f ms, mean %.2f W\n", q ? "Q13   " : "no Q13", lim, j == 0 ? "diode 0.6 V" : j == 1 ? "diode 0.9 V" : j == 2 ? "CC sink over the limit" : "resistor to 0.95 V", o.folds, o.minGapMs, o.meanW);
            CHECK(o.guardMs < 0 && o.folds <= 4 && o.minGapMs > 1000 - 1 && o.shown <= 1);
        }
    }
    // 5. turn off
    for (bool q : {false, true}) for (uint32_t v : {1000u, 5000u, 15000u}) for (double lim : {100., 1000., 3000.}) for (uint32_t d : {1u, 10u, 100u, 1000u}) for (double rs : {0.05, 1.0}) {
        if (v / rs <= lim) continue;
        Case c; c.mode = Trip; c.q13 = q; c.setMv = v; c.limMa = lim; c.delayMs = d; c.shortR = rs; c.ms = 2000;
        const Out o = sim(c);
        if (d == 100 || o.offMs < 50 + d || o.offMs > 53 + d) printf("%s off: %4.1f V %4.0f mA %.2f ohm, delay %u ms: off %.1f ms after the short%s\n", q ? "Q13   " : "no Q13", v / 1000.0, lim, rs, d, o.offMs - 50, o.guardMs > 0 ? " GUARD" : "");
        CHECK(o.guardMs < 0 && o.offMs >= 50 + d && o.offMs <= 53 + d);
        c.start = true; c.onMs = 0; const Out s = sim(c);          // already there at the start
        CHECK(s.guardMs < 0 && s.offMs >= d && s.offMs < d + 200);
        if (s.offMs >= d + 60) printf("%s off: short from the start %4.1f V %4.0f mA delay %u: %.1f ms\n", q ? "Q13   " : "no Q13", v / 1000.0, lim, d, s.offMs);
    }
    for (double lim : {100., 1000., 3000.}) {   // no turn-off under the limit, a step to 90 % too
        Case c; c.mode = Trip; c.limMa = lim; c.r = 5.0 / (lim / 1000 * 0.9); c.loadMs = 100; c.ms = 3000; c.delayMs = 10;
        const Out o = sim(c); CHECK(o.offMs < 0 && o.guardMs < 0 && fabs(o.endMv - 5000) < 10);
        c.r = 5.0 / (lim / 1000 * 1.1); const Out p = sim(c); printf("off: a load of 110 %% at %.0f mA, delay 10 ms: off %.1f ms after it\n", lim, p.offMs - 100); CHECK(p.offMs > 110 && p.offMs < 140);   // 10 mA over: the current loop needs 27 ms to take the output
        c.loadMs = 0; c.start = true; c.r = 0; c.delayMs = 100;
        for (double cd : {1000., 10000.}) {
            c.cUf = cd; const Out s = sim(c);
            printf("off after 100 ms: start with %5.0f uF at %4.0f mA, 5 V: %s %.0f ms (full current: %.0f ms)\n", cd, lim, s.offMs > 0 ? "off at" : "up at", s.offMs > 0 ? s.offMs : s.upMs, cd * 1e-6 * 5 / (lim / 1000) * 1000);
            CHECK(cd * 5e-3 / (lim / 1000) > 80 || s.offMs < 0);
        }
    }
    printf("%d runs\n", runs);
    printf(fails ? "FAILED %d\n" : "ALL PASS\n", fails);
    return fails != 0;
}
