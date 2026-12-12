/*
 * board/Clock.h - HSE 25 MHz [X1] -> PLL 400 MHz. V5F 400 MHz, V3F 100 MHz. The 1 ms SysTick0.
 *
 * SystemInit() (in main(), system/Arduino_h417.cpp) sets the clock and starts the tick before setup().
 * So there is no begin(): this rung only reads both back. If HSE fails, SystemInit stays on HSI.
 */
#pragma once

#include <stddef.h>

#include "system/Ladder.h"

class Clock {
public:
    static Ladder::Status verify(char *detail, size_t n);
};
