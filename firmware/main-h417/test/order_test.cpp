// order_test.cpp - host test: board/SlotOrder.h, the CFG words Acq plans. A pretend DMA sends them from the ring while range
// changes, single reads, late passes and restarts come at random: every even frame is current, the rates are exact, the gaps
// are 4 and 6 us, and the order goes on unbroken over the ring's end and over 2^32 frames.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "board/SlotOrder.h"

namespace {
int g_bad;
void check(const char *n, bool ok, double v) { printf("  %-62s %12.3f %s\n", n, v, ok ? "ok" : "FAIL"); g_bad += ok ? 0 : 1; }

constexpr uint32_t kN = CFG_ACQ_RING, kMask = kN - 1u, kCycle = 2u * SlotOrder::kPairs;
constexpr uint16_t kWv = 0x3333u, kWi[3] = {0x2000u, 0x2111u, 0x2222u}, kAux = 0x4444u;
uint32_t s_r = 12345u;
uint32_t rnd(uint32_t n) { s_r ^= s_r << 13; s_r ^= s_r >> 17; s_r ^= s_r << 5; return s_r % n; }

struct Unit {   /* what Acq does with the plan */
    alignas(4) uint16_t ring[kN];
    SlotOrder::Plan s{};
    uint32_t        tx = 0u, ch = 0u;
    uint16_t        wi = kWi[0];
    void start(uint32_t at)   /* resetCounters(), probeCheck() */
    {
        memset(ring, 0x55, sizeof(ring));
        s    = {};
        tx   = at;
        s.to = tx + CFG_ACQ_FILL_GUARD;
        SlotOrder::fill(ring, s, tx, CFG_ACQ_FILL_NEAR, wi, kWv);
    }
    void step(uint32_t most) { SlotOrder::fill(ring, s, tx, most, wi, kWv); }
    void pass()   /* produce() */
    {
        for (uint32_t k = 0u; k < CFG_ACQ_FILL_AHEAD / CFG_ACQ_FILL_STEP; k++) {
            step(CFG_ACQ_FILL_STEP);
            if (!SlotOrder::before(s.to, tx + CFG_ACQ_FILL_AHEAD)) {
                break;
            }
        }
    }
    void range()   /* rangeChanged() */
    {
        ch = (ch + 1u + rnd(2u)) % 3u;
        wi = kWi[ch];
        if (SlotOrder::before(tx + CFG_ACQ_FILL_NEAR, s.to)) {
            s.to = tx + CFG_ACQ_FILL_NEAR;
        }
        for (uint32_t f = tx + CFG_ACQ_SWITCH_GUARD; SlotOrder::before(f, s.to); f++) {
            if (ring[f & kMask] >> 8 == 0x20u || ring[f & kMask] >> 8 == 0x21u || ring[f & kMask] >> 8 == 0x22u) {
                ring[f & kMask] = wi;
            }
        }
    }
    uint32_t single()   /* produce(): a 24 V read in an odd frame */
    {
        uint32_t f = tx + CFG_ACQ_FILL_GUARD;
        f += (f & 1u) == 0u ? 1u : 0u;
        ring[f & kMask] = kAux;
        return f;
    }
};
Unit u;

struct Seen {
    uint32_t n, volts, cur, even, wrong, gap4, gap6, gapOther, longest, broken, stale;
    uint32_t last, place;   /* frame of the last OUT+ sample; place in the order, kCycle = not known yet */
    bool     any;
};

/* One frame goes out. aux: a single read may be in it. */
void send(Seen &e, uint32_t &expect, bool &known)
{
    const uint32_t f = u.tx;
    const uint16_t w = u.ring[f & kMask];
    const bool     v = w == kWv, i = w == u.wi, aux = w == kAux;
    const bool     want = (f & 1u) != 0u && (SlotOrder::kVolt >> (expect >> 1) & 1u) != 0u;
    if (known) {
        e.broken += !aux && v != want ? 1u : 0u;
    }
    expect = expect + 1u == kCycle ? 0u : expect + 1u;
    e.n++;
    e.volts += v ? 1u : 0u;
    e.cur += i ? 1u : 0u;
    e.even += (f & 1u) == 0u && !i ? 1u : 0u;   /* an even frame that is not this range's current */
    e.wrong += !v && !i && !aux ? 1u : 0u;
    if (v) {
        if (e.any) {
            const uint32_t g = f - e.last;
            e.gap4 += g == 4u ? 1u : 0u;
            e.gap6 += g == 6u ? 1u : 0u;
            e.gapOther += g != 4u && g != 6u ? 1u : 0u;
            e.longest = g > e.longest ? g : e.longest;
        }
        e.last = f;
        e.any  = true;
    }
    u.tx++;
}

/* The place in the order of the next frame, from the plan itself. */
uint32_t placeNow() { return (u.tx - u.s.base) % kCycle; }

Seen run(uint32_t start, uint32_t frames, uint32_t ranges, uint32_t singles, uint32_t late, bool &same)
{
    u.start(start);
    while (u.tx != start + 2u * CFG_ACQ_FILL_GUARD) {
        u.tx++;   /* the frames before the first plan */
    }
    u.pass();
    Seen     e{};
    uint32_t expect = placeNow();
    bool     known  = true;
    same            = true;
    uint32_t next   = 1u;
    for (uint32_t k = 0u; k < frames; k++) {
        if (--next == 0u) {   /* a loop pass, 20 us to 3 ms after the last one */
            u.pass();
            next = 1u + rnd(3000u);
            same = same && placeNow() == expect;   /* the base stays on the same order */
            if (late != 0u && k > kN && rnd(late) == 0u) {   /* the first lap has none before it */
                next = 5000u;   /* too late: frames go out with the plan of the last lap */
            }
        }
        if (ranges != 0u && rnd(ranges) == 0u) {
            u.range();
            /* the two frames on their way keep the old range */
            for (uint32_t q = 0u; q < CFG_ACQ_SWITCH_GUARD; q++) {
                u.tx++;
                expect = expect + 1u == kCycle ? 0u : expect + 1u;
            }
            u.pass();   /* SW_Handler, one step after the other until the plan is 4096 ahead again */
            e.any = false;
        }
        if (singles != 0u && rnd(singles) == 0u) {
            (void)u.single();
        }
        send(e, expect, known);
    }
    return e;
}
}  // namespace

