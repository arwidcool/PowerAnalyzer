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
 * A load just under the limit whose noise passes it went down and up 30 times a second [V] 26.480. A change down from a mean
 * near the limit that the trip takes back (wentUp), or a trip out of MID with the load near its limit before it, makes the slow way wait, CFG_SOFT_WAIT_MORE times as long each time. A
 * load that really falls is seen by means of CFG_SOFT_REF_WINS windows (41 ms) and ends the wait. While it waits the fast way takes a mean of CFG_SOFT_CALM_HALVES halves, not 2 samples.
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
        m_why  = m_near;   /* false: this change was not a way down from near the limit */
        m_near = false;
        m_skip = m_kick ? CFG_SOFT_EDGE_HALVES : 0u;
        m_edge = m_kick = false;
        restart();
    }

    /* The gate is empty and the finer shunt is read from here: the same change, new samples. */
    void settled()
    {
        m_rem = 0u;
        restart();
    }

    /* The trip took the load back up, sinceUs after the last change down. Before enter(). zero, limit: MID's codes, for the way
     * into HIGH. Near the limit already before the trip (over 70 % of it): the load's own noise, not a load step. Every change into
     * HIGH pulls OUT+ up by what the 2 R dropped: 130 mA for 10 us, then 16 mA for 60 us at a 37 mA load, and those 16 mA are no
     * reason to go down [V] 26.710. Only a load asleep, under 1/8 of the limit, goes down in that time. */
    void wentUp(bool intoMid, uint32_t sinceUs, uint16_t zero = 0u, uint16_t limit = 0u)
    {
        Wait &t = m_wait[intoMid ? 0 : 1];
        m_edge  = !intoMid && m_last != 0u && limit > zero && (uint32_t)m_last + (uint32_t)(limit - zero) * 3u / 10u > limit;
        m_kick  = !intoMid;
        if (!m_why && !m_edge) {
            return;
        }
        if (!m_edge && sinceUs > CFG_SOFT_FAIL_US) {
            t = {};   /* it held */
            return;
        }
        m_calm  = intoMid ? CFG_SOFT_CALM_WINS : 0u;
        t.quiet = 0u;
        t.len  = t.len == 0u ? CFG_SOFT_WAIT_WINS : CFG_SOFT_WAIT_MORE * t.len >= CFG_SOFT_WAIT_MAX ? CFG_SOFT_WAIT_MAX : CFG_SOFT_WAIT_MORE * t.len;
        t.left = t.len;
        t.sum  = 0u;
        t.n    = 0u;
        t.ref  = 0u;
    }

    /* A half is full (second: the upper one). true = one range down now. */
    bool step(const uint16_t w[4], bool second, bool mid, const Lim &l)
    {
        if (!down(w, second, mid, l)) {
            return false;
        }
        m_near = nearLimit(m_wait[mid ? 0 : 1], l);
        return true;
    }

    bool down(const uint16_t w[4], bool second, bool mid, const Lim &l)
    {
        const uint16_t a = w[second ? 2 : 0], b = w[second ? 3 : 1], c = w[second ? 0 : 2], d = w[second ? 1 : 3];
        /* 0 = not filled since the range change or a DAC write; a real code is never 0 (INA_REF pedestal) */
        Wait &t = m_wait[mid ? 0 : 1];
        if (mid && t.left == 0u && m_rem == 0u && l.quick > l.zero && b != 0u && a < l.fast && b < l.quick) {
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
            const uint32_t span = (uint32_t)l.slow - l.zero;   /* 90 % of the limit */
            /* out of HIGH a load sways by mA whatever the limit is: the fall that counts has a least size */
            const uint32_t fall = mid || span > CFG_SOFT_FALL_SPAN ? span : CFG_SOFT_FALL_SPAN;
            if (m_calm != 0u) {
                m_calm--;   /* 1000 uF take mA back for a ms: that is no load over the limit, and the wait was gone at once [V] 26.881 */
            } else if (mean > l.slow + fall / 2u) {
                t = {};   /* the load itself is well over: no noise at the edge */
            } else if (t.left != 0u) {
                t.left--;
                t.sum += mean;
                if (t.ref != 0u && mean + fall / 4u < t.ref) {
                    t.left = 0u;   /* a large fall: one window is enough */
                }
                if (++t.n == CFG_SOFT_REF_WINS) {
                    const uint16_t m = (uint16_t)(t.sum / CFG_SOFT_REF_WINS);
                    t.sum = 0u;
                    t.n   = 0u;
                    if (t.ref == 0u) {
                        t.ref = m;
                    } else if (m + fall / 10u < t.ref) {
                        t.left = 0u;   /* the load itself fell by over 9 % of the limit. A KP184 at rest sways by 2.5 % [V] 26.710 */
                    }
                }
            } else if (t.len != 0u && ++t.quiet >= CFG_SOFT_WAIT_MAX) {
                t = {};
            }
            if (mean < l.slow && t.left == 0u) {
                return true;
            }
        }
        if (l.fast <= l.zero) {
            return false;
        }
        if (t.left != 0u || l.mean) {
            m_cs += (uint32_t)a + b;
            if (++m_cn < CFG_SOFT_CALM_HALVES) {
                return false;
            }
            const uint32_t sum = m_cs;
            m_cs = 0u;
            m_cn = 0u;
            /* waiting at a low limit out of HIGH: the load's own sway gets under fast, only a load asleep does not */
            const uint32_t to = l.mean && t.left != 0u ? l.zero + (uint32_t)(l.slow - l.zero) / 8u : l.fast;
            return m_rem == 0u && sum < to * 2u * CFG_SOFT_CALM_HALVES;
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
    Held held(const uint16_t w[4], bool second, const Lim &l, bool ramp, bool again = false, uint16_t sure = 0u)
    {
        const uint16_t a = w[second ? 2 : 0], b = w[second ? 3 : 1];
        if (a == 0u || b == 0u) {
            return Held::Stay;
        }
        m_sum += (uint32_t)a + b;
        m_rem = (uint32_t)(((uint64_t)m_rem * CFG_SOFT_DECAY_Q16) >> 16);
        const uint32_t halves = again ? CFG_BACK_LONG * CFG_SOFT_SLOW_HALVES : CFG_SOFT_SLOW_HALVES;
        if (++m_n < halves) {
            return Held::Stay;
        }
        const uint32_t sum = m_sum;
        m_n   = 0u;
        m_sum = 0u;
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
        if (b == 0u || l.mean || (mid && m_rem != 0u) || m_wait[mid ? 0 : 1].left != 0u) {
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
    void restart()
    {
        m_n = m_sum = m_cs = m_cn = 0u;
        m_age  = 0u;
        m_last = 0u;
    }

    struct Wait {
        uint32_t len, left, quiet;   /* windows of CFG_SOFT_SLOW_HALVES */
        uint32_t sum, n;
        uint16_t ref;                /* mean of the load after it came back up */
    };

    /* The mean before a change down was near the limit (79 to 135 % of it). */
    bool nearLimit(const Wait &t, const Lim &l) const
    {
        const uint32_t span = (uint32_t)l.slow - l.zero, lo = l.slow - span / 8u, hi = l.slow + span / 2u;
        if (m_last != 0u) {
            return m_last > lo && m_last < hi;
        }
        if (m_n < CFG_SOFT_CALM_HALVES) {
            return t.len != 0u;   /* too short to tell: as the time before */
        }
        return m_sum > lo * 2u * m_n && m_sum < hi * 2u * m_n;
    }

    uint32_t m_rem = 0u, m_sum = 0u, m_n = 0u;
    uint8_t  m_age = 0u, m_skip = 0u;   /* m_skip: halves not judged, the change's own transient */
    bool     m_edge = false, m_kick = false;   /* the trip just taken: noise at the edge; into HIGH */
    bool     m_near = false, m_why = false;   /* nearLimit() of the way down just decided, and of the change before */
    uint16_t m_last = 0u;               /* mean of the last whole window in this range */
    uint32_t m_cs = 0u, m_cn = 0u;
    uint32_t m_calm = 0u;               /* windows after a trip back into MID that say nothing about the load */
    Wait m_wait[2] = {};   /* out of MID, out of HIGH */
};
