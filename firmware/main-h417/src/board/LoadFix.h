/*
 * board/LoadFix.h - the fast ADC reads OUT+ a little off with a load on: an offset and a slope with the current, both by the
 * voltage. Against the slow ADC, HIGH range: up to 3.9 mV at 1.5 A, one line per voltage fits it to 0.12 mV [V] 26.541.
 * Without it MEAS was off until VoltTrim had learned it again, about 2 s after every load step. test/loadfix_test.cpp.
 */
#pragma once

#include <stdint.h>

#include "board/CalMath.h"
#include "board_config.h"
#include "fixmath.h"

namespace LoadFix {

/* a step of 2.048 V, from 0. uV, and uV per 1.024 A */
constexpr int16_t kOff[CFG_LOADFIX_N]   = CFG_LOADFIX_OFF_UV;
constexpr int16_t kSlope[CFG_LOADFIX_N] = CFG_LOADFIX_SLOPE_UV;

/* uV to add to the fast reading in HIGH */
inline int32_t uv(uint32_t outUv, uint32_t ma)
{
    const uint32_t mv = Fix::div<1000u>(outUv), i = ma < 4000u ? ma : 4000u;
    return -CalMath::codeTab(kOff, CFG_LOADFIX_N, 11u, mv) - (CalMath::codeTab(kSlope, CFG_LOADFIX_N, 11u, mv) * (int32_t)i >> 10);
}

}  // namespace LoadFix
