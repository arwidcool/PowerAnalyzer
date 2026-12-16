/* finehold_test.cpp - host test of board/FineHold.h (F20) on a model of the range comparators, LOW and MID together.
 * Trip points and zero-load current over OUT+: BetterSPICE, board as built with jobs 1 to 6 (2026-12-16). 1 ms steps, one
 * reading every 2 ms. The hardware trip is modelled as: held and the current over the limit. Every range change is
 * checked: never LOW to HIGH or HIGH to LOW in one step of the firmware. */
#include <stdio.h>
#include <stdlib.h>

#include "board/FineHold.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

struct Pt { double v; int up, dn, zl; };   /* LOW trip up and down, zero-load current, uA */
static const Pt kPt[] = {{1.4, 451, 378, 8}, {3., 381, 330, 20}, {5., 235, 161, 33}, {10., 205, 131, 63}, {15., 175, 101, 94}};
static const int kMidUp = 30000, kMidDn = 27000;
enum { L, M, H };

struct Sim {
    FineHold lo{{CFG_FINE_LOW_UA, CFG_FINE_LOW_SUM_UA, CFG_FINE_LOW_SPREAD_UA, CFG_FINE_LOW_SETTLE_MS}};
    FineHold mi{{CFG_FINE_MID_UA, CFG_FINE_MID_SUM_UA, CFG_FINE_MID_SPREAD_UA, CFG_FINE_MID_SETTLE_MS}};
    Pt       p;
    uint32_t t = 1000u;
    int      cmp = L, held = -1;   /* held: -1 none, L, M */
    bool     ok = true, moving = false, stall = false;
    uint16_t target = 100u;
    int      noise = 0, engages = 0, releases = 0, maxL = 0, maxM = 0, sinceHi = 0, backMs = -1;
    explicit Sim(const Pt &q) : p(q) {}
    int range() const { return held >= 0 ? held : cmp; }
    void one(FineHold &f, int r, FineHold::In in)
    {
        in.coarser = range() == r + 1; in.held = held == r; in.cmpFine = cmp <= r; in.zeroUa = p.zl;
        const int before = range();
        const FineHold::Out o = f.step(in);
        if (o == FineHold::Out::Engage) {
            held = r; engages++;
            CHECK(before - r == 1, "skipped a range: %d to %d", before, r);
            if (r == L) mi.replaced();
        }
        if (o == FineHold::Out::Release) { if (held == r) held = -1; releases++; }
    }
    void run(int ua, int ms, int ua2 = -1, int period = 0, int on = 0)
    {
        for (int k = 0; k < ms; k++, t++) {
            const int i = (period && k % period < on) ? ua2 : ua;
            if (i > kMidUp) cmp = H;
            else if (i > p.up) { if (cmp == L || i < kMidDn) cmp = M; }
            else if (i < p.dn) cmp = L;
            else if (cmp == H) cmp = M;
            if (held == L && (i + p.zl > 575 || (lo.settled(t) && i > lo.limitUa(p.zl)))) held = -1;
            if (held == M && (i + p.zl > 58000 || (mi.settled(t) && i > mi.limitUa(p.zl)))) held = -1;
            if (held == L && i > maxL) maxL = i;
            if (held == M && i > maxM) maxM = i;
            FineHold::In in = {};
            in.nowMs = t; in.ok = ok; in.moving = moving; in.target = target; in.fresh = !stall && (t & 1u) == 0u;
            in.ua = i + (noise ? rand() % (2 * noise + 1) - noise : 0);
            if (!lo.on()) one(mi, M, in);
            if (!mi.on() || held == M) one(lo, L, in);
        }
    }
};

