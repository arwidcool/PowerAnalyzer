/*
 * board/Rtc.h - the on-chip RTC on LSE, Unix seconds (FIRMWARE-LIST item 14).
 *
 * Start-up, sync and writes are a state machine in task(), one check per pass. Never a backup-domain reset: it would
 * wipe the saved PWR_HOLD and the time. Valid = set by the H417 (RTC_SET) or the console since the cell was fitted.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class Rtc {
public:
    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);
    static void           task();

    static bool     running();
    static bool     valid();
    static uint32_t epoch();
    /** Queues a write; task() applies it when the RTC is free. */
    static void     set(uint32_t epoch);

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
