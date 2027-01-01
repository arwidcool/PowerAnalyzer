/*
 * board/Clock.h - HSE 25 MHz [X1] -> PLL 400 MHz. V5F 400 MHz, HCLK (V3F, bus, peripherals) CFG_HCLK_HZ: 200 MHz,
 * 100 MHz with PA_HCLK_200 = 0. V5F 1 ms SysTick0.
 * V3F set the clock tree before it woke V5F: this rung only checks it.
 *
 * V3F's SystemInit() (v3f/main.cpp) sets the clock, V5F's main() (system/Arduino_h417.cpp) starts the tick before
 * setup(). So there is no begin(): this rung only reads both back. If HSE fails, SystemInit stays on HSI.
 */
#pragma once

#include <stddef.h>

#include "system/Ladder.h"

class Clock {
public:
    static Ladder::Status verify(char *detail, size_t n);
};
