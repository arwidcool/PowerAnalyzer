/* creep_test: board/CreepLogic.h in integers = the same units in double, over the whole range of OUT+, of steps and of dt.
 * Weights and times are the header's own (board/CreepFit.h), so a refit needs no change here. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "board/CreepLogic.h"
using namespace CreepLogic;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static const double LOG2E = 1.4426950408889634;
static double tau(uint32_t per) { return 1099511627776.0 / per * 1e-6; }
static double cv(uint8_t g, double v)
{
    switch (g) {
    case Square: return v * v / 10;
    case Root:   return v > 0 ? 10 * sqrt(v / 10) : 0;
    case Bend2:  return v > 0 ? 2 * -expm1(-v / 2) : v;
    case Bend3:  return v > 0 ? 3 * -expm1(-v / 3) : v;
    case Bend5:  return v > 0 ? 5 * -expm1(-v / 5) : v;
    default:     return v;
    }
}
static double mv(double d, double t, double s, double dt)
{
    const double b = -expm1(-dt / t), a = fabs(d) / s, k = 1 - b;
    double n;
    if (a > 40) { n = s * log((1 + k) / b); }
    else { const double e = exp(-a), g = -expm1(-a); n = fabs(d) - s * log1p(b * g * (1 + e) / (e * (2 - b * g))); }
    return d < 0 ? -(fabs(d) - n) : fabs(d) - n;
}
static double sg(double d, uint32_t perUv) { return 1 / (1 + exp(-d * 1e6 * perUv / 281474976710656.0 / LOG2E)); }
struct Ref {
    double l[kNL], c[kNC], a[kNA], y[kNP], p[kNP], t[kNT], b[kNB], n[kNB], m[kNM], last; double tick;
    void rest(double v)
    {
        for (int k = 0; k < kNL; k++) l[k] = cv(kLag[k].g, v);
        for (int k = 0; k < kNC; k++) c[k] = cv(kCreep[k].g, v);
        for (int k = 0; k < kNA; k++) a[k] = cv(kWorn[k].g, v);
        for (int k = 0; k < kNP; k++) { y[k] = v; p[k] = cv(kPlay[k].g, v); }
        for (int k = 0; k < kNT; k++) t[k] = sg(v - kTrap[k].vj * 1e-6, kTrap[k].perUv);
        for (int k = 0; k < kNB; k++) { b[k] = cv(kBent[k].g, v); n[k] = v; }
        for (int k = 0; k < kNM; k++) m[k] = 0;
        last = v; tick = 0;
    }
    double step(double v, double dt)   /* nA over the step */
    {
        double i = 0;
        tick += dt;
        if (tick >= 0.01 - 1e-12) {
            const double d = fabs(v - last); last = v;
            for (int k = 0; k < kNM; k++) { m[k] *= exp(-tick / tau(kMemPer[k])); if (d > 0.0030000001) m[k] += d; }
            tick = 0;
        }
        for (int k = 0; k < kNL; k++) { const double d = (cv(kLag[k].g, v) - l[k]) * -expm1(-dt / tau(kLag[k].per)); l[k] += d; i += d * kLag[k].w / 256; }
        for (int k = 0; k < kNC; k++) { const double d = mv(cv(kCreep[k].g, v) - c[k], tau(kCreep[k].per), kCreep[k].uv64 / 64e6, dt); c[k] += d; i += d * kCreep[k].w / 256; }
        for (int k = 0; k < kNA; k++) {
            const Pair &r = kPair[kWorn[k].pair]; const double d = (cv(kWorn[k].g, v) - a[k]) * -expm1(-dt / tau(kWorn[k].per)); a[k] += d;
            i += d * kWorn[k].w / 256 * (m[r.mem] / (m[r.mem] + r.aa * 1e-6) - 0.5);
        }
        for (int k = 0; k < kNP; k++) {
            const double r = kPlay[k].r / 64e6; y[k] = fmin(fmax(y[k], v - r), v + r); y[k] += (v - y[k]) * -expm1(-dt / tau(kPlay[k].perY));
            const double d = (cv(kPlay[k].g, y[k]) - p[k]) * -expm1(-dt / tau(kPlay[k].per)); p[k] += d; i += d * kPlay[k].w / 256;
        }
        for (int k = 0; k < kNT; k++) {
            const double s = sg(v - kTrap[k].vj * 1e-6, kTrap[k].perUv), ra = s / tau(kTrap[k].perC), kk = ra + (1 - s) / tau(kTrap[k].perE);
            const double d = (ra / kk - t[k]) * -expm1(-kk * dt); t[k] += d; i += d * 1073741824.0 * kTrap[k].w / 65536 / 64e6;
        }
        for (int k = 0; k < kNB; k++) {
            const Bent &s = kBent[k]; const double K = LOG2E * 140737488355328.0, d = cv(s.g, v) - b[k];
            const double E = (s.cu * v + s.cd * fabs(d)) * 1e6 / K + s.cs * 3.2e6 / K * fmin(fmax(d * 20, -1), 1) + s.cv * (n[k] - v) * 1e6 / K;
            const double x = d * -expm1(-exp(fmin(fmax(E, -12), 12)) / tau(s.per) * dt); b[k] += x; n[k] += (v - n[k]) * -expm1(-dt / tau(s.perV)); i += (s.sq ? x * (2 * b[k] - x) / 10 : x) * s.w / 256;
        }
        return i / dt;
    }
};

