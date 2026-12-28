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
 * Nothing waits here (owner 12-27: the lowest range that reads right, never held). A load at the limit whose noise passes it goes
 * down and up with it. The wait against that, 4 s to 60 s, kept MID with no load at all [V] 26.1264.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

class SoftRange {
public:
    struct Lim {
        uint16_t zero, fast, slow, quick;   /* codes of the range in force: no load, and the limits. Not over zero = never */
        uint16_t floor;                     /* the finer range reads nothing under this code */
        bool     mean;                      /* fast: too near the limit for 2 samples, a mean of CFG_SOFT_CALM_HALVES halves */
    };
    enum class Held : uint8_t { Stay, Down, Free };
    enum class From : uint8_t { Other, High };

    void enter(From f)
    {
        m_rem  = f == From::High ? 65536u : 0u;
        m_skip = m_kick ? CFG_SOFT_EDGE_HALVES : 0u;
        m_kick = false;
        restart();
    }

    /* The gate is empty and the finer shunt is read from here: the same change, new samples. */
    void settled()
    {
        m_rem = 0u;
        restart();
    }

    /* The trip took the load back up, before enter(). Every change into HIGH pulls OUT+ up by what the 2 R dropped: 130 mA for
     * 10 us, then 16 mA for 60 us at a 37 mA load, and those 16 mA are no reason to go down [V] 26.710. */
    void wentUp(bool intoMid) { m_kick = !intoMid; }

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
        if (m_skip != 0u) {
            m_skip--;
            const uint32_t asleep = l.zero + (uint32_t)(l.slow - l.zero) / 8u;
            return !mid && a < asleep && b < asleep;
        }
        m_sum += (uint32_t)a + b;
        m_n++;
        m_rem = (uint32_t)(((uint64_t)m_rem * CFG_SOFT_DECAY_Q16) >> 16);
        if (m_age < CFG_SOFT_MID_HALVES) {
            m_age++;
        }
        if (m_n >= CFG_SOFT_SLOW_HALVES) {
            const uint32_t mean = m_sum / (2u * CFG_SOFT_SLOW_HALVES);
            m_n    = 0u;
            m_sum  = 0u;
            m_last = (uint16_t)mean;
            m_w++;
            if (mean < l.slow) {
                return true;
            }
        }
        if (l.fast <= l.zero) {
            return false;
        }
        if (l.mean) {
            m_cs += (uint32_t)a + b;
            if (++m_cn < CFG_SOFT_CALM_HALVES) {
                return false;
            }
            const uint32_t sum = m_cs;
            m_cs = 0u;
            m_cn = 0u;
            return m_rem == 0u && sum < (uint32_t)l.fast * 2u * CFG_SOFT_CALM_HALVES;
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

    /* While a setpoint move has the range (RangeCmp::moveStart): only the mean of CFG_SOFT_SLOW_HALVES halves decides, and only
     * once the ramp is over. The capacitor's current can be under the finer range's lower end: LOW reads nothing under
     * -12.5 uA, MID nothing under -1.25 mA. Down: one range finer. Free: the normal rule again. */
    /* again: LOW was tried and read at its lower end. 47 uF or more on a little charge take uA back for a second: every try
     * pulled OUT+ down by 10 mV, 40 times [V] 26.875. A mean 8 times as long, against a floor LOW surely reads. */
    Held held(const uint16_t w[4], bool second, const Lim &l, bool ramp, bool again = false, uint16_t sure = 0u, uint32_t longer = CFG_BACK_LONG)
    {
        const uint16_t a = w[second ? 2 : 0], b = w[second ? 3 : 1];
        if (a == 0u || b == 0u) {
            return Held::Stay;
        }
        m_sum += (uint32_t)a + b;
        m_rem = (uint32_t)(((uint64_t)m_rem * CFG_SOFT_DECAY_Q16) >> 16);
        const uint32_t halves = again ? longer * CFG_SOFT_SLOW_HALVES : CFG_MOVE_HALVES;
        ++m_n;
        if (again && m_new && longer >= CFG_BACK_LONG) {   /* the change's own pulse is not the capacitor: in the first mean it was +9 uA, LOW came too early and was thrown out [V] 12-28 */
            if (m_n >= CFG_BACK_KICK_HALVES) {
                m_new = false;
                m_n = m_sum = 0u;
            }
            return Held::Stay;
        }
        if (m_n < halves) {
            return Held::Stay;
        }
        const uint32_t sum = m_sum;
        m_n   = 0u;
        m_sum = 0u;
        m_last = (uint16_t)(sum / (2u * halves));
        m_w++;
        if (ramp || sum <= (uint32_t)(again ? sure : l.floor) * 2u * halves) {
            return Held::Stay;
        }
        return sum < (uint32_t)l.slow * 2u * halves ? Held::Down : Held::Free;
    }

    /* In LOW after a move: true = the mean of CFG_BACK_HALVES halves is under the code LOW can read down to. */
    bool under(const uint16_t w[4], bool second, uint16_t code)
    {
        const uint16_t a = w[second ? 2 : 0], b = w[second ? 3 : 1];
        m_sum += (uint32_t)a + b;
        if (++m_n < CFG_BACK_HALVES) {
            return false;
        }
        const bool low = m_sum < (uint32_t)code * 2u * CFG_BACK_HALVES;
        m_n   = 0u;
        m_sum = 0u;
        return low;
    }

    /* The first two samples after a DAC pause, a = 0: one so far. The pause took 10 us, so two under the fast limit are
     * enough here: at the limit the noise does that once in minutes of ramp. */
    bool afterPause(uint16_t a, uint16_t b, bool mid, const Lim &l) const
    {
        if (b == 0u || l.mean || (mid && m_rem != 0u)) {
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

    uint16_t last() const { return m_last; }
    uint32_t windows() const { return m_w; }   /* means made, for 'range log' */

private:
    void restart()
    {
        m_n = m_sum = m_cs = m_cn = 0u;
        m_age  = 0u;
        m_last = 0u;
        m_new  = true;
    }

    uint32_t m_rem = 0u, m_sum = 0u, m_n = 0u;
    uint8_t  m_age = 0u, m_skip = 0u;   /* m_skip: halves not judged, the change's own transient */
    bool     m_new  = true;             /* no mean made since the range change */
    bool     m_kick = false;            /* the trip just taken went into HIGH */
    uint16_t m_last = 0u;               /* mean of the last whole window in this range */
    uint32_t m_cs = 0u, m_cn = 0u, m_w = 0u;
};
