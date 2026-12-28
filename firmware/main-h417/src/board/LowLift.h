/*
 * board/LowLift.h - the set voltage helps the change to LOW. Pure logic: test/lowlift_test.cpp.
 *
 * As the 200 R comes in, the LDO has to rise by its drop, up to 0.1 V, and the slow voltage loop takes 10 ms with a swing of
 * 40 %. A short smooth wave added to the set voltage does it in 0.3 ms: up, down, back to 0. One value every CFG_CC_TICK_US, in
 * proportion to the current, its shape by the output voltage, and a small fixed part for the gate charge (LowLiftTable.h).
 * At the end the set voltage is what it was, to the code.
 */
#pragma once

#include <stdint.h>

#include "board/LowLiftTable.h"

class LowLift {
public:
    /* vset: the DAC's code now. ua: the current the 200 R will carry. false = no room under the DAC's end, or nothing to do */
    bool start(uint32_t vset, uint32_t ua)
    {
        m_on = false;
        if (ua < CFG_LIFT_MIN_UA || ua > CFG_LIFT_MAX_UA) {
            return false;
        }
        uint32_t r = 0u;
        while (r + 2u < kLiftRows && vset >= kLiftAt[r + 1u]) {
            r++;
        }
        const uint32_t lo = kLiftAt[r], hi = kLiftAt[r + 1u], at = vset < lo ? lo : vset > hi ? hi : vset;
        m_w  = ((at - lo) * kLiftInv[r]) >> 16;
        m_w  = m_w > 256u ? 256u : m_w;
        m_r  = (uint8_t)r;
        m_ua = (ua * 1049u) >> 10;   /* x 1.024: the table is codes for 1024 uA */
        if (vset + ((kLiftPeak * m_ua) >> 10) + kLiftFixedPeak > CFG_LIFT_CODE_MAX) {
            return false;
        }
        m_k  = 0u;
        m_on = true;
        return true;
    }
    bool on() const { return m_on; }
    void stop() { m_on = false; }

    /* the next value, codes over the set voltage. 0 and off after the last one */
    int32_t next()
    {
        if (!m_on) {
            return 0;
        }
        if (m_k == kLiftN) {
            m_on = false;
            return 0;
        }
        const int32_t a = kLift[m_r][m_k], b = kLift[m_r + 1u][m_k], c = kLiftFixed[m_k];
        m_k++;
        const int32_t s = (a * (int32_t)(256u - m_w) + b * (int32_t)m_w) >> 8;
        return ((s * (int32_t)m_ua + 512) >> 10) + c;
    }

private:
    uint32_t m_w = 0u, m_ua = 0u;
    uint8_t  m_r = 0u, m_k = 0u;
    bool     m_on = false;
};
