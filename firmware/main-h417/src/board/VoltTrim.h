/*
 * board/VoltTrim.h - the fast ADC's warm-up drift, learned from the slow ADC that sets the output. The mean of the fast
 * readings behind one slow mean against that mean, only when the output stood still behind all of it: half a mean at 8 V and half in an overload
 * taught it 7 mV [V] 26.492. Fed on every capacitor step, so
 * MEAS, the panel and the stream's header use one value whether or not anybody sends MEAS. Offset, slope and rest: carried
 * as ppm alone it put 15 V 3 to 4 mV off after 5 V [V] 26.487. No hardware: test/volttrim_test.cpp.
 */
#pragma once

#include <stdint.h>

#include "board/DriftFit.h"
#include "board_config.h"

struct VoltTrim {
    DriftFit fit{CFG_FAST_DRIFT_P_OFF, CFG_FAST_DRIFT_R};
    int32_t  sum = 0;     /* readings less the set voltage, uV */
    int32_t  lo = 0, hi = 0;   /* their span */
    bool     moved = false;    /* the output moved behind this slow mean: an overload, a load step */
    uint32_t n = 0, means = 0, epoch = 0;

    int32_t  goal = 0;         /* the set voltage of the sum */
    int32_t  miss = 0;         /* what the limits of the fit kept out of the last lesson, uV: the table no longer fits */

    /* v: a fast reading with its table; have: a slow mean of OUT+ is being taken now; slow: the last one, the m-th; e: moves
     * so far. The mean that nudges the output moves e in the same pass and is as good as any: thrown away, it left the
     * reading 2.4 mV off for 8 s after a restart [V] 26.505. true = learned */
    bool step(int32_t v, int32_t goalUv, bool have, int32_t slow, uint32_t m, uint32_t e)
    {
        bool got = false;
        if (m != means) {
            means = m;
            if (n >= 2u && !moved && slow - goal < 100000 && goal - slow < 100000) {   /* a mean of this voltage */
                const int32_t d = -sum / (int32_t)n;   /* sum: against this same set voltage */
                const uint32_t at = (uint32_t)(goal - d) / 1000u;   /* the voltage on() is asked for */
                fit.learn(at, d + (slow - goal), true);
                miss = d + (slow - goal) - fit.uv(at);
                got = true;
            }
            n = 0u;
        }
        if (!have || e != epoch || goalUv != goal) {
            epoch = e;
            goal  = goalUv;
            n     = 0u;
            if (!have) {
                return got;
            }
        }
        const int32_t off = v - goalUv;
        if (n == 0u) {
            sum   = 0;
            lo    = off;
            hi    = off;
            moved = false;
        }
        lo    = off < lo ? off : lo;
        hi    = off > hi ? off : hi;
        moved = moved || off >= 100000 || off <= -100000 || hi - lo > CFG_FAST_DRIFT_STILL_UV;
        if (n < 20000u) {   /* 20000 x 0.1 V fits */
            sum += moved ? 0 : off;
            n++;
        }
        return got;
    }
    int32_t on(int32_t v) const
    {
        const int32_t mv = v / 1000;
        if (mv <= 0) {
            return v;
        }
        return mv >= (int32_t)CFG_FAST_DRIFT_MIN_MV ? v + fit.uv((uint32_t)mv)
                                                    : v + fit.uv(CFG_FAST_DRIFT_MIN_MV) * mv / (int32_t)CFG_FAST_DRIFT_MIN_MV;   /* nothing learned under it: to 0 at 0 V */
    }
};
