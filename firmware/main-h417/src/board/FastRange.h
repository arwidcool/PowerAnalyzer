/*
 * board/FastRange.h - the range rules that come with fast gates (R108 4.7 k, R107 220 R). Pure logic, no hardware:
 * test/fastrange_test.cpp. With the old parts (470 k, 220 k) only PartsGuard is asked.
 *
 * With 470 k the gate of the 200 R bypass was still full when the next pulse of the load came: LOW never came in between.
 * With 4.7 k it does at once, and OUT+ jumps by the 200 R at every pulse. So LOW waits:
 *   0.3 ms after the last MID sample over its limit, 5 ms if that happened twice in 20 ms
 *   5 ms after a trip out of LOW
 *   1 ms after HIGH
 * and HIGH stays while the load goes over MID's limit again and again: 3 ms after the last time.
 * It also keeps the mean of MID over the last two 0.1 ms: the current the set-voltage correction is made for (board/LowLift.h).
 */
#pragma once

#include <stdint.h>

#include "board_config.h"
#include "fixmath.h"

class FastRange {
public:
    /* A trip. low: out of LOW, else into HIGH */
    void up(bool low, uint32_t now)
    {
        if (low) {
            block(now, CFG_FAST_AFTER_LOW_US);
        } else {
            m_hold   = m_trips && now - m_trip < CFG_FAST_REPEAT_US;
            m_trips  = true;
            m_trip   = now;
            block(now, CFG_FAST_AFTER_HIGH_US);
        }
        enter();
    }
    void down(bool toMid, uint32_t now)
    {
        if (toMid) {
            block(now, CFG_FAST_AFTER_HIGH_US);
        }
        enter();
    }

    /* The shunt read from here on is another one */
    void enter()
    {
        m_sum = m_n = m_blocks = 0u;
        m_move = false;
    }

    /* Two new samples of MID or HIGH. over: MID's code of 1.2 x LOW's limit, or HIGH's code of MID's limit.
     * true = a finer range may be taken. */
    bool may(bool mid, uint16_t a, uint16_t b, uint16_t over, uint32_t now)
    {
        const bool big = a > over || b > over;
        if (!mid) {
            seen(now);
            if (m_hold && big) {
                m_trip = now;
            }
            m_hold = m_hold && now - m_trip < CFG_FAST_HIGH_HOLD_US;
            return !m_hold;
        }
        if (big) {
            seen(now);
        }
        if (a != 0u && b != 0u) {
            if (m_blocks != 0u && apart(a) && apart(b)) {   /* the load stepped: the means start again with the new current */
                m_sum = m_n = m_blocks = 0u;
                moved(now);
            }
            m_sum += (uint32_t)a + b;
            if (++m_n == CFG_FAST_MEAN_HALVES) {
                m_prev   = m_cur;
                m_cur    = (uint16_t)Fix::div<2u * CFG_FAST_MEAN_HALVES>(m_sum);
                m_blocks = m_blocks < 2u ? m_blocks + 1u : 2u;
                m_sum = m_n = 0u;
                uint16_t code;
                if (steady(code)) {
                    m_move = false;
                } else if (m_blocks == 2u) {
                    moved(now);
                }
            }
        }
        return !blocked(now);
    }

    /* MID stands still: the code it goes to. The mean of the last 0.2 ms, or, if the 47 uF still recharge (94 us, so each 0.1 ms
     * leaves 35 %), where that ends */
    bool steady(uint16_t &code) const
    {
        const int32_t d = (int32_t)m_cur - (int32_t)m_prev, a = d < 0 ? -d : d;
        code = (uint16_t)(a <= CFG_FAST_STILL_CODES ? ((uint32_t)m_cur + m_prev) / 2u : (uint32_t)((int32_t)m_cur + d * 136 / 256));
        return m_blocks == 2u && a <= CFG_FAST_STEADY_CODES;
    }

    /* Not standing still yet, and it went over the limit or moved only just before: a little more time, the wave is worth it.
     * A load that slept at 335 uA, under the limit, and fell to 170 went to LOW without it: 1.5 ms of swing [V] 26.1154 */
    bool settles(uint32_t now) const { return (m_any && now - m_big < CFG_FAST_SETTLE_US) || (m_move && now - m_moved < CFG_FAST_SETTLE_US); }

