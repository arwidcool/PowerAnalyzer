/*
 * board/RtcRun.h - the panel's clock between two answers of the panel: its last time and the milliseconds since.
 */
#pragma once

#include <stdint.h>

struct RtcRun {
    uint32_t s, ms;   /* Unix seconds, and millis() at that time */

    uint32_t at(uint32_t nowMs)   /* moves on with every look: millis() starts again every 49.7 days */
    {
        const uint32_t d = (nowMs - ms) / 1000u;
        s += d;
        ms += d * 1000u;
        return s;
    }
};
