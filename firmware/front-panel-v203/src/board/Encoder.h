/*
 * board/Encoder.h - the EC11 encoder on TIM3 encoder mode (FIRMWARE-LIST item 8).
 *
 * TIM3 counts every edge of A and B in hardware. Each edge also raises the TIM3 capture interrupt, which turns
 * counts into detents with acceleration the moment they land. task() hands the summed detents on at most every
 * 5 ms (PANEL_LINK.md ENC rule); until the link exists it prints them. The push switch is in the matrix (id 8).
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class Encoder {
public:
    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);
    static void           task();

    /** Detents since the last call, signed, after acceleration. Positive = clockwise. */
    static int32_t take();

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
