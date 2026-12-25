/*
 * board/LimitLogic.h - what the output does at the current limit: hold it, fold back, turn off. Pure logic, no hardware:
 * board/LimitMode calls it with every current reading, test/limit_test.cpp tests it on a model of the output.
 *
 * Hold: nothing here acts. The current loop holds the set limit, PowerLimit (F22) lowers it when the LDO needs that.
 * Fold: OUT+ under 1 V (or half the set voltage) and not rising: 100 mA. Why each number: board_config.h, CFG_FOLD_*.
 * Trip: at the limit for the delay: the output goes off.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

namespace LimitLogic {

enum Mode : uint8_t { Hold, Fold, Trip, kModes };
constexpr uint32_t kNone = 0xFFFFFFFFu;   /* ProtectLogic::PowerLimit::kNone */

/* The delay has one digit: 1 to 9, 10 to 90, 100 to 900 ms, 1 to 10 s. Saved with the mode in one byte that older
 * firmware wrote as 0 = Hold and the default delay: bits 0 and 1 the mode, 2 to 7 the delay's number + 1. */
struct Set {
    Mode     mode;
    uint16_t ms;
};
constexpr uint32_t nearMs(uint32_t ms)
{
    ms = ms < CFG_LIMOFF_MIN_MS ? CFG_LIMOFF_MIN_MS : ms > CFG_LIMOFF_MAX_MS ? CFG_LIMOFF_MAX_MS : ms;
    uint32_t unit = 1u;
    while (ms >= 10u * unit) {
        unit *= 10u;
    }
    return (ms + unit / 2u) / unit * unit;
}
constexpr uint8_t pack(Set s)
{
    if (s.ms == CFG_LIMOFF_MS) {
        return s.mode;
    }
    uint32_t n = 1u, m = s.ms;
    for (; m >= 10u; m /= 10u) {
        n += 9u;
    }
    return (uint8_t)(s.mode | (n + m - 1u) << 2);
}
constexpr Set unpack(uint8_t b)
{
    const uint32_t n = b >> 2, mode = b & 3u;
    uint32_t       ms = CFG_LIMOFF_MS;
    if (n != 0u && n <= 37u) {
        uint32_t k = n - 1u, unit = 1u;
        for (; k >= 9u; k -= 9u) {
            unit *= 10u;
        }
        ms = (k + 1u) * unit;
    }
    return {mode < kModes ? (Mode)mode : Hold, (uint16_t)ms};
}

struct In {
    bool     cc;        /* OUT+ is under the set voltage, the limit has it (Setpoints::inCc) */
    uint32_t ma;        /* the short guard's mean, 256 us */
    uint32_t limitMa;   /* in force */
    uint32_t setMa;     /* asked for */
    uint32_t mv, askMv; /* OUT+ and the set voltage */
};

/* Under this the load is a short. A set voltage under 2 V: half of it. */
inline uint32_t shortMv(uint32_t askMv) { return askMv / 2u < CFG_FOLD_MV ? askMv / 2u : CFG_FOLD_MV; }

/* The current stands at the limit, or OUT+ is so low that Q13 holds the current under it. */
inline bool atLimit(const In &i) { return i.cc && (i.ma + i.limitMa / CFG_VTRIM_CC_DIV >= i.limitMa || i.mv < shortMv(i.askMv)); }

class Watch {
public:
    void     reset() { *this = Watch{}; }
    bool     folded() const { return m_short; }   /* stays on through the tries, or the screens flicker */
    uint32_t capMa() const { return m_folded ? CFG_FOLD_MA : kNone; }

    /* Every current reading with the output on. true = turn the output off. */
    bool sample(uint32_t dtUs, Set set, const In &i)
    {
        const uint32_t dt = dtUs > CFG_LDO_P_DT_MAX_US ? CFG_LDO_P_DT_MAX_US : dtUs;
        if (set.mode == Trip) {
            return trip(dt, set.ms * 1000u, atLimit(i), i.mv < shortMv(i.askMv));
        }
        fold(dt, i);
        return false;
    }

private:
    bool trip(uint32_t dt, uint32_t delayUs, bool at, bool low)
    {
        if (!at && low) {   /* a ramp into a short: Q13's ripple takes the current off the limit and back */
            return false;
        }
        if (!at) {   /* a swing at the limit leaves it for less than CFG_LIMIT_GAP_US */
            m_gap += dt;
            m_us = m_gap < CFG_LIMIT_GAP_US ? m_us : 0u;
            return false;
        }
        m_us += (m_us != 0u ? m_gap : 0u) + dt;
        m_gap = 0u;
        return m_us >= delayUs;
    }

    void fold(uint32_t dt, const In &i)
    {
        const uint32_t low = shortMv(i.askMv);
        m_since = m_since < CFG_FOLD_TRY_US ? m_since + dt : m_since;
        if (m_folded) {
            m_us += dt;
            /* back at once when the short is gone, but once a second at most: a load that pulls OUT+ down again cannot hunt */
            if (m_us >= CFG_FOLD_TRY_US || (i.mv > low + low / 4u && m_since >= CFG_FOLD_TRY_US) || i.setMa <= CFG_FOLD_MA) {
                m_folded = false;
                m_since  = 0u;
                start();
            }
            return;
        }
        m_up    = i.mv < low ? 0u : m_up + (m_up < CFG_FOLD_SHOW_US ? dt : 0u);
        m_short = m_short && m_up < CFG_FOLD_SHOW_US && i.setMa > CFG_FOLD_MA;
        if (!i.cc || i.mv >= low || i.setMa <= CFG_FOLD_MA) {
            start();
            return;
        }
        m_us += dt;
        if (m_last != kNone || m_us >= CFG_ILIM_HOLDOFF_US) {   /* first the current loop settles: OUT+ falling or taking the new limit */
            m_min = i.mv < m_min ? i.mv : m_min;
        }
        if (m_us < CFG_FOLD_WIN_US) {
            return;
        }
        if (m_last != kNone && m_min < m_last + CFG_RAMP_GAIN_MV) {   /* the lowest of a window: ripple does not raise it, a charge does */
            m_folded = true;
            m_short  = true;
            m_us     = 0u;
            return;
        }
        m_last = m_min;
        m_min  = kNone;
        m_us   = 0u;
    }
    void start()
    {
        m_us   = 0u;
        m_min  = kNone;
        m_last = kNone;
    }

    uint32_t m_us = 0u, m_gap = 0u, m_up = 0u;
    uint32_t m_min = kNone, m_last = kNone;   /* mV: this window's lowest, the one's before */
    uint32_t m_since = CFG_FOLD_TRY_US;       /* since the full limit was given back */
    bool     m_folded = false;   /* 100 mA now */
    bool     m_short  = false;
};

}  // namespace LimitLogic
