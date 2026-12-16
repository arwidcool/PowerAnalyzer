/*
 * board/FineHold.h - F20: when the firmware holds a range finer than the comparators would. Pure logic, no hardware:
 * RangeCmp feeds it and drives the pins, test/finehold_test.cpp tests it. One object for LOW, one for MID.
 *
 * The comparators leave LOW at 0.45 mA (1.4 V) down to 0.175 mA (15 V), an amplifier offset that moves with OUT+, and
 * MID at about 30 mA. Here the limit is real load current, the same at every voltage:
 *   limit = limitUa, less where load + zero-load current in the shunt would pass sumUa (the burden limit)
 * Engage: the next coarser range in force (ranges go in order), setpoint still, CFG_FINE_N readings in a row under
 * CFG_FINE_IN_PCT of the limit and within spreadUa of each other, and the rest time since the last release over.
 * Release: the hardware trip passed the limit (RangeTrip), or a reading did, or the setpoint moved, or something that
 * allows the hold went away, or the comparators want this range or a finer one themselves.
 * A hold ended by the load within CFG_FINE_SHORT_MS doubles the rest time, up to CFG_FINE_REST_MAX_MS.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

class FineHold {
public:
    struct Cfg {
        int32_t  limitUa;    /* load current held at most */
        int32_t  sumUa;      /* load + zero-load current in the shunt at most */
        int32_t  spreadUa;   /* settled: readings within this of each other */
        uint32_t settleMs;   /* OUT+ recovers through the shunt this long after engaging: wide limit */
    };
    explicit FineHold(const Cfg &c) : m_c(c) {}

    enum class Out : uint8_t { None, Engage, Release };
    enum class Why : uint8_t { None, Load, Setpoint, NotAllowed, Comparators };

    struct In {
        uint32_t nowMs;
        bool     ok;       /* on, calibrated, stream running, pump and LDO on, range auto, trip usable */
        bool     coarser;  /* the next coarser range is in force (comparators or a chatter hold) */
        bool     held;     /* the pins still hold: false = the trip released it */
        bool     cmpFine;  /* the comparators select this range or a finer one */
        bool     moving;   /* the setpoint is on its way */
        uint16_t target;   /* VSET code the user asked for */
        bool     fresh;    /* a new reading in ua */
        int32_t  ua;       /* corrected load current */
        int32_t  zeroUa;   /* zero-load current of this range at OUT+ now */
    };

    int32_t limitUa(int32_t zeroUa) const
    {
        const int32_t room = m_c.sumUa - (zeroUa > 0 ? zeroUa : 0);
        return room < m_c.limitUa ? room : m_c.limitUa;
    }

    Out step(const In &in)
    {
        if (in.fresh) m_freshMs = in.nowMs;
        const bool still = !in.moving && in.target == m_target;
        m_target = in.target;
        if (m_on) {
            if (!still) {
                return release(in.nowMs, Why::Setpoint);   /* first: a setpoint change takes the pins itself */
            }
            if (!in.ok || in.nowMs - m_freshMs > CFG_FINE_STALE_MS) {
                return release(in.nowMs, Why::NotAllowed);   /* a stalled stream compares old samples */
            }
            if (!in.held) {
                return release(in.nowMs, Why::Load);
            }
            if (in.fresh && in.nowMs - m_onMs >= m_c.settleMs && in.ua > limitUa(in.zeroUa)) {
                return release(in.nowMs, Why::Load);   /* behind the trip: the mean passed the limit */
            }
            if (!in.cmpFine) {
                m_cmpMs = in.nowMs;
            } else if (in.nowMs - m_cmpMs >= CFG_FINE_BACK_MS) {
                return release(in.nowMs, Why::Comparators);   /* they agree: no range change, hardware decides again */
            }
            return Out::None;
        }
        if (!in.ok || !in.coarser || !still) {
            m_n = 0u;
            return Out::None;
        }
        if (in.fresh) {
            const int32_t lim = limitUa(in.zeroUa) * (int32_t)CFG_FINE_IN_PCT / 100;
            if (in.ua > lim) {
                m_n = 0u;
                return Out::None;
            }
            if (m_n == 0u || in.ua < m_lo) m_lo = in.ua;
            if (m_n == 0u || in.ua > m_hi) m_hi = in.ua;
            if (m_hi - m_lo > m_c.spreadUa) {
                m_lo = m_hi = in.ua;   /* still moving: start again from here */
                m_n  = 0u;
            }
            if (m_n < CFG_FINE_N) m_n++;
        }
        if (m_n < CFG_FINE_N || in.nowMs - m_offMs < m_rest) {
            return Out::None;
        }
        m_on    = true;
        m_onMs  = in.nowMs;
        m_cmpMs = in.nowMs;
        m_n     = 0u;
        m_count++;
        return Out::Engage;
    }

    void refused() { m_on = false; }    /* the pins did not take the hold */
    void replaced() { m_on = false; }   /* the finer range took over: not a release */

    bool     on() const { return m_on; }
    bool     settled(uint32_t now) const { return now - m_onMs >= m_c.settleMs; }
    uint32_t onMs() const { return m_onMs; }
    uint32_t restMs() const { return m_rest; }
    uint32_t count() const { return m_count; }
    Why      why() const { return m_why; }

private:
    Out release(uint32_t now, Why why)
    {
        const bool quick = why == Why::Load && now - m_onMs < CFG_FINE_SHORT_MS;
        m_rest  = !quick ? CFG_FINE_REST_MS
                : m_rest * 2u > CFG_FINE_REST_MAX_MS ? CFG_FINE_REST_MAX_MS : m_rest * 2u;
        m_on    = false;
        m_why   = why;
        m_offMs = now;
        m_n     = 0u;
        return Out::Release;
    }

    const Cfg m_c;
    bool     m_on    = false;
    uint8_t  m_n     = 0u;
    uint16_t m_target = 0u;
    int32_t  m_lo = 0, m_hi = 0;
    uint32_t m_onMs = 0u, m_cmpMs = 0u, m_offMs = 0u, m_freshMs = 0u, m_count = 0u;
    uint32_t m_rest = CFG_FINE_REST_MS;
    Why      m_why  = Why::None;
};
