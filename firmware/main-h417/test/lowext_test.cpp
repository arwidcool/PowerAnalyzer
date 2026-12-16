/* lowext_test.cpp - host test of board/LowExtend.h (F20) on a model of the range comparators.
 * Trip points and zero-load current over OUT+: BetterSPICE, board as built with jobs 1 to 6 (2026-12-16). 1 ms steps,
 * one reading every 2 ms. The interrupt release is modelled as: LOW held and the raw sum over the limit. */
#include <stdio.h>
#include <stdlib.h>

#include "board/LowExtend.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

struct Pt { double v; int up, dn, zl; };
static const Pt kPt[] = {{1.4, 451, 378, 8}, {3., 381, 330, 20}, {5., 235, 161, 33}, {10., 205, 131, 63}, {15., 175, 101, 94}};

struct Sim {
    LowExtend l;
    Pt        p;
    uint32_t  t = 1000u;
    bool      cmpLow = true, held = false, ok = true, moving = false;
    uint16_t  target = 100u;
    int       noise = 0, engages = 0, releases = 0, maxHeld = 0;
    explicit Sim(const Pt &q) : p(q) {}
    bool low() const { return held || cmpLow; }
    void run(int ma, int ms, int ma2 = -1, int period = 0, int on = 0)
    {
        for (int k = 0; k < ms; k++, t++) {
            const int i = (period && k % period < on) ? ma2 : ma;
            if (cmpLow && i > p.up) cmpLow = false;
            if (!cmpLow && i < p.dn) cmpLow = true;
            if (held && l.on() && t - l.onMs() >= CFG_LOW_EXTEND_SETTLE_MS && i > LowExtend::limitUa(p.zl)) held = false;
            if (held && i + p.zl > 575) held = false;
            if (held && i > maxHeld) maxHeld = i;
            LowExtend::In in;
            in.nowMs = t; in.ok = ok; in.mid = !low(); in.held = held; in.cmpLow = cmpLow; in.moving = moving;
            in.target = target; in.fresh = (t & 1u) == 0u; in.ua = i + (noise ? rand() % (2 * noise + 1) - noise : 0); in.zeroUa = p.zl;
            const LowExtend::Out o = l.step(in);
            if (o == LowExtend::Out::Engage) { held = true; engages++; }
            if (o == LowExtend::Out::Release) { held = false; releases++; }
        }
    }
};

int main()
{
    /* the limit: 0.40 mA of load at every voltage until the 200 R would carry more than 0.45 mA in total */
    CHECK(LowExtend::limitUa(0) == 400 && LowExtend::limitUa(50) == 400 && LowExtend::limitUa(96) == 354, "limit");
    for (const Pt &p : kPt) {
        const int lim = LowExtend::limitUa(p.zl);
        CHECK((lim + p.zl) * 200 <= 90000, "burden %d uV at %.1f V", (lim + p.zl) * 200, p.v);
        for (int i = 10; i <= 600; i += 10) {
            Sim s(p);
            s.noise = 2;
            s.run(5000, 100);   /* from a high load down to i, then settled */
            s.run(i, 2000);
            const bool want = i < p.dn || i < lim * 85 / 100 - 4;
            if (want) CHECK(s.low(), "%d uA at %.1f V not in LOW", i, p.v);
            if (i > p.up && i > lim * 85 / 100 + 4) CHECK(!s.low(), "%d uA at %.1f V held in LOW", i, p.v);
            CHECK(s.engages <= 1 && s.releases <= 1, "%d uA at %.1f V: %d holds, not steady", i, p.v, s.engages);
        }
        /* slow ramp up and down: released at the limit, back once, never over it */
        Sim r(p);
        for (int i = 0; i <= 600; i += 2) r.run(i, 10);
        CHECK(!r.low(), "ramp up at %.1f V still LOW", p.v);
        CHECK(r.maxHeld <= lim, "held up to %d uA at %.1f V, limit %d", r.maxHeld, p.v, lim);
        for (int i = 600; i >= 0; i -= 2) r.run(i, 10);
        CHECK(r.low() && !r.held, "ramp down at %.1f V: comparators not back in charge", p.v);
        CHECK(r.engages <= 3, "ramp at %.1f V: %d holds", p.v, r.engages);
    }
    Sim a(kPt[3]);
    a.run(5000, 50); a.run(300, 100);
    CHECK(a.held, "300 uA at 10 V not held");
    a.run(10000, 2);
    CHECK(!a.held && a.l.why() == LowExtend::Why::Load, "load step not released");
    a.run(300, 1000);
    CHECK(a.held, "not held again after the step");
    a.target = 200u; a.moving = true; a.run(300, 5);
    CHECK(!a.held && a.l.why() == LowExtend::Why::Setpoint, "setpoint move not released");
    a.run(300, 200);
    CHECK(!a.held, "held while the setpoint moves");
    a.moving = false; a.run(300, 100);
    CHECK(a.held, "not held after the setpoint move");
    a.ok = false; a.run(300, 5);
    CHECK(!a.held, "held while not allowed");
    a.run(300, 1000);
    CHECK(!a.held, "engaged while not allowed");

    /* a load that wakes every 30 ms: the rest time grows, so holds get rare */
    Sim b(kPt[3]);
    b.run(5000, 50);
    b.run(250, 60000, 10000, 30, 3);
    CHECK(b.engages <= 40, "pulsed load: %d holds in 60 s", b.engages);
    /* one that wakes every 5 s is held in between */
    Sim c(kPt[3]);
    c.run(5000, 50);
    c.run(250, 60000, 10000, 5000, 20);
    CHECK(c.engages >= 11 && c.engages <= 13, "slow wake: %d holds in 60 s", c.engages);
    /* a load that never settles is left to the comparators */
    Sim d(kPt[3]);
    d.run(5000, 50);
    for (int k = 0; k < 500; k++) d.run(k & 1 ? 180 : 320, 6);
    CHECK(d.engages == 0, "unsettled load held %d times", d.engages);

    printf(fails ? "LOWEXT FAIL: %d\n" : "LOWEXT PASS\n", fails);
    return fails != 0;
}
