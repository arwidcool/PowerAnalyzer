/*
 * board/SoftRange.h - software auto-range, the down decision. Pure logic, no hardware: Acq hands it the newest current
 * samples as their DMA completes, RangeCmp acts on it, test/softrange_test.cpp tests it. Going up is not here: the range
 * trip (RangeTrip) does it in hardware on the first sample over the limit.
 *
 * w = the last 4 current samples, two halves of 2; step() runs when a half is full, every 5 us. Three ways down:
 *   quick MID only: the newest sample is far under the limit, the one before it clearly under it or not there yet
 *   fast  the newest samples (2 in HIGH, 3 in MID, 4 in MID just out of HIGH) are clearly under the limit: more than the noise can do
 *   slow  near the limit: the mean of CFG_SOFT_SLOW_HALVES halves
 * OUT+ carries 47 uF after the shunts. Out of HIGH that capacitor feeds the load at first and the 2 R shows
 * load x (1 - exp(-t / 94 us)), so the limit is scaled the same way: no waiting time, and no fall to LOW on a load that
 * does not fit. m_rem is the exp() part, 1 = 65536.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

class SoftRange {
public:
    struct Lim {
        uint16_t zero, fast, slow, quick;   /* codes of the range in force: no load, and the limits. Not over zero = never */
    };
    enum class From : uint8_t { Other, High };

    void enter(From f)
    {
        m_rem = f == From::High ? 65536u : 0u;
        m_n   = 0u;
        m_sum = 0u;
        m_age = 0u;
    }

    /* A half is full (second: the upper one). true = one range down now. */
    bool step(const uint16_t w[4], bool second, bool mid, const Lim &l)
    {
        const uint16_t a = w[second ? 2 : 0], b = w[second ? 3 : 1], c = w[second ? 0 : 2], d = w[second ? 1 : 3];
        /* 0 = not filled since the range change or a DAC write; a real code is never 0 (INA_REF pedestal) */
        if (mid && m_rem == 0u && l.quick > l.zero && b != 0u && a < l.fast && b < l.quick) {
            return true;   /* b is the newest. a = 0: one sample so far */
        }
        if (a == 0u || b == 0u) {
            return false;
        }
        m_sum += (uint32_t)a + b;
        m_n++;
        m_rem = (uint32_t)(((uint64_t)m_rem * CFG_SOFT_DECAY_Q16) >> 16);
        if (m_age < CFG_SOFT_MID_HALVES) {
            m_age++;
        }
        if (m_n >= CFG_SOFT_SLOW_HALVES) {
            const bool under = m_sum < (uint32_t)l.slow * 2u * CFG_SOFT_SLOW_HALVES;
            m_n   = 0u;
            m_sum = 0u;
            if (under) {
                return true;
            }
        }
        if (l.fast <= l.zero) {
            return false;
        }
        if (!mid) {
            return a < l.fast && b < l.fast;
        }
        if (m_rem == 0u) {   /* three: a crossing inside a half costs no extra half */
            return d != 0u && (uint32_t)a + b + d < 3u * (uint32_t)l.fast;
        }
        if (c == 0u || d == 0u || m_age < CFG_SOFT_MID_HALVES) {
            return false;
        }
        const int32_t  load = (int32_t)((uint32_t)a + b + c + d) - 4 * (int32_t)l.zero;
        const uint32_t room = 4u * (uint32_t)(l.fast - l.zero);
        return load < (int32_t)(room - (uint32_t)(((uint64_t)room * m_rem) >> 16));
    }

    /* The first two samples after a DAC pause, a = 0: one so far. The pause took 10 us, so two under the fast limit are
     * enough here: at the limit the noise does that once in minutes of ramp. */
    bool afterPause(uint16_t a, uint16_t b, bool mid, const Lim &l) const
    {
        if (b == 0u || (mid && m_rem != 0u)) {
            return false;
        }
        return a == 0u ? mid && l.quick > l.zero && b < l.quick : l.fast > l.zero && a < l.fast && b < l.fast;
    }

    /* Just out of LOW the 47 uF recharges through the 2 R and reads as up to 55 mA. It decays with a known time constant,
     * so two samples give the load: newest + slope x time constant. a, b: 2.5 us apart, b the newest.
     * true = the load itself is over the limit. No waiting time. */
    static bool loadOver(uint16_t a, uint16_t b, uint16_t limit)
    {
        constexpr int32_t kTau = CFG_SOFT_RECHARGE_NS / (int32_t)(2000000000u / CFG_ACQ_SPS);   /* in current samples */
        return (int32_t)b + kTau * ((int32_t)b - (int32_t)a) > (int32_t)limit;
    }

private:
    uint32_t m_rem = 0u, m_sum = 0u, m_n = 0u;
    uint8_t  m_age = 0u;
};
