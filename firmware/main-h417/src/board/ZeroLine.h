/*
 * board/ZeroLine.h - LOW: level and slope of the board's own current over OUT+, from stops taken with K1 open.
 *
 * The own current keeps its shape over voltage but moves between starts by a level and a slope: 0 nA and 0 nA/V in the
 * runs of 12-22 04:58 to 12:05, +62 nA at 7 V and +5 nA/V in all runs after 12:17 [V] 26.355. With K1 open nothing
 * reaches the posts, so what is left there after the zero table and the capacitor model is the board's own [V] 26.356.
 * Only subtracted. Integers, no hardware: test/zeroline_test.cpp.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"
#include "pa_cold.h"

namespace ZeroLine {

struct Line { int32_t a, b; };   /* a: nA x 256 at CFG_ZSWEEP_MID_MV. b: nA per V x 256 */

struct Stops {
    int32_t  na[CFG_ZSWEEP_N];
    uint16_t mv[CFG_ZSWEEP_N];
    uint16_t n;
};

inline void add(Stops &s, uint32_t mv, int32_t na)
{
    if (s.n < CFG_ZSWEEP_N) {
        s.mv[s.n] = (uint16_t)mv;
        s.na[s.n] = na > CFG_ZSWEEP_CLIP_NA ? CFG_ZSWEEP_CLIP_NA : (na < -CFG_ZSWEEP_CLIP_NA ? -CFG_ZSWEEP_CLIP_NA : na);
        s.n++;
    }
}

inline int32_t at(const Line &l, uint32_t mv)
{
    const int64_t t = (int64_t)l.a * 1000 + (int64_t)l.b * ((int32_t)mv - CFG_ZSWEEP_MID_MV);
    return (int32_t)((t + (t < 0 ? -128000 : 128000)) / 256000);
}

/* n lines: the mean of the n - 1 before and the new one */
inline Line mean(const Line &before, const Line &now, int32_t n)
{
    return n > 1 ? Line{before.a + (now.a - before.a) / n, before.b + (now.b - before.b) / n} : now;
}

/* Weighted least squares with a prior round 0; a stop more than CFG_ZSWEEP_HUBER_NA off the line counts less, so one
 * sudden offset (26.357) does not bend it. false: too few stops or too short a span, l unchanged.
 * quick: the first CFG_ZSWEEP_QUICK_N stops alone, with a tighter prior on the slope. */
PA_COLD_INL inline bool fit(const Stops &s, Line &l, bool quick = false)
{
    uint16_t lo = 0xFFFFu, hi = 0u;
    for (uint16_t i = 0u; i < s.n; i++) {
        lo = s.mv[i] < lo ? s.mv[i] : lo;
        hi = s.mv[i] > hi ? s.mv[i] : hi;
    }
    if (s.n < (quick ? CFG_ZSWEEP_QUICK_N : CFG_ZSWEEP_MIN_N) || hi - lo < CFG_ZSWEEP_MIN_SPAN_MV) {
        return false;
    }
    constexpr int32_t kU = 8;      /* mV per step of u: +-1000 over 0 to 15 V */
    constexpr int32_t kW = 1024;   /* weight 1.0: t0 x s2 stays under 2^63 with 16 stops */
    /* stop sd over prior sd, squared, x kW */
    constexpr int64_t kP0 = (int64_t)kW * CFG_ZSWEEP_SD_NA * CFG_ZSWEEP_SD_NA / (CFG_ZSWEEP_LEVEL_NA * CFG_ZSWEEP_LEVEL_NA);
    constexpr int64_t kP2 = (int64_t)kW * CFG_ZSWEEP_SD_NA * CFG_ZSWEEP_SD_NA * (1000 / kU) * (1000 / kU) /
                            (CFG_ZSWEEP_SLOPE_NA_V * CFG_ZSWEEP_SLOPE_NA_V);
    constexpr int64_t kP2Quick = (int64_t)kW * CFG_ZSWEEP_SD_NA * CFG_ZSWEEP_SD_NA * (1000 / kU) * (1000 / kU) /
                                 (CFG_ZSWEEP_QUICK_NA_V * CFG_ZSWEEP_QUICK_NA_V);
    Line r = {0, 0};
    for (uint8_t k = 0u; k < CFG_ZSWEEP_PASSES; k++) {
        int64_t s0 = kP0, s1 = 0, s2 = quick ? kP2Quick : kP2, t0 = 0, t1 = 0;
        for (uint16_t i = 0u; i < s.n; i++) {
            const int32_t e = s.na[i] - at(r, s.mv[i]), m = e < 0 ? -e : e;
            const int32_t w = k == 0u || m <= CFG_ZSWEEP_HUBER_NA ? kW : (kW * CFG_ZSWEEP_HUBER_NA + m / 2) / m;
            const int32_t u = ((int32_t)s.mv[i] - CFG_ZSWEEP_MID_MV) / kU;
            s0 += w;
            s1 += (int64_t)w * u;
            s2 += (int64_t)w * u * u;
            t0 += (int64_t)w * s.na[i];
            t1 += (int64_t)w * u * s.na[i];
        }
        const int64_t det = (s0 * s2 - s1 * s1) / 256;   /* over 0: the priors are */
        r.a = (int32_t)((t0 * s2 - t1 * s1) / det);
        r.b = (int32_t)((s0 * t1 - s1 * t0) * (1000 / kU) / det);
    }
    l = r;
    return true;
}

}  // namespace ZeroLine
