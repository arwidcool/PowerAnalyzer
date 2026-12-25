/*
 * reset_rule.h - what the RCC_RSTSCKR reset flags mean (RM 3.4.11), for both cores. Same rule as the front panel's.
 *
 * Only software clears the flags (RMVF), so several can stand together, and V5F clears them at every start: a power-on
 * flag means that power was gone, whatever else is set. The front panel read its watchdog flag first and came on by
 * itself after a power cut (FP.55). Plain bits: also built on the PC, test/watch_test.cpp.
 */
#pragma once

#include <stdint.h>

namespace ResetRule {

constexpr uint32_t kPin = 1u << 26, kPor = 1u << 27, kSoft = 1u << 28, kIwdg = 1u << 29, kWwdg = 1u << 30, kLockUp = 1u << 31;

enum Cause : uint8_t { Unknown = 0, PowerOn, LockUp, Watchdog, Software, Pin };

constexpr Cause cause(uint32_t f)
{
    return f & kPor               ? PowerOn
           : f & kLockUp          ? LockUp
           : f & (kWwdg | kIwdg)  ? Watchdog
           : f & kSoft            ? Software
           : f & kPin             ? Pin
                                  : Unknown;
}

}  // namespace ResetRule
