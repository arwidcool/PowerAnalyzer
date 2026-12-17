// Host test for board/ProtectLogic.h. Build: see reports/F21-F22-supply-report.md
#include <stdio.h>
#include <initializer_list>
#include "board/ProtectLogic.h"
using namespace ProtectLogic;
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

// run samples every periodUs from t0 for durUs at ma; returns trip time (us from t0) or -1
static int run(FoldTrip &f, uint32_t &t, uint32_t periodUs, uint32_t durUs, uint32_t ma, uint32_t lim)
{
    uint32_t t0 = t;
    for (; t - t0 <= durUs; t += periodUs) if (f.sample(t, ma, lim)) { int r = (int)(t - t0); t += periodUs; return r; }
    return -1;
}
int main()
{
    // ISET law: 1 mA limit code -> back to about 1 mA
    for (uint32_t ma : {0u, 1u, 10u, 100u, 1000u, 3000u}) {
        uint32_t v = maForIsetCode(0), c;
        uint64_t iset = ((uint64_t)(CFG_CC_ZERO_UV + (uint64_t)ma * CFG_CC_UV_PER_MA)) * 1000000u / CFG_ISET_DIV_PPM;
        c = (uint32_t)(iset * 4096u / CFG_VREF_UV);
        v = maForIsetCode(c);
        printf("code %u -> %u mA (want %u)\n", c, v, ma);
        CHECK(v + 2u >= ma && v <= ma + 2u);
    }
    const int kSlow = (int)CFG_ILIM_TRIP_SLOW_US;
    // trip timing, 100 us and 250 us sampling
    for (uint32_t per : {100u, 250u}) {
        FoldTrip f; f.reset(); uint32_t t = 5000;
        int r = run(f, t, per, 8000, 67, 1);                       // small overload: 67 mA on a 1 mA limit
        printf("period %u: trip at %d us\n", per, r);
        CHECK(r >= kSlow && r < kSlow + (int)per);
        f.reset(); t = 5000;
        r = run(f, t, per, 8000, 502, 1);                          // over by more than 0.5 A: 1 ms
        CHECK(r >= 1000 && r < (int)(1000 + per));
        f.reset(); t = 5000;
        r = run(f, t, per, 8000, 501, 1);                          // just 0.5 A over: the long time
        CHECK(r >= kSlow && r < kSlow + (int)per);
        f.reset(); t = 5000;                                       // hard 0.5 ms, small 3 ms, then hard: 1 ms from there
        CHECK(run(f, t, per, 500, 3000, 50) == -1); CHECK(run(f, t, per, 3000, 190, 50) == -1);
        r = run(f, t, per, 8000, 3000, 50); CHECK(r >= 1000 && r < (int)(1000 + per));
        f.reset(); t = 5000;                                       // 26.92: spike, gap, 2 ms overshoot: no trip
        CHECK(run(f, t, per, 500, 3000, 50) == -1); CHECK(run(f, t, per, 4500, 9, 50) == -1); CHECK(run(f, t, per, 2000, 190, 50) == -1);
        CHECK(run(f, t, per, 5000, 50, 50) == -1);
        f.reset(); t = 5000;
        CHECK(run(f, t, per, 4000, 67, 1) == -1);                   // 4 ms spike
        CHECK(run(f, t, per, 2000, 5, 1) == -1);                    // back under: reset
        CHECK(run(f, t, per, 4000, 67, 1) == -1);                   // second 4 ms spike, no accumulation
        f.reset();
        CHECK(run(f, t, per, 5000, 16, 1) == -1);                   // margin 15 mA: 16 mA over 1 = at margin edge
        CHECK(run(f, t, per, 5000, 15, 1) == -1);                   // under the margin
        CHECK(run(f, t, per, 8000, 17, 1) >= kSlow);                 // just over: trips
    }
    // gap restarts the count
    { FoldTrip f; f.reset(); uint32_t t = 0; f.sample(t, 967, 1); t += 900; CHECK(!f.sample(t, 967, 1)); t += 1000; CHECK(!f.sample(t, 967, 1)); }
    // limit lowered: hold-off, then trips
    { FoldTrip f; f.reset(); uint32_t t = 0; CHECK(run(f, t, 250, 100, 500, 3000) == -1);
      int r = run(f, t, 250, 20000, 500, 100); printf("limit drop: trip at %d us\n", r); CHECK(r >= (int)CFG_ILIM_HOLDOFF_US + 1000 - 250); }
    // wrap of the microsecond counter
    { FoldTrip f; f.reset(); uint32_t t = 0xFFFFFC00u; int r = run(f, t, 250, 8000, 67, 1); CHECK(r >= kSlow && r < kSlow + 250); }
    // supply threshold with hysteresis
    { SupplyLow s = {}; CHECK(!s.update(24000)); CHECK(!s.update(17000)); CHECK(s.update(16999)); CHECK(s.update(17400));
      CHECK(s.update(17499)); CHECK(!s.update(17500)); CHECK(!s.update(17100)); CHECK(s.update(16000)); }
    // held-for debounce (PG_LMR 30 ms: a 9 ms tracking dip does not trip)
    { HeldFor h = {}; CHECK(!h.update(0, true, 30)); CHECK(!h.update(9, true, 30)); CHECK(!h.update(10, false, 30));
      CHECK(!h.update(11, true, 30)); CHECK(!h.update(40, true, 30)); CHECK(h.update(41, true, 30)); }
    // OVP envelope: follows a held OUT+ down, never up; no hold = 50 mV/ms
    { uint32_t e = 15000; for (uint32_t i = 0, o = 14980; i < 2000; i++, o -= o > 5 ? 5 : 0) { e = ovpEnvelope(e, 1, 0, o, true); CHECK(o <= e + CFG_OVP_MARGIN_MV); CHECK(e <= 15000); }
      CHECK(ovpEnvelope(5000, 1, 0, 9000, true) == 5000); CHECK(ovpEnvelope(5000, 10, 0, 5000, false) == 4500); CHECK(ovpEnvelope(5000, 1000, 3000, 2000, true) == 3000); }
    // self-test: S11 11.5a passes with K1 open, not with K1 closed; a dead buffer (reads 0) always fails
    { CHECK(5250u <= selfTestLimitUv(217500u, 1087u, true)); CHECK(5250u > selfTestLimitUv(217500u, 1087u, false));
      for (uint32_t a = 2501; a < 2000000u; a += 997u) CHECK(a > selfTestLimitUv(a, a / 200u, true)); }
    printf(fails ? "FAILED %d\n" : "ALL PASS\n", fails);
    return fails != 0;
}
