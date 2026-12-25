/*
 * board/CcTrim.h - CC mode: the unit's own calibrated reading corrects the limit. A mean of CFG_CC_TRIM_WIN_US, one step.
 * Pure logic, moved out of Setpoints::ccSample as it was; new is `step`: a sequence that changes its limit starts over, so a mean
 * over two limits never corrects one of them. test/ccmode_test.cpp tests it.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

class CcTrim {
public:
    int32_t ua() const { return m_ua; }
    void    clear() { m_ua = 0; }

    /* Every current reading. inCc: the limit has held the output long enough. step: counts the limit changes of a sequence.
     * true = ua() changed. */
    bool sample(uint32_t now, uint32_t ua, uint32_t limit, uint32_t step, bool inCc)
    {
        if (step != m_step) {
            m_step   = step;
            m_stepUs = now;
            m_new    = true;
        }
        m_new = m_new && now - m_stepUs < CFG_CC_TRIM_WAIT_TICKS * CFG_CC_TICK_US;
        if (!inCc || m_new) {
            m_n    = 0u;
            m_mean = 0u;
            return false;
        }
        if (m_n == 0u) {
            m_fromUs = now;
            m_sum    = 0u;
        }
        m_sum += ua >> 4;
        m_n++;
        if (now - m_fromUs < CFG_CC_TRIM_WIN_US) {
            return false;
        }
        const uint32_t mean  = m_sum / m_n * 16u;
        const int32_t  err   = (int32_t)limit - (int32_t)mean;
        const int32_t  size  = err < 0 ? -err : err;
        const uint32_t move  = mean > m_mean ? mean - m_mean : m_mean - mean;
        const bool     still = m_mean != 0u && move < CFG_CC_TRIM_STEADY_UA + (limit >> 8);
        m_n    = 0u;
        m_mean = mean | 1u;   /* no current is a mean too */
        if (!still) {
            return false;   /* the load is still on its way */
        }
        if (size > CFG_CC_TRIM_MAX_UA + (int32_t)(limit >> 4) && ((err > 0 && m_ua < 0) || (err < 0 && m_ua > 0))) {
            m_ua = 0;   /* the correction itself may hold it there: -12 mA at a limit of 20 mA gave no current for good [V] 12-23 */
            return true;
        }
        if (size < CFG_CC_TRIM_DEAD_UA || size > CFG_CC_TRIM_MAX_UA + (int32_t)(limit >> 4)) {
            return false;   /* close enough, or something else than the limit holds the current */
        }
        const int32_t t = m_ua + err * 3 / 4;
        m_mean = 0u;
        m_ua   = t > CFG_CC_TRIM_MAX_UA ? CFG_CC_TRIM_MAX_UA : t < -CFG_CC_TRIM_MAX_UA ? -CFG_CC_TRIM_MAX_UA : t;
        return true;
    }

private:
    int32_t  m_ua = 0;
    uint32_t m_mean = 0u, m_fromUs = 0u, m_n = 0u, m_sum = 0u;   /* the sum in 16 uA: 50 ms of 5 A fit. m_mean 0 = none */
    uint32_t m_step = 0u, m_stepUs = 0u;
    bool     m_new = false;
};
