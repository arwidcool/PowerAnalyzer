/*
 * board/DisturbLogic.h - finds the disturbed state of the board: about 6.8 kHz on every ADC pin, wrong LOW readings,
 * until a power cycle. Run log 26.113, 26.216, 26.307.
 *
 * What tells it from everything else [V] raw-13, raw-14, zcatch-1, zdist-1: OUT+ (IN3) has 1.26 to 1.42 mV rms at the pin
 * in EVERY millisecond, at any output voltage, against 0.12 to 0.40 mV normally. A voltage step or a load step gets there
 * too, but not in every millisecond of a second. A load that keeps OUT+ moving could, so the 24 V input (IN4) must show
 * it as well: 1.7 to 2.2 mV against 0.5 to 0.8.
 * It only looks: no sample and no reading is changed. Running totals in, integers, no division, no clock, no hardware:
 * test/disturb_test.cpp, and test/disturbraw.cpp on the raw records.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"
#include "pa_cold.h"

namespace DisturbLogic {

struct Totals {      /* since the stream started; may start again at 0 */
    uint32_t n;
    int64_t  sum;    /* of code - a fixed code */
    uint64_t sum2;   /* of its square */
};

enum class Event : uint8_t { None, Found, Gone };

/* rms at the pin to a variance in codes: (uV x 65536 / 2.5 V)^2 */
constexpr uint32_t varOf(uint32_t uv) { return (uint32_t)((uint64_t)uv * uv * 6872u / 10000000u); }

/* n^2 x variance of the samples between two totals */
inline uint64_t spread(const Totals &a, const Totals &b)
{
    const int64_t s = b.sum - a.sum;
    return (uint64_t)(b.n - a.n) * (b.sum2 - a.sum2) - (uint64_t)(s * s);
}

inline bool over(uint64_t sp, uint32_t n, uint32_t var) { return sp > (uint64_t)n * n * var; }

struct Logic {
    Totals   out, in24;       /* OUT+ at the last block, the 24 V input at the start of this run of bad blocks */
    uint32_t bad, good;       /* OUT+ samples in blocks without a break */
    uint64_t lastSp;          /* the last block: for the arg and the console */
    uint32_t lastN;
    bool     on;

    /* Any time, best every pass. A block is CFG_DISTURB_BLOCK samples of OUT+ or more. */
    Event step(const Totals &o, const Totals &v)
    {
        const uint32_t n = o.n - out.n;
        if (o.n < out.n || v.n < in24.n || n > CFG_DISTURB_BLOCK_MAX) {   /* totals started again, or a long pause */
            out  = o;
            in24 = v;
            bad  = 0u;
            return Event::None;
        }
        if (n < CFG_DISTURB_BLOCK) {
            return Event::None;
        }
        lastSp = spread(out, o);
        lastN  = n;
        out    = o;
        if (!over(lastSp, n, varOf(CFG_DISTURB_OUT_UV))) {   /* one quiet block: not in the state */
            bad  = 0u;
            in24 = v;
            good = good > 0xF0000000u ? good : good + n;
            if (on && good >= CFG_DISTURB_GONE_N) {
                on = false;
                return Event::Gone;
            }
            return Event::None;
        }
        if (over(lastSp, n, varOf(CFG_DISTURB_OUT_MAX_UV))) {
            return Event::None;   /* a step: hides the state, says nothing */
        }
        good = 0u;
        bad += n;
        const uint32_t m = v.n - in24.n;
        if (bad < CFG_DISTURB_FOUND_N || m < CFG_DISTURB_IN_MIN) {
            return Event::None;
        }
        const bool both = m <= CFG_DISTURB_BLOCK_MAX && over(spread(in24, v), m, varOf(CFG_DISTURB_IN_UV));
        bad  = 0u;
        in24 = v;
        if (!both || on) {
            return Event::None;
        }
        on = true;
        return Event::Found;
    }
};

/* The last block's rms at the pin, uV: 2 % up to 3 mV, coarse over it. For a message, not for a loop. */
PA_COLD_INL inline uint32_t rmsUv(uint64_t sp, uint32_t n)
{
    uint32_t nn = n * n;
    for (; (sp >> 20) != 0u; sp >>= 1) {
        nn >>= 1;
    }
    if (nn == 0u) {
        return 65535u;
    }
    const uint32_t v = (uint32_t)(sp << 11) / nn;   /* codes^2 x 2048 */
    uint32_t       r = 0u;
    const uint64_t t = (uint64_t)v * 1455u;         /* uV^2 x 2048 */
    for (uint32_t b = 1u << 15; b != 0u; b >>= 1) {
        const uint64_t q = (uint64_t)(r + b) * (r + b) * 2048u;
        r += q <= t ? b : 0u;
    }
    return r;
}

}  // namespace DisturbLogic
