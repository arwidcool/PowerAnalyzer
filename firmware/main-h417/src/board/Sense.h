/*
 * board/Sense.h - F15 remote sense (test stage S13): the load voltage at the sense leads matches the setpoint.
 *
 * Off at boot ('sense 1' turns it on). On: Ads1115 streams AIN0 SENSE_DIV (SENSE+ / 8) on the RDY_AD interrupt.
 * Every CFG_SENSE_PERIOD_MS (the tap settling time) with a settled sample, the error (setpoint - SENSE+) moves
 * a trim that Setpoints adds to VSET. The trim stays within +-CFG_SENSE_MAX_DROP_V and under the OVP limit
 * minus CFG_SENSE_OVP_GUARD_MV. An error past the max (leads open or off), a pin at full scale or a lost
 * stream: trim 0 (local sense), fault SENSE, retry after CFG_SENSE_RETRY_MS. Never waits.
 */
#pragma once

#include <stdint.h>

#include "system/Console.h"

class Sense {
public:
    static void task();
    static bool on();
    static bool enable(bool on);               /* false = the ADS1115 is down */
    static bool remote();                      /* trimming from the sense leads now */
    static bool dropMv(int32_t &mv);           /* OUT+ - SENSE+ from the last scan, if there is one */

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
