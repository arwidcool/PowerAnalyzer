/*
 * board/Cores.h - the two cores (owner 2026-12-14): V5F (this image) is the main core, V3F boots and runs the display.
 *
 * V3F set the clocks, VIO18 and its own pins, filled the mailbox magic, then woke this core at 0x00020000.
 * This rung tells V3F that V5F runs, then checks the V3F display loop answers: magic set and its beat moving.
 * A silent V3F is Degraded, never a hang: V5F sources, measures and protects without a display.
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
