// Host test: battery emulation (board/BattLogic.h). Charge counting, the curve, and the resistance loop closed over a
// model of the output: VSET ramp -> the two slow poles of the fitted board (3.3 and 5.2 ms, S10-7) -> CV loop -> 47 uF + DUT.
#include <stdio.h>
#include <math.h>
#include <algorithm>
#include <complex>
#include <initializer_list>
#include "board/BattLogic.h"
#include "board/ProtectLogic.h"
using namespace BattLogic;
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static Pack pack(double vEmpty, double vFull, double ah, double res, double cut = 0)
{
    Pack p = {};
    for (int i = 0; i < 21; i++) p.uv[i] = (uint32_t)((vEmpty + (vFull - vEmpty) * i / 20) * 1e6 + 0.5);
    p.capUah = (uint32_t)(ah * 1e6 + 0.5); p.resUohm = (uint32_t)(res * 1e6 + 0.5); p.cutUv = (uint32_t)(cut * 1e6);
    p.speed = 1; p.curve = true;
    return p;
}

// ---------------------------------------------------------------- charge and curve
static void charge()
{
    for (double ah : {0.0001, 0.001, 0.22, 2.0, 100.0, 1000.0}) for (int speed : {1, 10, 100}) {
        Pack p = pack(3.0, 4.2, ah, 0); p.speed = (uint8_t)speed;
        Batt b; b.start(p, 100000000u);
        CHECK(b.soc() == 100000000u && b.setUv == 4200000u);
        b.start(p, 50000000u);
        CHECK(abs((int)b.soc() - 50000000) <= 2 && abs((int)b.setUv - 3600000) <= 2);
        // 10 % of the pack in uneven steps with pulses: the count must be the exact sum
        const double want = ah * 3600 * 0.1 / speed;                  // coulomb to draw
        const double ia = std::min(3.0, want / 5.0);
        double drawn = 0; uint32_t k = 0;
        for (; drawn < want && k < 20000000u; k++) {
            const uint32_t dt = 997u + k % 53u;
            const int64_t na = k % 50 == 0 ? (int64_t)(ia * 1e9) : (int64_t)(ia * 2e7);
            b.step(p, na, dt, 15000000u); drawn += na * 1e-9 * dt * 1e-6;
            if (ah >= 100 && k > 400000u) break;
        }
        const double used = drawn * speed / 3600;                    // Ah
        const double soc = 50 - used / ah * 100;
        printf("pack %8.4f Ah x%-3d: drew %.9f Ah, counted %.6f, SOC %.6f (exact %.6f)\n", ah, speed, used, b.usedUah() * 1e-6, b.soc() * 1e-6, soc);
        CHECK(fabs(b.usedUah() * 1e-6 - used) < 1.5e-6 + used * 1e-6);
        CHECK(fabs(b.soc() * 1e-6 - soc) < 1e-5);
    }
    // sleep current with noise larger than itself: 1 uA with +-3 uA of noise must not count up by the noise
    Pack p = pack(2.0, 3.0, 0.22, 0); Batt b; b.start(p, 100000000u);
    uint32_t seed = 1; double sum = 0;
    for (int k = 0; k < 3600000; k++) {
        seed = seed * 1664525u + 1013904223u;
        const int64_t na = 1000 + (int64_t)(seed >> 16) % 6001 - 3000;
        b.step(p, na, 1000, 15000000u); sum += na * 1e-9 * 1e-3 / 3600;
    }
    printf("1 h at 1 uA under 3 uA of noise: counted %.6f mAh, true %.6f\n", (double)b.used * 1024e-15 / 3.6, sum * 1e3);
    CHECK(fabs((double)b.used * 1024e-15 / 3.6 - sum * 1e3) < 2e-6);
    // the end: empty at 0 %, and at the cut-off voltage only after 0.1 s under it
    p = pack(3.0, 4.2, 0.0001, 0); b.start(p, 1000000u);
    for (int k = 0; k < 100000 && !b.empty(); k++) b.step(p, 100000000, 1000, 15000000u);
    CHECK(b.empty() && b.left == 0 && b.soc() == 0 && b.setUv == 3000000u);
    p = pack(3.0, 4.2, 1, 1.0, 3.5); b.start(p, 60000000u);          // 3.72 V, 1 A x 1 Ohm: 2.72
    int at = -1;
    for (int k = 0; k < 1000 && at < 0; k++) { b.step(p, k % 100 < 30 ? 1000000000 : 0, 1000, 15000000u); if (b.empty()) at = k; }
    CHECK(at < 0);                                                    // 30 ms pulses: not empty
    for (int k = 0; k < 1000 && at < 0; k++) { b.step(p, 1000000000, 1000, 15000000u); if (b.empty()) at = k; }
    printf("under the cut-off: empty after %d ms\n", at); CHECK(at >= 99 && at < 110);
    // limits: never under 0, never over the ceiling
    p = pack(3.0, 15.0, 1, 200); b.start(p, 100000000u);
    for (int k = 0; k < 5000; k++) CHECK(b.step(p, 3300000000ll, 1000, 12000000u) <= 12000000u);
    CHECK(b.setUv == 0u && b.dropUv <= 15000000u);
    b.start(p, 100000000u); CHECK(b.step(p, 0, 1000, 12000000u) == 12000000u);
    uint32_t c[21]; for (uint32_t &x : c) x = 3000000u; CHECK(curveOk(c, 15000000u)); c[7] = 2999999u; CHECK(!curveOk(c, 15000000u));
}

