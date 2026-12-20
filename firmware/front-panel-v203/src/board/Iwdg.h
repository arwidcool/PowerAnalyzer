/*
 * board/Iwdg.h - the independent watchdog (FIRMWARE-LIST item 15). Started by its rung, fed by task() once per loop
 * pass, so a hung loop resets the MCU. PWR_HOLD survives that reset through BKP DATAR1 (Pins).
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class Iwdg {
public:
    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);
    static void           task();

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