int main()
{
    static_assert(CFG_ACQ_FIVE, "1 MSPS build");
    bool same = false;
    uint32_t evenBits = 0u;
    for (uint32_t k = 0u; k < SlotOrder::kPairs; k++) { evenBits += SlotOrder::kVolt >> k & 1u; }
    check("OUT+ frames in 50", evenBits == 10u && SlotOrder::kPairs == 25u, evenBits);

    const uint32_t laps = 10u * kN;
    Seen e = run(0u, 1000000u, 0u, 0u, 0u, same);   /* 61 laps, one second */
    check("one second: OUT+ samples", e.volts == 200000u, e.volts);
    check("one second: current samples", e.cur == 800000u, e.cur);
    check("even frames not current", e.even == 0u, e.even);
    check("words of neither", e.wrong == 0u, e.wrong);
    check("gaps of 4 us, 6 us as many", e.gap4 + 1u >= e.gap6 && e.gap6 + 1u >= e.gap4, e.gap4);
    check("other gaps", e.gapOther == 0u, e.gapOther);
    check("breaks of the order over 61 ring ends", e.broken == 0u && same, e.broken);

    e = run(0xFFFFFFFFu - 3u * kN + 7u, 100u * 1000u, 0u, 0u, 0u, same);   /* over 2^32 */
    check("over 2^32: breaks of the order", e.broken == 0u && same && e.gapOther == 0u, e.broken);
    check("over 2^32: OUT+ samples in 0.1 s", e.volts == 20000u && e.cur == 80000u, e.volts);
    check("over 2^32: even frames not current", e.even == 0u, e.even);
    e = run(0x7FFFFFFFu - 3u * kN + 7u, 100u * 1000u, 0u, 0u, 0u, same);
    check("over 2^31: breaks of the order", e.broken == 0u && same && e.gapOther == 0u && e.even == 0u, e.broken);

    uint32_t broken = 0u, even = 0u, other = 0u, wrong = 0u;
    bool     all = true;
    for (uint32_t k = 0u; k < 300u; k++) {   /* a range change every 0.5 ms on average, also close together */
        e = run(k < 100u ? 0u - rnd(4u * kN) : s_r, laps / 3u, 500u, 0u, 0u, same);
        broken += e.broken; even += e.even; other += e.gapOther; wrong += e.wrong; all = all && same;
    }
    check("range changes, 300 runs: breaks of the order", broken == 0u && all, broken);
    check("range changes: even frames not this range's current", even == 0u, even);
    check("range changes: words of neither, other gaps", wrong == 0u && other == 0u, wrong + other);

    e = run(0u, laps, 0u, 5000u, 0u, same);   /* 24 V reads */
    check("single reads: breaks of the order after them", e.broken == 0u && same, e.broken);
    check("single reads: even frames not current", e.even == 0u, e.even);
    check("single reads: longest gap, us (the page's line: 12)", e.longest <= 12u && e.gapOther > 0u, e.longest);

    e = run(0u, laps, 0u, 0u, 5u, same);   /* loop passes over 4 ms late */
    check("late passes: they came", u.s.late > 0u, u.s.late);
    check("late passes: even frames not current", e.even == 0u && e.wrong == 0u, e.even);
    u.pass();
    const uint32_t from = placeNow();
    uint32_t expect = from;
    bool     known  = true;
    Seen     a{};
    for (uint32_t k = 0u; k < 3000u; k++) { send(a, expect, known); }
    check("late passes: the order is right again after them", a.broken == 0u && a.gapOther == 0u, a.broken);

    bool first = true;   /* a restart, at any frame */
    for (uint32_t k = 0u; k < 200u; k++) {
        const uint32_t at = k < 100u ? k : 0u - rnd(200u);
        e = run(at, 4u * kN, 0u, 0u, 0u, same);
        first = first && e.broken == 0u && e.even == 0u && e.gapOther == 0u && same;
    }
    check("restart at 200 frames: order, even frames, gaps", first, 0);

    uint32_t least = 99u;   /* Acq::outNewest(): 24 frames back hold 4 OUT+ samples */
    for (uint32_t f = 0u; f < kCycle; f++) {
        uint32_t n = 0u;
        for (uint32_t k = 0u; k < 6u * CFG_CC_VOLTS; k++) {
            const uint32_t q = (f + k) % kCycle;
            n += (q & 1u) != 0u && (SlotOrder::kVolt >> q / 2u & 1u) != 0u ? 1u : 0u;
        }
        least = n < least ? n : least;
    }
    check("CC: OUT+ samples in any 24 frames, least", least >= CFG_CC_VOLTS && SlotOrder::span(CFG_CC_VOLTS) <= 6u * CFG_CC_VOLTS, least);

    /* 1 mV of ripple at 1.096 to 1.108 MHz: how much of it is left in the mean of each 5 and 10 OUT+ readings in a row */
    const double pi = 3.14159265358979;
    double left5 = 0, left10 = 0, old5 = 0;
    for (double mhz = 1.096; mhz < 1.1081; mhz += 0.001) {
        double t[60], o[60];
        int    n = 0;
        for (uint32_t f = 0u; n < 60; f++) {
            if ((f & 1u) != 0u && (SlotOrder::kVolt >> f / 2u % SlotOrder::kPairs & 1u) != 0u) { t[n++] = f; }
        }
        for (int k = 0; k < 60; k++) { o[k] = 5 * k + (k & 1 ? 0 : 1) ; }   /* 1, 5, 11, 15: the order until 12-24 */
        auto left = [&](const double *x, int len) {
            double worst = 0;
            for (int k = 0; k < 20; k++) {
                double c = 0, s = 0;
                for (int q = 0; q < len; q++) { c += std::cos(2 * pi * mhz * x[k + q]); s += std::sin(2 * pi * mhz * x[k + q]); }
                worst = std::fmax(worst, std::sqrt(c * c + s * s) / len);
            }
            return worst;
        };
        left5 = std::fmax(left5, left(t, 5)); left10 = std::fmax(left10, left(t, 10)); old5 = std::fmax(old5, left(o, 10));
    }
    check("ripple left in 10 readings, order before (must be large)", old5 > 0.25, old5);
    check("ripple left in 10 readings, 50 us", left10 < 0.2, left10);
    check("ripple left in any 5 readings", left5 < 0.45, left5);
    printf("order_test %s\n", g_bad ? "FAIL" : "PASS");
    return g_bad ? 1 : 0;
}