int main()
{
    srand(1);
    double worst = 0;
    for (int n = 0; n < 2000000; n++) {   /* one creep move: any distance 1 uV to 15.2 V, any unit, dt 0.2 to 50 ms */
        const Creep &u = kCreep[rand() % kNC];
        const double r = (rand() * 32768.0 + rand()) / (32768.0 * 32768.0);
        const int32_t d = (int32_t)(exp(log(64.0) + r * log(15.2e6)) * (rand() % 2 ? 1 : -1));
        const uint32_t dt = rand() % 4 ? 1000u + rand() % 100 : 200u + rand() % 49800;
        const double want = mv(d / 64e6, tau(u.per), u.uv64 / 64e6, dt * 1e-6) * 64e6, got = move(d, share(u.per, dt), u);
        const double err = fabs(got - want) - 2.0;   /* 1/64 uV is the last digit */
        if (err > 0 && err / fabs(want) > worst) { worst = err / fabs(want); if (worst > 2e-4) printf("  d %d s %.3f t %.3f dt %u want %.2f got %.0f\n", d, u.uv64 / 64e6, tau(u.per), dt, want, got); }
    }
    printf("one move: worst error %.1e of the move, past the last digit\n", worst);
    CHECK(worst < 6e-4, "one move %g", worst);   /* the most: a unit of over 60 s, more than 18.6 s away, over 0.2 ms. The whole model below is what counts */
    double cw = 0, sw = 0;
    for (int32_t uv = 0; uv < 16700000; uv += 37) { for (uint8_t g = 0; g < kCurves; g++) cw = fmax(cw, fabs(curve(g, uv) / 64.0 - cv(g, uv * 1e-6) * 1e6)); }
    for (int32_t uv = -16700000; uv < 16700000; uv += 37) { const Trap &t = kTrap[(uv & 0xFFFF) % kNT]; sw = fmax(sw, fabs(sigmoid(uv, t.perUv) / 1073741824.0 - sg(uv * 1e-6, t.perUv))); }
    printf("curves: worst %.2f uV; sigmoid worst %.1e\n", cw, sw);
    CHECK(cw < 0.5 && sw < 1e-7, "curves %g %g", cw, sw);
    double all = 0, late = 0, big = 0;
    for (int run = 0; run < 40; run++) {   /* random walks: steps, ramps of 1 V/ms, noise, gaps in the samples */
        Model m; Ref f; double v = (rand() % 1500) / 100.0, to = v; m.rest((int32_t)(v * 1e6)); f.rest((int32_t)(v * 1e6) * 1e-6);
        int left = 0, since = 0; const int hold = run % 4 == 0 ? 20000 : run % 4 == 1 ? 200 : 2000;
        for (int i = 0; i < 100000; i++) {
            if (left-- <= 0) { to = rand() % 8 == 0 ? 0.037 : (rand() % 1521) / 100.0; left = hold / 2 + rand() % hold; since = 0; }
            v = fabs(to - v) <= 1 ? to : v + (to > v ? 1 : -1); since++;
            const int32_t uv = (int32_t)(v * 1e6) + rand() % 201 - 100;
            const uint32_t dt = rand() % 500 == 0 ? 1000u + rand() % 49000 : 1000u + rand() % 40;
            const double q = (double)m.step(uv, dt) / dt, w = f.step(uv * 1e-6, dt * 1e-6), e = fabs(q - w);
            big = fmax(big, fabs(w)); all = fmax(all, e / (1 + fabs(w) / 1000)); if (since > 400) late = fmax(late, e);
        }
    }
    printf("whole model, 4 M steps: current up to %.0f nA; worst error %.2f nA + 1/1000, from 0.4 s after a step %.2f nA; state %u B\n", big, all, late, (unsigned)sizeof(Model));
    CHECK(all < 2 && late < 1, "whole model %g %g", all, late);
    {   /* a reset: the slow units come back, the rest starts at rest. Reset 10 s after 12 V to 3 V, compared from 5 s after it */
        Model m, b; m.rest(0); for (int i = 0; i < 400000; i++) m.step(i < 390000 ? 12000000 : 3000000, 1000u);
        Slow s; m.keep(s); b.rest(3000000); b.back(s); double e = 0;
        for (int i = 0; i < 20000; i++) { const double x = m.step(3000000, 1000u) / 1000.0, y = b.step(3000000, 1000u) / 1000.0; if (i > 5000) e = fmax(e, fabs(x - y)); }
        printf("after a reset: %u B kept, worst difference from 5 s after it %.1f nA\n", (unsigned)sizeof(Slow), e); CHECK(e < 5, "reset %g", e);
    }
    printf("creep_test: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
