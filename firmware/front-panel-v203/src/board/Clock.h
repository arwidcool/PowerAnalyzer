/*
 * board/Clock.h - HSI 8 MHz to HSE 25 MHz x5 = 125 MHz, without waiting.
 *
 * begin() starts the crystal and returns WAIT. verify(), polled once per pass by the ladder, walks the steps:
 * HSE ready, PLL on and locked, console drained, then one switch that moves SYSCLK, the bus dividers, the console
 * divider and the tick together. task() watches HSE at run time.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class Clock {
public:
    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);
    static void           task();

    static uint32_t hclkHz();
    static uint32_t pclk1Hz();
    static uint32_t pclk2Hz();

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
