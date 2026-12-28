/*
 * board/Matrix.h - the 5 x 5 key matrix (FIRMWARE-LIST item 7).
 *
 * No timer and no DMA (owner 12-27). A contact is proved by a look at its row, a press by two (include/key_scan.h). The tick starts one
 * look at ROW2-ROW5 and one at ROW1 each millisecond, the ends of ADC groups time the steps. ROW1 is on in between: a SOFT key gives a
 * falling edge on EXTI10-14 and is looked at at once. TIM1 sends the lights' frames only.
 * The POWER key (PA0) is on EXTI0, both edges. What it all means is include/key_logic.h, tested on the PC (test/host_tests.bat).
 * Key ids are PANEL_LINK.md's (main-h417/DATA): SOFT1..5 = 0..4, SIDE1..3 = 5..7, ENC push = 8, OUTPUT = 9,
 * '.' = 10, DEL = 11, ENTER = 12, digit d = 16 + d, POWER = CFG_KEY_POWER_ID (down, up, long, no repeat).
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class Matrix {
public:
    enum Kind : uint8_t { Down = 1, Up = 2, Long = 3, Repeat = 4 };   /* PANEL_LINK.md KEY kind */

    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);
    static void           tick();        /* tick interrupt */
    static void           groupDone();   /* ADC interrupt */
    static void           lights();      /* tick interrupt, last */
    static bool           framing();   /* an LED frame is going out: its DMA stands still while the core sleeps */
    static void           task();

    /** Takes one event: true with id and kind, false when none. */
    static bool        take(uint8_t &id, uint8_t &kind);
    static const char *name(uint8_t id);

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
