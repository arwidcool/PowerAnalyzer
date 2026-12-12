/*
 * board/Pins.h - output controls with no pull resistor on the board, driven to their safe level.
 *
 * Every other output control has a pull resistor that holds it safe (bring-up manual, stage 2 table).
 * The rest of the MCU stays at its reset state until a module owns a pin. [HW] check on the board.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class Pins {
public:
    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);

    /** Every table pin to its safe level. The safe state (Ladder::safeState). */
    static void safeAll();

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
