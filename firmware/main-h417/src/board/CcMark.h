/*
 * board/CcMark.h - the OUT+ mark for CC mode while the set voltage moves by itself (battery, sequence). Pure logic: the
 * CcDamp interrupt calls it every CFG_CC_TICK_US, test/ccmode_test.cpp tests it.
 *
 * OUT+ under the mark = the current limit has the output. A fixed setpoint has a fixed mark; a moving one needs a mark that OUT+
 * is never under while the voltage loop has it. OUT+ comes after the setpoint, so the mark is a copy of the setpoint that goes
 * down with it at once and up through two low-passes, each slower than the output's own (3.3 and 5.2 ms).
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

class CcMark {
public:
    /* The line from setpoint codes to OUT+ codes x 16, from two calibrated points. Main loop. */
    void line(uint32_t code1, uint32_t mv1, uint32_t code2, uint32_t mv2)
    {
        m_k = (int32_t)((mv2 - mv1) * (2u * CFG_CC_CODE16_MV_Q10) / (code2 - code1));   /* x 2048, 16.2 V at most */
        m_b = (int32_t)(((int64_t)((int32_t)mv1 - (int32_t)CFG_CC_OUT_UNDER_MV) * CFG_CC_CODE16_MV_Q10) >> 10) -
              (int32_t)(((int64_t)code1 * m_k) >> 11);
    }
    void reset(uint32_t want) { m_a = m_c = want << 12; }

    /* want: the setpoint, codes. Returns CcDamp's `below`, 0 = never in CC. */
    uint32_t step(uint32_t want)
    {
        const uint32_t w = want << 12;
        m_a = w <= m_a ? w : m_a + ((w - m_a) >> CFG_CC_MARK_SHIFT);
        m_c = m_a <= m_c ? m_a : m_c + ((m_a - m_c) >> CFG_CC_MARK_SHIFT);
        const int32_t v = (int32_t)(((m_c >> 12) * (uint32_t)m_k) >> 11) + m_b;
        return v > 0 ? (uint32_t)v : 0u;
    }

private:
    uint32_t m_a = 0u, m_c = 0u;   /* codes x 4096 */
    int32_t  m_k = 0, m_b = 0;
};
