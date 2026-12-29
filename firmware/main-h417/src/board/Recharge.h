/*
 * board/Recharge.h - what flows through MID right after LOW: the drop over LOW's shunt charges the capacitor on OUT+, up to 42 mA, gone after
 * 0.05 ms. It follows from LOW's current before the change and from the time. RangeCmp takes it off MID's sample: HIGH only when
 * the rest is over MID's limit too (owner 12-29: the range goes by the corrected current). PORTABLE: test/recharge_test.cpp.
 *
 * It errs to one side only, so a load is never held back: the table lies under everything measured, LOW's level is the lower one of two,
 * the time runs early. A capacitor in the device takes charge too, so more flows and for longer: that counts as load, as it did before.
 */
#pragma once

#include <stdint.h>

#include "board/RechargeTab.h"

namespace Recharge {

constexpr uint32_t kZero = 1313u;    /* LOW at 0 */
constexpr uint32_t kMost = 54526u;   /* 520 uA: the table's last row */
constexpr uint32_t kEnd  = kZero + kMost + 2100u;   /* 540 uA. Over it LOW's shunt may never have come in, and then nothing flows: not known [lm24, 17.410474 s] */
constexpr uint32_t kN    = sizeof(kTab) / sizeof(kTab[0]);

/* MID codes, 0 at least: us behind MID's first reading, low the LOW code before the change. 0 for low: not known */
inline uint32_t codes(uint32_t low, uint32_t us)
{
    const uint32_t i = (us + 1u) / 2u;
    if (low < kZero || low > kEnd || i >= kN) {
        return 0u;
    }
    const int32_t r = kTab[i][0] + (int32_t)((uint32_t)kTab[i][1] * (low - kZero < kMost ? low - kZero : kMost) >> 12);
    return r > 0 ? (uint32_t)r : 0u;
}

}  // namespace Recharge
