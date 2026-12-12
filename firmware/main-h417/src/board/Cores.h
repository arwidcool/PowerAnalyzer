/*
 * board/Cores.h - wakes the V5F core and checks it answers through the shared mailbox.
 *
 * V3F always boots first. V5F stays held until NVIC_WakeUp_V5F() with its start address (0x00020000, the
 * V5F image). No STOP-mode wait as in the WCH example: a missing V5F image must not hang the console.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class Cores {
public:
    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
