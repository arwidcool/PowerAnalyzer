/*
 * board/Fan.h - the fan (PWM drive, tach) and the NTC temperature (FIRMWARE-LIST items 12 and 13).
 *
 * TIM4 CH2 at 25 kHz on PB7 into the RC filter and linear stage (0 = stopped). Tach on EXTI9: each edge is stamped
 * in its interrupt, rpm from the median of the last 4 periods. NTC: the Sense ADC group, 10 k B3950 by table.
 * AUTO: starts at 35 C, 20-100 % up to 60 C, stops at 32 C, full on a sensor fault; 0 while the instrument is off.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class Fan {
public:
    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);
    static void           task();

    /** NTC in 0.1 C; false on an open or shorted sensor. */
    static bool     tempC10(int16_t &t);
    static uint32_t rpm();
    static bool     stalled();
    static uint8_t  duty();                /* PWM percent now */
    static void     retune();              /* after Backlight::retune(): duty for the new TIM4 period */
    static void     mode(uint8_t m);       /* 0-100 fixed percent, CFG_FAN_AUTO = from the NTC */

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
