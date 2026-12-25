/*
 * net/CmdTurn.h - commands take turns. One command runs 1 to 2 ms (its code is in flash); a console line, a SCPI question
 * and a page request in the same main loop pass added up to 7 ms. Now a pass that has used its time starts no further
 * one: it runs in the next pass, after CFG_PASS_HOLD passes in any case. Pure: test/rxring_test.cpp.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

template <uint8_t N> struct CmdTurn {
    uint8_t held[N];

    bool go(uint8_t who, uint32_t spentUs)
    {
        if (spentUs < CFG_PASS_CMD_US || held[who] >= CFG_PASS_HOLD) {
            held[who] = 0u;
            return true;
        }
        held[who]++;
        return false;
    }
};