int main()
{
    for (const Pt &p : kPt) {
        Sim q(p);
        const int limL = q.lo.limitUa(p.zl), limM = q.mi.limitUa(p.zl);
        CHECK((limL + p.zl) * 200 <= 90000 && (limM + p.zl) * 2 <= 104000, "burden at %.1f V", p.v);
        for (int i = 10; i <= 60000; i = i < 600 ? i + 10 : i + 500) {
            Sim s(p);
            s.noise = 2;
            s.run(200000, 100);   /* from a high load down to i, then settled */
            s.run(i, 400);
            const int best = i < p.dn || i < limL * 9 / 10 - 4 ? L : i < kMidDn || i < limM * 9 / 10 - 4 ? M : H;
            CHECK(s.range() <= best, "%d uA at %.1f V: range %d, finest that fits %d", i, p.v, s.range(), best);
            if (i > p.up && i > limL * 9 / 10 + 4) CHECK(s.range() != L, "%d uA at %.1f V in LOW", i, p.v);
            if (i > limM * 9 / 10 + 4) CHECK(s.range() == H, "%d uA at %.1f V in MID", i, p.v);
            const int e = s.engages;
            s.run(i, 3000);
            const bool edge = abs(i - limL * 9 / 10) <= 4 || abs(i - limM * 9 / 10) <= 4;   /* noise decides when it enters */
            CHECK((s.engages == e || (edge && s.engages == e + 1)) && s.engages <= 2, "%d uA at %.1f V: %d holds, not steady", i, p.v, s.engages);
        }
        Sim r(p);   /* slow ramp up and down: never over a limit, the comparators have LOW back at the end */
        for (int i = 0; i <= 600; i += 2) r.run(i, 10);
        CHECK(r.range() != L, "ramp up at %.1f V still LOW", p.v);
        for (int i = 600; i <= 60000; i += 200) r.run(i, 10);
        CHECK(r.range() == H, "ramp up at %.1f V not HIGH", p.v);
        CHECK(r.maxL <= (limL > p.up ? limL : p.up) && r.maxM <= limM, "held up to %d / %d uA at %.1f V", r.maxL, r.maxM, p.v);
        for (int i = 60000; i >= 600; i -= 200) r.run(i, 10);
        for (int i = 600; i >= 0; i -= 2) r.run(i, 10);
        CHECK(r.range() == L && r.held < 0, "ramp down at %.1f V: comparators not back in charge", p.v);
        CHECK(r.engages <= 6, "ramp at %.1f V: %d holds", p.v, r.engages);
    }
    /* how fast it is back in the finest range after a pulse */
    for (int c = 0; c < 2; c++) {
        Sim a(kPt[3]);
        const int load = c ? 40000 : 300, want = c ? M : L;
        a.run(load, 2000); a.run(200000, 3);
        CHECK(a.range() == H && a.held < 0, "pulse not released");
        int ms = 0;
        while (a.range() != want && ms < 1000) { a.run(load, 1); ms++; }
        printf("  back in the finest range %d ms after a pulse, at %d uA\n", ms, load);
        CHECK(ms <= 30, "back after %d ms", ms);
    }
    Sim a(kPt[3]);
    a.run(300, 10); a.run(5000, 50); a.run(300, 100);
    CHECK(a.held == L, "300 uA at 10 V not held");
    a.target = 200u; a.moving = true; a.held = -1;   /* letGo() took the pins already */
    a.run(300, 5);
    CHECK(a.held < 0 && a.lo.why() == FineHold::Why::Setpoint, "setpoint move not seen");
    a.run(300, 200);
    CHECK(a.held < 0, "held while the setpoint moves");
    a.moving = false; a.run(300, 100);
    CHECK(a.held == L, "not held after the setpoint move");
    a.ok = false; a.run(300, 5);
    CHECK(a.held < 0, "held while not allowed");
    a.run(300, 1000);
    CHECK(a.held < 0, "engaged while not allowed");
    Sim z(kPt[3]);   /* the stream stalls: no reading, no hold */
    z.run(5000, 50); z.run(300, 100);
    CHECK(z.held == L, "stall test: not held first");
    z.stall = true; z.run(300, 20);
    CHECK(z.held < 0, "held without readings");
    /* a load that wakes every 30 ms: the rest time grows, so holds get rare */
    Sim b(kPt[3]);
    b.run(5000, 50); b.run(250, 60000, 10000, 30, 3);
    CHECK(b.engages <= 260, "pulsed load: %d holds in 60 s", b.engages);
    /* one that wakes every 5 s is held in between */
    Sim c(kPt[3]);
    c.run(5000, 50); c.run(250, 60000, 10000, 5000, 20);
    CHECK(c.engages >= 11 && c.engages <= 13, "slow wake: %d holds in 60 s", c.engages);
    /* a load that never settles is left to the comparators */
    Sim d(kPt[3]);
    d.run(5000, 50);
    for (int k = 0; k < 500; k++) d.run(k & 1 ? 180 : 320, 6);
    CHECK(d.engages == 0, "unsettled load held %d times", d.engages);

    printf(fails ? "FINEHOLD FAIL: %d\n" : "FINEHOLD PASS\n", fails);
    return fails != 0;
}
