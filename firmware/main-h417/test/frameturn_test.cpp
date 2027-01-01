/* frameturn_test.cpp - board/FrameTurn.h on a model of the Ethernet DMA and of a DAC write each 100 us, steps of 20 ns. The model
 * goes by what the unit showed on 12-24: the transmit state is 3 for nearly all of a frame, 2 just before its end; DMA1 is held up
 * from there until the next fetch is over, and while a frame starts. How long each takes is a guess. The queueing is Eth.cpp's.
 * The same model with the rule that failed on the unit (start in state 2, wait in 3) must fail here too. */
#include <stdint.h>
#include <stdio.h>

#include <initializer_list>

#include "board/FrameTurn.h"

static int g_fail;
#define CHECK(c, ...) do { if (!(c)) { if (g_fail++ < 12) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t s_rnd = 1u;
static uint32_t rnd(uint32_t n) { s_rnd = s_rnd * 1664525u + 1013904223u; return (uint32_t)(((uint64_t)s_rnd * n) >> 32); }

enum class How : uint8_t { Off, Failed, Rest, Clock };

struct Case {
    const char *name;
    How         how;
    bool        fast;
    uint32_t    burst, len, gapUs;   /* up to so many frames at once, bytes (0 = any), pause between bursts */
    uint32_t    seenNs, backNs;      /* the end interrupt comes up to this late; the descriptor is written back this long after it is asked for */
    uint32_t    us0;                 /* micros() at the start */
};

struct Result { uint32_t writes, held, hit, longest, forced, frames, lost; double waitUs; FrameTurn f; };

static Result run(const Case &k, uint32_t us)
{
    constexpr int64_t kDt = 20, kNever = INT64_MAX;
    constexpr uint32_t kRing = 8u;
    Result     r{};
    FrameTurn  f;
    f.clear();
    bool     own[kRing] = {};
    uint32_t len[kRing] = {}, in = 0u, give = 0u, done = 0u, wait = 0u, hw = 0u, tps = 6u, left = 0u, held = 0u, again = 0u;
    int64_t  next = kNever, irq = kNever, back = kNever, burstAt = 0, writeAt = 50000, tryAt = kNever, asked = 0, endAt = -1, busyTo = -1;
    uint32_t backOf = 0u;
    bool     met = false;
    const bool all = k.how == How::Off || k.how == How::Failed;
    const auto now  = [&](int64_t t) { return k.us0 + (uint32_t)(t / 1000); };
    const auto ends = [&](int64_t t) {
        uint32_t n = 0u;
        while (n < f.out && !own[done]) { done = (done + 1u) % kRing; n++; }
        if (n != 0u) { f.ended(now(t), n); }
        return n;
    };
    const auto pass = [&](int64_t t) {   /* txGive() */
        if (wait == 0u || !(all || f.mayGive(tps, tryAt != kNever || endAt >= 0))) { return; }
        do {
            f.given(now(t), FrameTurn::wireUs(len[give], k.fast));
            own[give] = true;
            give      = (give + 1u) % kRing;
            wait--;
        } while (all && wait != 0u);
        if (tps == 6u && next == kNever) { next = t + 100; }   /* shows after 0.1 us. A kick while it works does nothing */
    };
    for (int64_t t = 0; t < (int64_t)us * 1000; t += kDt) {
        if (t >= back) { own[backOf] = false; back = kNever; }
        if (t >= next) {
            if (tps == 6u) {                 /* asked: fetch */
                tps  = own[hw] ? 1u : 6u;
                next = own[hw] ? t + 100 : kNever;
                busyTo = t + 100;
            } else if (tps == 1u) {
                if (own[hw] && !(back != kNever && backOf == hw)) {
                    tps    = 3u;
                    busyTo = t + 500 + rnd(2500u);
                    next   = t + (int64_t)((len[hw] < 60u ? 60u : len[hw]) + 12u) * (k.fast ? 80 : 800) + 400 + (int64_t)rnd(1500u);
                } else {
                    tps  = 6u;
                    next = kNever;
                }
            } else if (tps == 3u) {          /* the last bytes are out */
                tps  = 2u;
                next = t + 500 + rnd(1000u);
            } else {                         /* status, interrupt, next descriptor */
                r.frames++;
                busyTo = t + 600;
                irq    = irq == kNever ? t + (int64_t)rnd(k.seenNs + 1u) : irq;
                back   = t + k.backNs;
                backOf = hw;
                hw     = (hw + 1u) % kRing;
                tps    = 1u;
                next   = t + 300;
            }
        }
        const bool busy = t < busyTo;
        if (endAt >= 0) {   /* a write runs, the core sees nothing meanwhile */
            left += busy ? 1u : 0u;
            met  = left > 5u;   /* over 0.1 us */
            if (t >= endAt) {
                r.hit += met ? 1u : 0u;
                endAt = -1;
                (void)ends(t);
                pass(t);
            }
            continue;
        }
        if (t >= irq) {   /* ETH_IRQHandler */
            irq = kNever;
            const uint32_t n = ends(t);
            pass(t);
            const bool early = (n == 0u && f.out != 0u) || (wait != 0u && f.out == 0u && tryAt == kNever);
            if (early && again < CFG_ETH_AGAIN) { again++; irq = t + 300; } else { again = 0u; }
        }
        if (t >= burstAt) {
            static uint32_t sent;
            if (sent == 0u) { sent = 1u + rnd(k.burst); }
            if (wait + f.out < kRing && !own[in]) {
                len[in] = k.len ? k.len : 42u + rnd(1472u);
                in      = (in + 1u) % kRing;
                wait++;
                (void)ends(t);
                pass(t);
            }
            burstAt = --sent == 0u ? t + (int64_t)k.gapUs * 1000 : t + 2000 + rnd(9000u);
        }
        if (t % 200000 == 0) {   /* the main loop */
            (void)ends(t);
            pass(t);
            if (f.out != 0u && FrameTurn::rests(tps) && now(t) - f.startUs > CFG_ETH_REKICK_US && next == kNever) { r.lost++; next = t + 100; }
        }
        if (t >= writeAt) {
            writeAt += 100000 + (int64_t)rnd(2000);
            if (tryAt == kNever) { tryAt = asked = t; held = 0u; }
        }
        if (t >= tryAt) {
            (void)ends(t);
            const auto clock = [&] { return now(t); };
            const bool go = k.how == How::Off      ? true
                          : k.how == How::Failed ? tps == 2u || (FrameTurn::rests(tps) && f.out == 0u)
                                                 : f.writeMayStart(k.how == How::Rest ? FrameTurn::Rule::Rest : FrameTurn::Rule::Clock, clock, tps);
            if (go || held >= CFG_SLOT_HOLD_MAX) {
                r.forced += go ? 0u : 1u;
                r.writes++;
                r.held += held != 0u;
                r.longest = held > r.longest ? held : r.longest;
                r.waitUs += (double)(t - asked) / 1000.0;
                endAt = t + 1700;
                tryAt = kNever;
                left  = 0u;
            } else {
                held++;
                tryAt = t + 1000;
            }
        }
    }
    r.f = f;
    return r;
}

