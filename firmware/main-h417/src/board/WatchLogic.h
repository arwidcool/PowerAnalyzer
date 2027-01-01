/*
 * board/WatchLogic.h - when the watchdog acts. Pure logic, counted in 1 ms ticks: test/watch_test.cpp.
 *
 * The tick interrupt counts how long ago the main loop ended a pass, and how long ago the LDO heat guard (F22) worked with fresh
 * readings while the LDO is on. Either over CFG_WDG_STALE_MS: the interrupt switches the output off itself.
 * The hardware watchdog behind it is fed at the end of a pass, only after a new tick: a dead interrupt starves it too.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

namespace WatchLogic {

enum What : uint8_t { None = 0, Loop, Power };

/* One writer at a time: the interrupt adds, the main loop only stores 0, so no lock. */
struct Logic {
    volatile uint16_t loopMs, powerMs, loopPeak, powerPeak;
    volatile uint8_t  fired;    /* What, until the main loop takes it */
    volatile bool     newMs;

    /** Tick interrupt. Not None: record it, and with the LDO on switch the output off. Once per event. */
    What tick(bool ldoOn)
    {
        const uint16_t l = loopMs < 0xFFFFu ? (uint16_t)(loopMs + 1u) : loopMs;
        const uint16_t p = !ldoOn ? (uint16_t)0u : powerMs < 0xFFFFu ? (uint16_t)(powerMs + 1u) : powerMs;
        newMs   = true;
        loopMs  = l;
        powerMs = p;
        if (l > loopPeak) {
            loopPeak = l;
        }
        if (p > powerPeak) {
            powerPeak = p;
        }
        if (fired != None || (l != CFG_WDG_STALE_MS && p < CFG_WDG_STALE_MS)) {
            return None;
        }
        const What w = l >= CFG_WDG_STALE_MS / 2u ? Loop : Power;   /* a held loop stops the limit first: the loop is the cause */
        if (ldoOn) {
            fired = w;
        }
        return w;
    }
    void powerOk() { powerMs = 0u; }
    /** End of a main loop pass. True: feed the hardware watchdog. Never while a trip waits to be taken. */
    bool passEnd()
    {
        loopMs = 0u;
        if (!newMs || fired != None) {
            return false;
        }
        newMs = false;
        return true;
    }
    What take()
    {
        const What w = (What)fired;
        if (w != None) {
            powerMs = 0u;
            fired   = None;
        }
        return w;
    }
};

}  // namespace WatchLogic
