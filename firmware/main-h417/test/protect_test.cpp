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
    {   /* VPRE at 14 V, output shorted at a 7 mA limit: PG low is explained until 250 uF x 14 V has gone, then it is a fault */
        VpreHigh h = {}; uint32_t t = 1000; for (; t < 1100; t++) CHECK(!h.explained(t, false, 14000, 1000, 250, 30, 5000));
        uint32_t n = 0; while (h.explained(t, true, 0, 7000, 250, 30, 5000)) { t++; n++; } CHECK(n > 495 && n < 505);
        h = {}; for (t = 0; t < 100; t++) h.explained(t, false, 5000, 0, 250, 30, 5000);
        CHECK(!h.explained(t, true, 5000, 100000, 250, 30, 5000));                 /* output did not fall: no excuse */
        h = {}; for (t = 0; t < 100; t++) h.explained(t, false, 5000, 0, 250, 30, 5000);
        n = 0; while (h.explained(t, true, 0, 0, 250, 30, 5000)) { t++; n++; } CHECK(n == 5000);   /* no load: 5 s at most */
        h = {}; for (t = 0; t < 100; t++) h.explained(t, false, 14000, 0, 250, 30, 5000);
        for (; t < 200; t++) h.explained(t, false, 5000, 0, 250, 30, 5000);
        CHECK(!h.explained(t, true, 5000, 0, 250, 30, 5000));                      /* an old height is forgotten */
    }
    {   /* the charge pump (Protect.cpp pumpWatch): no reading at 100 ms, then one that is low, taken at 51 ms. One measurement is not 2 ms of it */
        HeldFor h = {};
        CHECK(!h.update(100, true, 2));
        CHECK(!h.update(51, true, 2));
        CHECK(!h.update(52, true, 2));
        CHECK(h.update(53, true, 2));
        HeldFor w = {};   /* over the end of the count */
        CHECK(!w.update(0xFFFFFFFFu, true, 2)); CHECK(!w.update(0, true, 2)); CHECK(w.update(1, true, 2));
    }
    { HeldFor h = {}; CHECK(!h.update(0, true, 30)); CHECK(!h.update(9, true, 30)); CHECK(!h.update(10, false, 30));
      CHECK(!h.update(11, true, 30)); CHECK(!h.update(40, true, 30)); CHECK(h.update(41, true, 30)); }
    // OVP envelope: follows a held OUT+ down, never up; no hold = 50 mV/ms
    { uint32_t e = 15000; for (uint32_t i = 0, o = 14980; i < 2000; i++, o -= o > 5 ? 5 : 0) { e = ovpEnvelope(e, 1, 0, o, true); CHECK(o <= e + CFG_OVP_MARGIN_MV); CHECK(e <= 15000); }
      CHECK(ovpEnvelope(5000, 1, 0, 9000, true) == 5000); CHECK(ovpEnvelope(5000, 10, 0, 5000, false) == 4500); CHECK(ovpEnvelope(5000, 1000, 3000, 2000, true) == 3000); }
    // self-test: S11 11.5a passes with K1 open, not with K1 closed; a dead buffer (reads 0) always fails
    { CHECK(5250u <= selfTestLimitUv(217500u, 1087u, true)); CHECK(5250u > selfTestLimitUv(217500u, 1087u, false));
      for (uint32_t a = 2501; a < 2000000u; a += 997u) CHECK(a > selfTestLimitUv(a, a / 200u, true)); }
    // self-test with sense leads: a drop is no fault, a dead buffer is one at every voltage
    { const uint32_t mx = CFG_SENSE_MAX_DROP_MV * 125u;
      for (int32_t out = 500; out <= 15000; out += 100) {                  // mV at OUT+, / 8 at the tap
          const int32_t b = out * 125; const uint32_t lim = selfTestLimitUv((uint32_t)b, (uint32_t)b / 200u, false);
          CHECK(leadLook(b, b, lim, mx) == LeadLook::Near);
          for (int32_t drop = 80; drop <= 1000 && drop < out; drop += 20) {
              CHECK(leadLook(b - drop * 125, b, lim, mx) == LeadLook::Drop);
              CHECK(leadLook(b + drop * 125, b, lim, mx) == LeadLook::Bad);   // buffer reads low
          }
          CHECK(leadLook(b, 0, lim, mx) == LeadLook::Bad);                    // dead buffer, leads on
          CHECK(leadLook(b - 1100 * 125, b, lim, mx) == LeadLook::Bad);       // over the largest drop
      } }
    // F22: LDO power limit. Resistor, constant voltage and constant current loads, 100 us steps, set 3 A
    { auto sim = [](int kind, double x, double setV, uint32_t setMa, uint32_t ms, double *peakT, double *outV) {
          PowerLimit p; p.reset(); double i = 0, v = 0, e = 0; uint32_t cap = PowerLimit::kNone; if (peakT) *peakT = -1;
          for (uint32_t k = 0; k < ms * 10u; k++) {
              double lim = (cap < setMa ? cap : setMa) / 1000.0;
              if (kind == 0) { i = setV / x < lim ? setV / x : lim; v = i * x; }        // x ohm
              if (kind == 1) { i = setV > x ? lim : 0; v = setV > x ? x : setV; }          // held at x volt
              if (kind == 2) { i = x < lim ? x : lim; v = x < lim ? setV : 0.6; }           // draws x ampere
              cap = p.sample(100, (uint32_t)(i * 1000), (uint32_t)(v * 1000), setMa, CFG_LDO_P_MAX_MW);
              if (peakT && *peakT < 0 && cap != PowerLimit::kNone) *peakT = k / 10.0;
          }
          (void)e; if (outV) *outV = v; return i; };
      double t, v;
      for (double hold : {0.6, 1.0, 1.5, 2.0, 2.5, 3.0}) { double i = sim(1, hold, 10, 3000, 3000, &t, &v); double w = i * (4.8 - hold);
          printf("held at %.1f V: %.3f A, %.2f W, after %.0f ms\n", hold, i, w, t); CHECK(w < 5.05 && w > 4.9); CHECK(t > 20); }
      for (double hold : {3.2, 4.0, 5.0, 10.0}) { double i = sim(1, hold, 15, 3000, 3000, &t, nullptr); CHECK(i > 2.999 && t < 0); }
      for (double r = 0.2; r < 6; r += 0.05) { double i = sim(0, r, 15, 3000, 5000, nullptr, &v); double d = 4.8 - v < .4 ? .4 : 4.8 - v; CHECK(i * d < 5.05); }
      CHECK(sim(2, 2.9, 5, 3000, 3000, &t, nullptr) > 2.89 && t < 0);      // normal load, not touched
      // a start through 0 V at 3 A in 40 ms is not cut
      PowerLimit p; p.reset(); for (uint32_t k = 0; k < 400; k++) CHECK(p.sample(100, 3000, k * 12, 3000, CFG_LDO_P_MAX_MW) == PowerLimit::kNone);
      // load gone: the set limit is back. A lower set limit than the cap wins
      p.reset(); for (uint32_t k = 0; k < 5000; k++) p.sample(100, 1300, 1000, 1300, 3000); CHECK(p.capMa < 1300);
      for (uint32_t k = 0; k < 3000; k++) p.sample(100, 0, 1000, 3000, 3000); CHECK(p.capMa == PowerLimit::kNone);
      p.reset(); for (uint32_t k = 0; k < 9000; k++) CHECK(p.sample(100, 900, 1000, 900, CFG_LDO_P_MAX_MW) == PowerLimit::kNone); }
    printf(fails ? "FAILED %d\n" : "ALL PASS\n", fails);
    // limit events: every reading counts, chatter within CFG_LIMIT_GAP_US is one event
    {
        LimitCount c;
        c.sample(false, 100); CHECK(c.n() == 0 && c.us() == 0);
        c.sample(true, 100); CHECK(c.n() == 1 && c.us() == 100);
        c.sample(false, 400); c.sample(true, 100); CHECK(c.n() == 1 && c.us() == 200);
        c.sample(false, 600); c.sample(false, 600); c.sample(true, 100); CHECK(c.n() == 2 && c.us() == 300);
        c.sample(true, 5000000); CHECK(c.n() == 2 && c.us() == 300);          // no readings for 5 s: not known, not counted
        for (int i = 0; i < 100000000 / 1000; i++) c.sample(true, 1000);
        for (int i = 0; i < 5; i++) for (int k = 0; k < 1000000; k++) c.sample(true, 1000);
        CHECK(c.n() == 2 && c.us() == 300ull + 100000000ull + 5000000000ull);  // past 32 bits
    }
    return fails != 0;
}
