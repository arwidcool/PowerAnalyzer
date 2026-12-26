// DisturbLogic: integers against double, the state found within its time, steps and moving loads not, totals that start again
#include <initializer_list>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "board/DisturbLogic.h"
using namespace DisturbLogic;
static int s_bad;
#define CHECK(c, ...) do { if (!(c)) { s_bad++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static double rnd() { return rand() / (double)RAND_MAX; }
static double gauss() { return sqrt(-2 * log((rand() + 1) / (RAND_MAX + 1.0))) * cos(6.2831853 * rnd()); }
constexpr uint32_t kR = CFG_ACQ_FIVE ? 200000u : 400000u;   // OUT+ samples a second
constexpr double kCode = 2.5e6 / 65536;   // uV
struct Rig {
    Totals o{}, v{}, m1{}, m2{}; Logic l{}; double pul = 0; bool in2 = true;   // pul: uV on the current pin for each uV of the sawtooth on OUT+
    double ph = 0; uint32_t k = 0, next = 0, found = 0, gone = 0, foundAt = 0;
    void add(Totals &t, double uv, int ref) { int c = (int)lround(uv / kCode); if (c < 0) c = 0; if (c > 65535) c = 65535; const int64_t d = c - ref; t.n++; t.sum += d; t.sum2 += (uint64_t)(d * d); }
    // n OUT+ samples: level uV, noise, sawtooth on both pins, its frequency, step k: uV added at each multiple of every
    void run(uint32_t n, double lvl, double rms3, double rms4, double saw3, double saw4, double hz = 6780, double stepUv = 0, uint32_t every = 0) {
        for (uint32_t i = 0; i < n; i++, k++) {
            ph += hz / kR * (1 + .03 * gauss()); ph -= floor(ph); const double s = (ph - .5) * 3.4641;
            add(o, lvl + rms3 * gauss() + saw3 * s + (every && (k / every) & 1 ? stepUv : 0), 1000);
            add(in2 ? m2 : m1, 5e5 + 1000 * gauss() + (saw3 + pul * saw3) * s, 1000);
            if (k % (kR / 100) == 0) add(v, 1.4e6 + rms4 * gauss() + saw4 * s, 40000);
            if (k >= next) { next = k + kR * 6 / 10000 + rand() % (kR * 3 / 10000); const Event e = l.step(o, v, m1, m2); if (e == Event::Found) { found++; foundAt = k; } gone += e == Event::Gone; }
        }
    }
};
int main()
{
    double w = 0;
    for (int t = 0; t < 600; t++) {   // spread and rms against double
        Totals a{}, b; Rig r; const int n = 400 + rand() % 3600; const double rms = 500 + 2500 * rnd(); double s = 0, q = 0; a.n = 77; a.sum = -5; a.sum2 = 99; b = a;
        for (int i = 0; i < n; i++) { const int c = (int)lround(30000 + rms / kCode * gauss()); b.n++; b.sum += c - 3; b.sum2 += (uint64_t)((int64_t)(c - 3) * (c - 3)); s += c; q += (double)c * c; }
        const double x = sqrt(q / n - s / n * s / n) * kCode, y = rmsUv(spread(a, b), (uint32_t)n), e = fabs(y - x) / x; w = e > w ? e : w;
        CHECK(over(spread(a, b), (uint32_t)n, varOf((uint32_t)(x * .97))) && !over(spread(a, b), (uint32_t)n, varOf((uint32_t)(x * 1.03 + 1))), "limit at %.0f uV", x);
    }
    CHECK(w < .02, "rms off by %.2f %%", w * 100);
    { Rig r; r.run(kR * 20, 11800, 140, 500, 0, 0); CHECK(!r.found, "normal, output off"); r.run(kR * 20, 2.3e6, 420, 800, 0, 0); CHECK(!r.found, "normal, 15 V");
      const uint32_t at = r.k; r.run(kR * 5, 2.3e6, 420, 500, 1330, 1950); CHECK(r.found == 1 && r.foundAt - at < kR * 13 / 10, "later: %u after %u", r.found, r.foundAt - at);
      r.run(kR * 9, 2.3e6, 300, 500, 0, 0); CHECK(r.gone == 0 && r.l.on, "gone too early"); r.run(kR * 2, 2.3e6, 300, 500, 0, 0); CHECK(r.gone == 1 && !r.l.on, "not gone"); }
    { Rig r; r.run(kR * 2, 11800, 140, 500, 1330, 1950); CHECK(r.found == 1 && r.foundAt < kR * 107 / 100, "from the start: %u at %u", r.found, r.foundAt); }
    { Rig r; r.run(kR * 3, 5e5, 140, 500, 1330, 1950, 6780, 1e5, kR / 10); CHECK(r.found == 1, "in the state with a step every 0.1 s"); }
    { Rig r; r.run(kR * 20, 5e5, 140, 500, 0, 0, 6780, 1e5, kR / 200); CHECK(!r.found, "a step every 5 ms"); }
    { Rig r; r.run(kR * 20, 5e5, 140, 600, 1330, 0, 1000); CHECK(!r.found, "a load that moves OUT+ all the time, 24 V quiet"); }
    { Rig r; r.run(kR * 20, 5e5, 140, 600, 1330, 700, 6780); CHECK(!r.found, "the same with some of it on the 24 V input"); }
    { Rig r; r.run(kR * 20, 11800, 140, 2500, 0, 0); CHECK(!r.found, "24 V input alone"); }
    { Rig r; for (int i = 0; i < 100; i++) { r.run(kR / 2, 11800, 140, 500, 1330, 1950); r.o = {}; r.v = {}; } CHECK(!r.found, "totals start again every 0.5 s: no judgement"); r.run(kR * 5 / 4, 11800, 140, 500, 1330, 1950); CHECK(r.found == 1, "and found after that"); }
    for (int r2 = 0; r2 < 2; r2++) for (double hz : {1000., 2800., 6780.}) { Rig r; r.in2 = r2; r.pul = r2 ? 3 : 200; r.run(kR * 20, 6e5, 160, 600, 1700, 1950, hz); CHECK(!r.found, "a device that pulses at %.0f Hz", hz); r.pul = 0; const uint32_t at = r.k; r.run(kR * 3, 6e5, 160, 600, 1330, 1950); CHECK(r.found == 1 && r.foundAt - at < kR * 13 / 10, "the state after the pulsing device"); }
    { Rig r; for (int i = 0; i < 60; i++) { r.pul = 0; r.run(kR * 97 / 100, 6e5, 160, 600, 1330, 1950); r.pul = 30; r.run(kR / 50, 6e5, 160, 600, 1330, 1950); } CHECK(r.found == 1, "the state beside a device that pulses 20 ms a second: %u", r.found); }
    printf("disturb: rms within %.2f %%, state found in 1 s from the start and later, %s\n", w * 100, s_bad ? "FAIL" : "PASS");
    return s_bad != 0;
}
