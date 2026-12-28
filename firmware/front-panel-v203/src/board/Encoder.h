/*
 * board/Encoder.h - the EC11 encoder on TIM3 encoder mode (FIRMWARE-LIST item 8).
 *
 * TIM3 counts every edge of A and B in hardware. task() reads the count on every pass, turns it into detents, one
 * step each, and sends the sum at most every 5 ms (PANEL_LINK.md ENC rule). The push switch is in the matrix (id 8).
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

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
