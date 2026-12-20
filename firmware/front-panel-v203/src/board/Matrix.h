/*
 * board/Matrix.h - the 5 x 5 key matrix (FIRMWARE-LIST item 7).
 *
 * One row per 1 ms tick (the tick hook, interrupts off): read the columns of the row driven since the last tick,
 * release it, drive the next. A full scan every 5 ms is debounced in the same hook (2 equal scans), with long press,
 * auto-repeat and the no-diode phantom rule. Events go into a ring; task() takes them out and reports them.
 * Key ids are PANEL_LINK.md's (main-h417/DATA): SOFT1..5 = 0..4, SIDE1..3 = 5..7, ENC push = 8, OUTPUT = 9,
 * '.' = 10, DEL = 11, ENTER = 12, digit d = 16 + d. The POWER key (PA0, own pin) is read on the same tick, id
 * CFG_KEY_POWER_ID: down, up and long, no repeat.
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
    static void           task();

    /** Takes one event: true with id and kind, false when none. */
    static bool        take(uint8_t &id, uint8_t &kind);
    static const char *name(uint8_t id);

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
