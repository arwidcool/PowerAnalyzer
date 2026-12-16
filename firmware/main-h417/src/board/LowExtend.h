/*
 * board/LowExtend.h - F20: when the firmware holds LOW after the comparators left it. Pure logic, no hardware:
 * RangeCmp feeds it and drives the pins, test/lowext_test.cpp tests it.
 *
 * The comparators leave LOW on the 2 R amplifier, whose input offset moves with OUT+: 0.45 mA at 1.4 V, 0.175 mA at
 * 15 V. Here the limit is real load current, the same at every voltage:
 *   limit = CFG_LOW_EXTEND_UA, less where load + zero-load current in the 200 R would pass CFG_LOW_EXTEND_SUM_UA
 *           (the burden limit: 0.45 mA x 200 R = 90 mV)
 * Engage: MID in force, setpoint still, CFG_LOW_EXTEND_N readings in a row under CFG_LOW_EXTEND_IN_PCT of the limit and
 * within CFG_LOW_EXTEND_SPREAD_UA of each other, and the rest time since the last release over.
 * Release: the sample watch (Acq, in its interrupt) passed the limit, or a reading did, or the setpoint moved, or
 * something that allows the hold went away, or the comparators want LOW themselves.
 * A hold ended by the load within CFG_LOW_EXTEND_SHORT_MS doubles the rest time, up to CFG_LOW_EXTEND_REST_MAX_MS.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

class LowExtend {
public:
    enum class Out : uint8_t { None, Engage, Release };
    enum class Why : uint8_t { None, Load, Setpoint, NotAllowed, Comparators };

    struct In {
        uint32_t nowMs;
        bool     ok;       /* on, calibrated, stream running, pump and LDO on, range auto, no high hold */
        bool     mid;      /* MID in force (comparators or the chatter hold) */
        bool     held;     /* the pins still hold LOW: false = the interrupt released it */
        bool     cmpLow;   /* the comparators select LOW */
        bool     moving;   /* the setpoint is on its way */
        uint16_t target;   /* VSET target code */
        bool     fresh;    /* a new reading in ua */
        int32_t  ua;       /* corrected load current */
        int32_t  zeroUa;   /* zero-load current of LOW at OUT+ now */
    };

    static int32_t limitUa(int32_t zeroUa)
    {
        const int32_t room = (int32_t)CFG_LOW_EXTEND_SUM_UA - (zeroUa > 0 ? zeroUa : 0);
        return room < (int32_t)CFG_LOW_EXTEND_UA ? room : (int32_t)CFG_LOW_EXTEND_UA;
    }

    Out step(const In &in)
    {
        const bool still = !in.moving && in.target == m_target;
        m_target = in.target;
        if (m_on) {
            if (!in.held) {
                return release(in.nowMs, Why::Load);
            }
            if (!in.ok) {
                return release(in.nowMs, Why::NotAllowed);
            }
            if (!still) {
                return release(in.nowMs, Why::Setpoint);
            }
            if (in.fresh && in.nowMs - m_onMs >= CFG_LOW_EXTEND_SETTLE_MS && in.ua > limitUa(in.zeroUa)) {
                return release(in.nowMs, Why::Load);   /* behind the interrupt: the mean passed the limit */
            }
            if (!in.cmpLow) {
                m_cmpMs = in.nowMs;
            } else if (in.nowMs - m_cmpMs >= CFG_LOW_EXTEND_BACK_MS) {
                return release(in.nowMs, Why::Comparators);   /* they agree: no range change, hardware decides again */
            }
            return Out::None;
        }
        if (!in.ok || !in.mid || !still) {
            m_n = 0u;
            return Out::None;
        }
        if (in.fresh) {
            const int32_t lim = limitUa(in.zeroUa) * (int32_t)CFG_LOW_EXTEND_IN_PCT / 100;
            if (in.ua > lim) {
                m_n = 0u;
                return Out::None;
            }
            if (m_n == 0u || in.ua < m_lo) m_lo = in.ua;
            if (m_n == 0u || in.ua > m_hi) m_hi = in.ua;
            if (m_hi - m_lo > (int32_t)CFG_LOW_EXTEND_SPREAD_UA) {
                m_lo = m_hi = in.ua;   /* still moving: start again from here */
                m_n  = 0u;
            }
            if (m_n < CFG_LOW_EXTEND_N) m_n++;
        }
        if (m_n < CFG_LOW_EXTEND_N || in.nowMs - m_offMs < m_rest) {
            return Out::None;
        }
        m_on    = true;
        m_onMs  = in.nowMs;
        m_cmpMs = in.nowMs;
        m_n     = 0u;
        m_count++;
        return Out::Engage;
    }

    void refused() { m_on = false; }   /* the pins did not take the hold */

    bool     on() const { return m_on; }
    uint32_t onMs() const { return m_onMs; }
    uint32_t restMs() const { return m_rest; }
    uint32_t count() const { return m_count; }
    Why      why() const { return m_why; }

private:
    Out release(uint32_t now, Why why)
    {
        const bool quick = why == Why::Load && now - m_onMs < CFG_LOW_EXTEND_SHORT_MS;
        m_rest  = !quick ? CFG_LOW_EXTEND_REST_MS
                : m_rest * 2u > CFG_LOW_EXTEND_REST_MAX_MS ? CFG_LOW_EXTEND_REST_MAX_MS : m_rest * 2u;
        m_on    = false;
        m_why   = why;
        m_offMs = now;
        m_n     = 0u;
        return Out::Release;
    }

    bool     m_on    = false;
    uint8_t  m_n     = 0u;
    uint16_t m_target = 0u;
    int32_t  m_lo = 0, m_hi = 0;
    uint32_t m_onMs = 0u, m_cmpMs = 0u, m_offMs = 0u, m_count = 0u;
    uint32_t m_rest = CFG_LOW_EXTEND_REST_MS;
    Why      m_why  = Why::None;
};