// ---------------------------------------------------------------- the loop, small signal
typedef std::complex<double> cd;
struct Margin { double gm, pm; bool ok; };
// L = R (sC + g) F H e^-sT with the sign of a real load: g > 0 resistor, g < 0 constant power
static cd loopL(double w, double r, double tau, double cF, double g, double T)
{
    const cd s(0, w);
    return r * (s * cF + g) / (1.0 + s * tau) / (1.0 + s * 3.3e-3) / (1.0 + s * 5.2e-3) * std::exp(-s * T);
}
// winding of 1 + L around 0 decides stability (L has no pole on the right); margins from the crossings
static Margin margin(double r, double tau, double cF, double g, double T)
{
    double gm = 1e9, pm = 180, wind = 0; cd was = 1.0 + loopL(1e-3, r, tau, cF, g, T), lw = loopL(1e-3, r, tau, cF, g, T);
    for (double w = 1e-3; w < 1e6; w *= 1.002) {
        const cd l = loopL(w, r, tau, cF, g, T), n = 1.0 + l;
        wind += std::arg(n / was); was = n;
        if (l.real() < 0 && l.imag() * lw.imag() < 0) gm = std::min(gm, 1.0 / std::abs(l.real()));
        if ((std::abs(l) - 1) * (std::abs(lw) - 1) < 0) pm = std::min(pm, 180 - std::abs(std::arg(l)) * 180 / 3.14159265);
        lw = l;
        if (std::abs(l) < 1e-6 && w > 1e4) break;
    }
    return {gm, pm, fabs(wind) < 1.0 && gm > 1.0};   // a real crossing under 1 with no winding does not come up here
}
static void smallSignal()
{
    // T: half a step of holding, half a step of averaging, one step of work = 2 steps; 3.0 ms with a late pass
    printf("\nResistance loop, C = %u uF. tau, then gain and phase margin; T = the delay from a sample to the DAC\n", (unsigned)CFG_BATT_C_UF);
    for (double r : {0.01, 0.05, 0.2, 1.0, 2.0, 5.0, 20.0, 100.0, 200.0}) {
        const double tau = tauUs((uint32_t)(r * 1e6)) * 1e-6;
        Margin w = {1e9, 180, true}, l = w; double gmin = 1e9;
        for (double T : {2.0e-3, 3.0e-3}) for (double cF : {47e-6, 147e-6, 1.047e-3, CFG_BATT_C_UF * 1e-6})
            for (double k : {-0.8, -0.3, 0.0, 0.3, 1.0}) {            // r x g: 1 = half the pack voltage is lost in it
                const Margin m = margin(r, tau, cF, k / r, T);
                Margin &x = T < 2.5e-3 ? w : l;
                x.gm = std::min(x.gm, m.gm); x.pm = std::min(x.pm, m.pm); x.ok = x.ok && m.ok;
            }
        for (double cF = 1e-3; cF < 1; cF *= 1.05) if (!margin(r, tau, cF, 0, 2.0e-3).ok) { gmin = cF; break; }
        printf("R %7.2f Ohm: tau %7.1f ms | T 2 ms: gain x%.1f, phase %3.0f deg | T 3 ms: x%.1f, %3.0f deg | rings on from %.0f uF\n",
               r, tau * 1e3, w.gm, w.pm, l.gm, l.pm, gmin * 1e6);
        CHECK(w.ok && l.ok && w.gm > 2.0 && w.pm > 45 && l.gm > 1.6 && l.pm > 30);
    }
    // without the rule: the same loop with the smallest tau
    const Margin bad = margin(5.0, CFG_BATT_TAU_MIN_US * 1e-6, CFG_BATT_C_UF * 1e-6, 0, 2e-3);
    printf("R 5 Ohm with tau 2 ms instead: %s\n", bad.ok ? "stable" : "oscillates");
    CHECK(!bad.ok);
}

