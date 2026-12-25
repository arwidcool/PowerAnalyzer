/*
 * reset_rule.h - what the RCC_RSTSCKR reset flags mean, for the loader and the firmware (RM 3.4.10).
 *
 * The flags are only cleared by software (RMVF), so several can be set together. The firmware clears them at every
 * start: a power-on flag therefore always means that power was gone since the last start, whatever else is set.
 * Bench 12-24: 24 V cut and back, watchdog flag set, RAM lost. The watchdog flag was read first, so the panel took
 * the saved "on" and came on by itself. Plain bits: also built on the PC, test/reset_test.cpp.
 */
#pragma once

#include <stdint.h>

namespace ResetRule {

constexpr uint32_t kPin = 1u << 26, kPor = 1u << 27, kSoft = 1u << 28, kIwdg = 1u << 29, kWwdg = 1u << 30, kLpwr = 1u << 31;

enum Cause : uint8_t { Unknown = 0, PowerOn, LowPower, Watchdog, Software, Pin };

constexpr Cause cause(uint32_t f)
{
    return f & kPor             ? PowerOn
           : f & kLpwr          ? LowPower
           : f & (kWwdg | kIwdg) ? Watchdog
           : f & kSoft          ? Software
           : f & kPin           ? Pin
                                : Unknown;
}

/* PWR_HOLD goes back to its saved level only after a reset with the power on all the time. */
constexpr bool keepsPower(uint32_t f) { return cause(f) == Watchdog || cause(f) == Software; }

}  // namespace ResetRule
