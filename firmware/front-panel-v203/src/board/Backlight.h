/*
 * board/Backlight.h - the display backlight on TIM4 CH1, 25 kHz (FIRMWARE-LIST item 11).
 *
 * PWM_BACKLIGHT (PB6) drives the FET on LCD_LEDK: duty 0 = dark. Off at power-on and until the H417 (BACKLIGHT frame)
 * or the console sets a level (owner D4), and off again at power off and when the link is lost.
 * A restart with the power on (update, watchdog) keeps the level: the loader and begin() take it from Pins::light(). TIM4 also carries the fan on CH2 (item 12): timerStart() is shared.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class Backlight {
public:
    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);

    /** 0-100 %. Brightness to the eye: the duty is the square of the level. */
    static void    set(uint8_t percent);
    static uint8_t level();

    /** TIM4 at CFG_TIM4_HZ, counting. Safe to call more than once. */
    static void timerStart();
    /** The clock changed (Clock::task): same frequency and duty at the new one. */
    static void retune();

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