// ---------------------------------------------------------------- the loop, large signal, this code in it
enum Load { Res, Cc, Cp };
struct Sim { double ripMv, endV, wantV, t63Ms, minV, maxI; };
static Sim run(double r, double cDut, Load type, double amps, double vOpen, double kp, uint32_t stepUs, bool rawTau = false)
{
    Pack p = pack(vOpen - 0.001, vOpen, 1000, r); Batt b; b.start(p, 100000000u);
    if (rawTau) b.tau = CFG_BATT_TAU_MIN_US;
    const double dt = 4e-6, ki = kp * 5000, tEnd = 0.15 + 14 * (b.tau * 1e-6 + r * (cDut + 47) * 1e-6);
    const double wantV = type == Res ? vOpen / (1 + r * amps / vOpen) : type == Cc ? vOpen - r * amps
                                     : (vOpen + sqrt(vOpen * vOpen - 4 * r * amps * vOpen)) / 2;   // amps x vOpen = the power
    double want = vOpen, y = vOpen, z = vOpen, vb = vOpen, vc = vOpen, integ = 0, i = 0, sum = 0; uint32_t n = 0;
    ProtectLogic::RampRate rate; double target = vOpen;
    const double tOn = 0.02; double lo = 1e9, hi = -1e9; Sim o = {0, 0, wantV, -1, 1e9, 0}; uint32_t seed = 7;
    uint32_t next = stepUs, tick = 0, last = 0;
    const long N = (long)(tEnd / dt);
    for (long k = 1; k < N; k++) {
        const double t = k * dt; const uint32_t us = (uint32_t)(k * 4);
        sum += i; n++;
        if (us >= next) {                                              // SourceMode::task: a pass late now and then
            seed = seed * 1103515245u + 12345u;
            target = b.step(p, (int64_t)(sum / n * 1e9), us - last, CFG_BATT_MAX_UV) * 1e-6;
            target = floor(target / 239e-6) * 239e-6;                  // DAC codes
            last = us; sum = 0; n = 0; next = us + stepUs + (seed >> 16) % (stepUs / 2u);
        }
        if (us - tick >= 100) {
            tick = us;
            const double st = target > want ? rate.step(CFG_VSET_RAMP_STEP_CODES) * 239e-6 : CFG_VSET_RAMP_STEP_CODES * 239e-6;
            if (target > want) want = std::min(target, want + st); else { want = std::max(target, want - st); rate.stop(); }
            if (target > want) rate.sample((uint32_t)(i * 1000), 3000, (uint32_t)(vb * 1000), want > vb ? (uint32_t)((want - vb) * 1000) : 0u);
        }
        y += (want - y) * dt / 3.3e-3; z += (y - z) * dt / 5.2e-3;
        const double e = z - vb;
        integ += ki * e * dt; integ = std::clamp(integ, 0.0, 3.0);
        i = std::clamp(kp * e + integ, 0.0, 3.0);                      // sources only, 3 A limit
        double out = 0;
        // constant power comes in over 20 ms: snapped on, this slow CV loop alone (kp 1 to 3, no battery) falls to 0 V under it
        if (t > tOn) out = type == Res ? vb * amps / vOpen : type == Cc ? (vb > 0.2 ? amps : 0) : std::min(1.0, (t - tOn) / 0.02) * amps * vOpen / std::max(vb, vOpen / 4);
        const double ic = cDut > 0 ? (vb - vc) / 0.1 : 0;
        if (cDut > 0) vc += ic * dt / (cDut * 1e-6);
        vb += (i - out - ic) * dt / 47e-6;
        if (vb < 0) vb = 0;
        if (o.t63Ms < 0 && t > tOn && z < vOpen - 0.632 * (vOpen - wantV))   // what the CV loop is told: without its own dip
            o.t63Ms = (t - tOn) * 1e3;
        o.minV = std::min(o.minV, vb); if (t > tOn) o.maxI = std::max(o.maxI, i);
        if (t > tEnd * 0.85) { lo = std::min(lo, vb); hi = std::max(hi, vb); }
    }
    o.ripMv = (hi - lo) * 1e3; o.endV = (hi + lo) / 2;
    return o;
}
static void largeSignal()
{
    static const char *const kT[3] = {"resistor", "constant current", "constant power"};
    printf("\nThe same with the firmware's own code, 239 uV codes, 1 V/ms ramp, 3 A limit\n");
    int cases = 0; double worst = 0;
    for (double r : {0.02, 0.1, 0.5, 2.0, 10.0, 50.0, 200.0}) for (double cDut : {0., 100., 1000., 4700.}) for (int type : {Res, Cc, Cp})
        for (double v : {3.7, 14.8}) for (double kp : {1., 3.}) for (uint32_t st : {1000u, 3000u}) {
            if (r > 20 && (kp > 1 || st > 1000u)) continue;
            // the worst load a pack like this can carry: 1/2 of its voltage lost in a resistor, 1/3 at constant current, 80 % of its top power
            const double amps = type == Cp ? std::min(2.4, 0.8 * v / 4 / r) : std::min(2.8, type == Res ? v / r : v / r / 3);   // 2.4 A x V: the current stays under the limit after the drop
            const Sim o = run(r, cDut, (Load)type, amps, v, kp, st);
            // rest ripple: under 3 codes of the DAC plus 0.1 % of the drop
            const double lim = 3 * 0.24 + (v - o.wantV) * 1.0;
            const bool ok = o.ripMv < lim && fabs(o.endV - o.wantV) < 0.004 + 0.01 * (v - o.wantV);
            cases++; worst = std::max(worst, o.ripMv);
            if (!ok || (kp == 1 && st == 1000u && v < 4 && type == Cc))
                printf("%s R %6.2f, C %4.0f uF, %s %.3f A at %.1f V, kp %.0f, step %u us: ends %.4f V (want %.4f), moves %.2f mV, 63 %% at %.1f ms\n",
                       ok ? "ok  " : "BAD ", r, cDut, kT[type], amps, v, kp, (unsigned)st, o.endV, o.wantV, o.ripMv, o.t63Ms);
            CHECK(ok);
        }
    printf("%d cases, largest movement at rest %.2f mV\n", cases, worst);
    const Sim bad = run(5, 4700, Cc, 0.2, 3.7, 1, 1000, true);
    printf("R 5 Ohm, 4700 uF, tau forced to 2 ms: moves %.1f mV\n", bad.ripMv);
    CHECK(bad.ripMv > 20);                                             // the model does show the oscillation the rule prevents
}

int main()
{
    charge();
    smallSignal();
    largeSignal();
    printf(fails ? "FAILED %d\n" : "BATT TEST PASS\n", fails);
    return fails != 0;
}
