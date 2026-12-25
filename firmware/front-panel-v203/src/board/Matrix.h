/*
 * board/Matrix.h - the 5 x 5 key matrix (FIRMWARE-LIST item 7).
 *
 * Hardware scan: TIM1 steps at 2.7 kHz. DMA on its CC1 writes the GPIOB rows (BSHR), DMA on its CC2 reads the
 * columns (GPIOB INDR); an LED frame borrows TIM1 for about 0.8 ms; the DMA half/complete interrupt debounces each scan the moment it lands. ROW1 (PA11) is held
 * low as a level (no third DMA channel is free), so step 0 reads the SOFT keys. The POWER key (PA0) is on EXTI0, both
 * edges. What the scans and edges mean is include/key_logic.h, tested on the PC (test/host_tests.bat).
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
    static bool           framing();   /* an LED frame is going out: its DMA stands still while the core sleeps */
    static void           task();

    /** Takes one event: true with id and kind, false when none. */
    static bool        take(uint8_t &id, uint8_t &kind);
    static const char *name(uint8_t id);

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
