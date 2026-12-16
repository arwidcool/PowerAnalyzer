/* pa_age.h - the one way to ask how old a time stamp is.
 *
 * An interrupt can write the stamp while task code asks. With the clock read first, a stamp written in between is
 * newer than the clock: the age wraps to 49 days and a brand-new value looks far too old (HW26-run-log 26.41, 26.42,
 * 26.48). So: the stamp first, then the clock. A `now` taken earlier in the pass has the same flaw.
 */
#pragma once
#include <stdint.h>

#include "system/Arduino_h417.h"

inline uint32_t msSince(const volatile uint32_t &stamp)
{
    const uint32_t t = stamp;
    return millis() - t;
}

inline uint32_t usSince(const volatile uint32_t &stamp)
{
    const uint32_t t = stamp;
    return micros() - t;
}