int main()
{
    const Case cases[] = {
        {"stream, off", How::Off, true, 6u, 1500u, 1400u, 2500u, 0u, 1000u},
        {"stream, the rule that failed", How::Failed, true, 6u, 1500u, 1400u, 2500u, 0u, 1000u},
        {"stream, one by one", How::Rest, true, 6u, 1500u, 1400u, 2500u, 0u, 1000u},
        {"stream, beside", How::Clock, true, 6u, 1500u, 1400u, 2500u, 0u, 1000u},
        {"line full, off", How::Off, true, 8u, 1500u, 10u, 2500u, 0u, 1000u},
        {"line full, one by one", How::Rest, true, 8u, 1500u, 10u, 2500u, 0u, 1000u},
        {"line full, beside", How::Clock, true, 8u, 1500u, 10u, 2500u, 0u, 1000u},
        {"any length, one by one", How::Rest, true, 8u, 0u, 100u, 2500u, 0u, 1000u},
        {"any length, beside", How::Clock, true, 8u, 0u, 100u, 2500u, 0u, 1000u},
        {"small ones, one by one", How::Rest, true, 8u, 60u, 20u, 2500u, 0u, 1000u},
        {"ends seen 60 us late, beside", How::Clock, true, 8u, 1500u, 500u, 60000u, 0u, 1000u},
        {"written back late, one by one", How::Rest, true, 8u, 1500u, 500u, 0u, 1500u, 1000u},
        {"written back late, beside", How::Clock, true, 8u, 1500u, 500u, 0u, 1500u, 1000u},
        {"10 Mbit/s, beside", How::Clock, false, 4u, 0u, 500u, 2500u, 0u, 1000u},
        {"micros() wraps, beside", How::Clock, true, 6u, 1500u, 300u, 2500u, 0u, 0xFFFFFFFFu - 1000000u},
    };
    for (const Case &k : cases) {
        const Result r = run(k, 4000000u);
        printf("  %-30s %6u writes, %6u frames, %5u met a start or end, %5u waited (%.1f us, %3u at most), forced %u, kicked again %u, end %d to %d us\n", k.name, r.writes, r.frames, r.hit,
               r.held, r.held ? r.waitUs / r.held : 0.0, r.longest, r.forced, r.lost, r.f.lo <= r.f.hi ? (int)r.f.lo : 0, r.f.lo <= r.f.hi ? (int)r.f.hi : 0);
        const bool good = k.how == How::Rest || k.how == How::Clock;
        CHECK(good ? r.hit == 0u && r.forced == 0u : r.hit > 100u, "%s: %u met, %u forced", k.name, r.hit, r.forced);
        CHECK(!good || (r.f.bin[0] == 0u && r.longest <= 130u), "%s: a frame ended before the time reckoned, or a write waited %u", k.name, r.longest);
        CHECK(r.frames > 1000u, "%s: %u frames sent", k.name, r.frames);
    }

    CHECK(FrameTurn::wireUs(1514u, true) == 122u && FrameTurn::wireUs(42u, true) == 5u && FrameTurn::wireUs(1514u, false) == 1220u, "wire times");
    for (uint32_t n = 0u; n <= 1536u; n++) {
        const uint32_t b = (n < 60u ? 60u : n) + 12u;
        CHECK(FrameTurn::wireUs(n, true) * 1000u <= b * 80u && FrameTurn::wireUs(n, false) * 1000u <= b * 800u, "%u bytes: over the real time", n);
    }
    FrameTurn f;
    f.clear();
    using R = FrameTurn::Rule;
    const auto at = [](uint32_t t) { return [t] { return t; }; };
    CHECK(f.writeMayStart(R::Rest, at(5u), 6u) && f.writeMayStart(R::Clock, at(5u), 0u) && !f.writeMayStart(R::Clock, at(5u), 1u) && f.mayGive(6u, false) && !f.mayGive(6u, true) && !f.mayGive(2u, false), "at rest");
    f.given(0xFFFFFFF0u, 100u);   /* ends at 84 */
    CHECK(!f.writeMayStart(R::Clock, at(0xFFFFFFF1u), 6u) && !f.writeMayStart(R::Clock, at(0xFFFFFFF9u), 3u) && f.writeMayStart(R::Clock, at(0xFFFFFFFAu), 3u), "the kick has not shown, the load");
    CHECK(f.writeMayStart(R::Clock, at(80u), 3u) && !f.writeMayStart(R::Clock, at(81u), 3u) && !f.writeMayStart(R::Clock, at(40u), 2u) && !f.writeMayStart(R::Rest, at(40u), 3u) && !f.mayGive(6u, false), "up to the end");
    f.given(20u, 100u);
    CHECK(!f.writeMayStart(R::Clock, at(40u), 3u), "two out: no end is known");
    f.ended(90u, 2u);
    CHECK(f.out == 0u && f.lo == INT32_MAX && f.ends == 2u, "two at once are not compared");
    CHECK(!f.writeMayStart(R::Rest, at(91u), 6u) && f.writeMayStart(R::Rest, at(92u), 6u) && f.writeMayStart(R::Rest, at(90u), 6u), "right after an end, once");
    f.given(20u, 60u);
    f.ended(90u, 1u);
    CHECK(f.writeMayStart(R::Rest, at(90u + 0x80000001u), 6u), "the first write 36 minutes after the last frame");
    f.given(1000u, 100u);
    f.ended(1100u, 1u);   /* the last frame for a long time: the cable is out, nobody asks. A write 40, 60 and 71 minutes later waited for nothing, 0.15 ms each */
    for (uint32_t min : {40u, 60u, 71u}) {
        FrameTurn g = f;
        CHECK(g.writeMayStart(R::Rest, at(1100u + min * 60000000u), 6u), "%u minutes after the last frame", min);
    }
    {
        FrameTurn g = f;
        CHECK(!g.writeMayStart(R::Rest, at(1101u), 6u) && g.writeMayStart(R::Rest, at(1102u), 6u), "and right after it as ever");
    }
    printf(g_fail ? "FRAMETURN FAIL: %d\n" : "FRAMETURN PASS\n", g_fail);
    return g_fail != 0;
}
