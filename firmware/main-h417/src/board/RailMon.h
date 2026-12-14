/*
 * board/RailMon.h - F17 rail monitors (test stage S15): PSU_VMON on the MCU's own ADC2, plus PSU_OK, USB_DET, PD_OK.
 *
 * PSU_VMON (PA6 = ADC_IN6) = 24 V in x 0.0833 (buffered, the same net as TPC51701 IN4). ADC2, 12 bit, VREFP on
 * +2.5_VREF: 2.5 V at the pin is 30 V in. One software-started conversion every CFG_RAILS_PERIOD_MS, started
 * and read once per task() pass. Never waits. Protect uses it when the TPC51701 reading is missing, and the two
 * readings are compared (fault RAILS).
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class RailMon {
public:
    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);
    static void           task();

    static bool vinMv(uint32_t &mv, uint32_t maxAgeMs);   /* 24 V input, if the reading is fresh */

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
