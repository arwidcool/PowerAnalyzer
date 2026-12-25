/*
 * board/DriftFit.h - the correction of the set voltage, learned from the one nudge at each voltage and used for the next:
 * offset + slope x V + what is left, straight between 0.5 V points, so it has no steps. Carried as ppm alone, an offset of 0.7 mV learned at 3.3 V put
 * 8 V 1 mV and 15 V 2 mV off until their own nudge [V] 26.482. A two state Kalman filter in whole numbers, one step per
 * nudge: uV, ppm (uV per V) and volts, all products under 2^31. No hardware: test/driftfit_test.cpp.
 * known: the line learns less 3/4 of the rest known at that voltage (the fast ADC: its table leaves an error of its own at
 * each voltage, which pulled the line to and fro at every visit). Not all of it: nothing would hold the line, and hours at
 * one voltage let it wander off by 1.6 mV. The doubt has a limit: hours at one voltage overflowed it, up to 5 mV off at the
 * next. All found on the PC 12-24.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"
#include "pa_cold.h"

class DriftFit {
public:
    constexpr explicit DriftFit(int32_t pOff = CFG_DFIT_P_OFF, int32_t r = CFG_DFIT_R) : m_r(r), m_aa(pOff) {}

    int32_t uv(uint32_t mv) const { return line(mv) + rest(mv); }
    int32_t offUv() const { return m_a; }
    int32_t ppm() const { return m_b; }

    /* needUv: the correction this voltage asked for */
    PA_COLD_INL void learn(uint32_t mv, int32_t needUv, bool known = false)
    {
        const int32_t v = (int32_t)((mv + 500u) / 1000u);
        needUv = clip(needUv, CFG_VTRIM_MAX_MV * 1000);
        m_aa += m_aa < CFG_DFIT_P_OFF_MAX ? CFG_DFIT_Q_OFF : 0;
        m_bb += m_bb < CFG_DFIT_P_PPM_MAX ? CFG_DFIT_Q_PPM : 0;
        const int32_t ha = m_aa + v * m_ab, hb = m_ab + v * m_bb, s = ha + v * hb + m_r;   /* ha under 6e6 */
        const int32_t ka = ha * 256 / s, kb = hb * 256 / s;                                       /* gain x 256 */
        const int32_t e  = needUv - line(mv) - (known ? rest(mv) * 3 / 4 : 0);
        m_a  = clip(m_a + e * ka / 256, CFG_DFIT_OFF_MAX_UV);
        m_b  = clip(m_b + e * kb / 256, CFG_VTRIM_KEEP_PPM);
        m_aa = atLeast(m_aa - ka * ha / 256, CFG_DFIT_Q_OFF);
        m_bb = atLeast(m_bb - kb * hb / 256, CFG_DFIT_Q_PPM);
        m_ab -= ka * hb / 256;
        /* the two points around it move so that uv(mv) is what was asked for */
        const uint32_t k = at(mv);
        const int32_t  w = part(mv), u = 64 - w, g = (needUv - line(mv) - rest(mv)) * 64, d = u * u + w * w;   /* g * 64 under 3e8 */
        m_left[k]        = (int16_t)clip(m_left[k] + g * u / d, CFG_DFIT_LEFT_MAX_UV);
        m_left[k + 1u]   = (int16_t)clip(m_left[k + 1u] + g * w / d, CFG_DFIT_LEFT_MAX_UV);
    }

private:
    static constexpr uint32_t kNodes = 32u;   /* 0 to 15.5 V */
    static constexpr int32_t  clip(int32_t x, int32_t m) { return x > m ? m : x < -m ? -m : x; }
    static constexpr int32_t  atLeast(int32_t x, int32_t m) { return x < m ? m : x; }
    static constexpr uint32_t at(uint32_t mv) { return mv / 500u < kNodes - 2u ? mv / 500u : kNodes - 2u; }
    static constexpr int32_t  part(uint32_t mv)   /* 0 to 64: how far to the next point */
    {
        const uint32_t p = (mv - at(mv) * 500u) * 64u / 500u;
        return (int32_t)(p > 64u ? 64u : p);
    }
    int32_t rest(uint32_t mv) const
    {
        const uint32_t k = at(mv);
        return m_left[k] + (m_left[k + 1u] - m_left[k]) * part(mv) / 64;
    }
    int32_t line(uint32_t mv) const { return m_a + m_b * (int32_t)mv / 1000; }

    int32_t m_a = 0, m_b = 0;
    int32_t m_r, m_aa, m_ab = 0, m_bb = CFG_DFIT_P_PPM;
    int16_t m_left[kNodes] = {};
};