    bool blocked(uint32_t now)
    {
        if (m_len != 0u && now - m_from >= m_len) {
            m_len = 0u;
        }
        return m_len != 0u;
    }

private:
    bool apart(uint16_t x) const { return x > m_cur ? x - m_cur > CFG_FAST_STEP_CODES : m_cur - x > CFG_FAST_STEP_CODES; }
    void moved(uint32_t now)   /* the first time since it stood still: a load that never does waits once */
    {
        if (!m_move) {
            m_move  = true;
            m_moved = now;
        }
    }
    void block(uint32_t now, uint32_t us)
    {
        if (!blocked(now) || m_len - (now - m_from) < us) {
            m_from = now;
            m_len  = us;
        }
    }
    void seen(uint32_t now)   /* over LOW's limit */
    {
        if (!m_any || now - m_big > CFG_FAST_APART_US) {   /* a new one */
            m_twice = m_any && now - m_ep < CFG_FAST_TWICE_US;
            m_ep    = now;
        }
        m_any = true;
        m_big = now;
        block(now, m_twice ? CFG_FAST_AFTER_LOW_US : CFG_FAST_STEADY_US);
    }

    uint32_t m_from = 0u, m_len = 0u;   /* no LOW until then */
    uint32_t m_big = 0u, m_ep = 0u, m_trip = 0u;
    uint32_t m_sum = 0u, m_n = 0u, m_blocks = 0u, m_moved = 0u;
    uint16_t m_cur = 0u, m_prev = 0u;
    bool     m_any = false, m_twice = false, m_trips = false, m_hold = false, m_move = false;
};

/* The setting names the wrong parts.
 * New set, old fitted: the 200 R is read 4 ms before its bypass is off: nothing at first, then the load after all. Seen
 * CFG_PARTS_EMPTY_N times in a row: the old waits. Nothing and it stays so proves nothing: the load stopped, or it was an
 * output capacitor. Counted as proof it kept LOW shut until a restart [V] 26.1253. The load read in time once proves the
 * new parts for good.
 * Old set, new fitted: the gate's charge comes back through the 2 R, 1.2 mA for 40 us, and trips MID as soon as it asks for LOW,
 * for ever. CFG_PARTS_KICKS trips in a row that soon, then CFG_PARTS_LOOK_US in MID with nothing over the limit: no load does
 * that, MID stays. */
class PartsGuard {
public:
    void reset()   /* what is proven stays */
    {
        const bool s = m_sure;
        *this  = PartsGuard();
        m_sure = s;
    }
    void sure() { m_sure = true; }

    /* new set: LOW is read since now, raw code it has to pass; 0 = too little to tell */
    void expect(uint16_t code, uint32_t now)
    {
        m_code = code;
        m_us   = now;
        m_none = false;
    }
    /* a sample of LOW. true = the old parts are fitted */
    bool empty(uint16_t a, uint32_t now)
    {
        const uint32_t t = now - m_us;
        if (m_sure || m_code == 0u || a == 0u || t < CFG_PARTS_EMPTY_US) {
            return false;
        }
        if (a < m_code) {
            m_none = true;
            if (t > CFG_PARTS_LATE_US) {   /* it never came */
                m_code = 0u;
            }
            return false;
        }
        m_sure = !m_none && t < CFG_PARTS_SOON_US;
        return late(now);
    }
    /* the load is there: read, or it trips LOW as it comes. true = the old parts are fitted */
    bool late(uint32_t now)
    {
        const uint32_t t = now - m_us;
        if (m_sure || m_code == 0u || !m_none || t > CFG_PARTS_LATE_US) {
            return false;
        }
        m_code = 0u;
        m_n    = t > CFG_PARTS_SOON_US ? (uint8_t)(m_n + 1u) : (uint8_t)0u;
        return m_n >= CFG_PARTS_EMPTY_N;
    }

    /* old set: a trip out of LOW, sinceUs after the pins */
    void trip(bool early, uint32_t sinceUs, uint32_t now)
    {
        m_kicks = early && sinceUs < CFG_PARTS_KICK_US ? (m_kicks < CFG_PARTS_KICKS ? (uint8_t)(m_kicks + 1u) : m_kicks) : (uint8_t)0u;
        m_us    = now;
    }
    void lowHeld() { m_kicks = 0u; }   /* LOW came in: no kick */
    /* MID's samples. true = LOW is not taken */
    bool stay(uint16_t a, uint16_t b, uint16_t over, uint32_t now)
    {
        if (m_kicks == 0u || m_mid) {
            return m_mid;
        }
        if (now - m_us > CFG_PARTS_KICK_US && (a > over || b > over)) {   /* the load does it itself */
            m_kicks = 0u;
            return false;
        }
        if (m_kicks < CFG_PARTS_KICKS) {
            return false;
        }
        m_mid = now - m_us >= CFG_PARTS_LOOK_US;
        return true;
    }
    bool holdsMid() const { return m_mid; }

private:
    uint32_t m_us = 0u;
    uint16_t m_code = 0u;
    uint8_t  m_n = 0u, m_kicks = 0u;
    bool     m_mid = false, m_none = false, m_sure = false;
};
