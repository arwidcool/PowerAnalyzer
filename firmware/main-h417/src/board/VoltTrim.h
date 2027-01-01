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
#include "board/LeadFix.h"
#include "board_config.h"
#include "pa_cold.h"

struct VoltTrim {
    DriftFit fit{CFG_FAST_DRIFT_P_OFF, CFG_FAST_DRIFT_R};
    int32_t  sum = 0;     /* readings less the set voltage, uV */
    int32_t  lo = 0, hi = 0;   /* their span */
    bool     moved = false;    /* the output moved behind this slow mean: an overload, a load step */
    uint32_t n = 0, means = 0, epoch = 0;

    int32_t  goal = 0;         /* the set voltage of the sum */
    int32_t  drop = 0;         /* remote sense: OUT+ over SENSE+, uV, from the last slow mean of SENSE+ */
    Agree    agree;
    uint32_t drops = 0;        /* means in it */
    bool     fits = false;     /* it is what the last slow mean said, not what was kept because that one was too far off */
    int32_t  miss = 0;         /* what the limits of the fit kept out of the last lesson, uV: the table no longer fits */

    /* once per slow mean */
    PA_COLD_OWN("volt") bool lesson(int32_t slow, bool lead)
    {
        bool got = false;
        fits     = false;
        if (lead) {
            if (n >= 2u && !moved) {   /* as many readings as without sense leads; another load counts at once */
                const int32_t d = on(goal + sum / (int32_t)n) - slow - drop;
                const bool    far = d > CFG_SENSE_DROP_NEW_UV || d < -CFG_SENSE_DROP_NEW_UV;
                if (!agree.ok(d) && far && drops != 0u) {
                    return false;
                }
                drops = drops == 0u || far ? 1u : drops < CFG_VTRIM_REMOTE_MEANS ? drops + 1u : drops;
                drop += d / (int32_t)drops;
                fits = true;
            }
        } else if (n >= 2u && !moved && slow - goal < 100000 && goal - slow < 100000) {   /* a mean of this voltage */
            const int32_t d = -sum / (int32_t)n;   /* sum: against this same set voltage */
            const uint32_t at = (uint32_t)(goal - d) / 1000u;   /* the voltage on() is asked for */
            fit.learn(at, d + (slow - goal), true);
            miss = d + (slow - goal) - fit.uv(at);
            got = true;
        }
        return got;
    }

    /* v: a fast reading with its table; have: a slow mean of OUT+ is being taken now; slow: the last one, the m-th; e: moves
     * so far. The mean that nudges the output moves e in the same pass and is as good as any: thrown away, it left the
     * reading 2.4 mV off for 8 s after a restart [V] 26.505. true = learned
     * lead: slow is SENSE+. Nothing is learned; the fast mean of OUT+ less it is the lead drop, load steps and all. From single
     * readings in whole mV it made a steady 4 V read 3.9991 and 4.0002 by turns */
    bool step(int32_t v, int32_t goalUv, bool have, int32_t slow, uint32_t m, uint32_t e, bool lead = false)
    {
        bool got = false;
        if (!lead) {
            drop  = 0;
            drops = 0u;
        }
        if (m != means) {
            means = m;
            got   = lesson(slow, lead);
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
        const int32_t far = lead ? 1 << 20 : 100000;   /* the wires may drop 1 V */
        moved = moved || off >= far || off <= -far || hi - lo > (lead ? (int32_t)CFG_SENSE_SAG_MV * 1000 : CFG_FAST_DRIFT_STILL_UV);
        if (n < 2000u) {   /* 2000 x 1.05 V fits; a slow mean is 1200 at most */
            sum += moved ? 0 : off;
            n++;
        }
        return got;
    }
    void moveDrop(int32_t uv)   /* n = 0: the sum has the old share in it */
    {
        drop -= uv;
        n     = uv != 0 ? 0u : n;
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
