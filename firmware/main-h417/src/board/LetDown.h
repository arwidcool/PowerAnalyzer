/*
 * board/LetDown.h - after OUTPUT OFF the output relay stays closed until OUT+ is down, so the fall can be seen (owner 12-27).
 * Pure logic, test/letdown_test.cpp. The LDO is off: the unit gives nothing any more. A fault never waits: it opens the relay.
 * Over early when the voltage stands or rises: a battery or another supply at the posts, which must not stay connected.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

struct LetDown {
    bool     on = false;
    uint32_t startMs = 0u, lookMs = 0u, fromMv = 0u, lookMv = 0u, maxMs = 0u;

    void start(uint32_t ms, uint32_t mv, uint32_t longest)
    {
        maxMs   = longest;
        on      = true;
        startMs = lookMs = ms;
        fromMv  = lookMv = mv;
    }
    /* fresh: mv was measured just now. true = open the relay */
    bool done(uint32_t ms, uint32_t mv, bool fresh)
    {
        if (!fresh || mv <= CFG_LETDOWN_LOW_MV || mv > fromMv + CFG_LETDOWN_RISE_MV || ms - startMs >= maxMs) {
            return true;
        }
        if (ms - lookMs >= CFG_LETDOWN_LOOK_MS) {
            const bool stands = mv + CFG_LETDOWN_FALL_MV > lookMv;
            lookMs            = ms;
            lookMv            = mv;
            return stands;
        }
        return false;
    }
};
