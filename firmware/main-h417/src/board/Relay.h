/*
 * board/Relay.h - test stage S6: the output relays (netlist 2026-12-13).
 *
 *   RELAY_CTRL (PD9)       K1 coil low side: closes OUT+ to PWR_OUT, the output posts.
 *   RELAY_CTRL_FET (PA8)   RLY1 coil low side: PWR_OUT to 2 x 47 R in series to the RLY_FET drain.
 *   RLY_FET (PD11)         the discharge FET: with RLY1 closed, PWR_OUT sees about 94 R to GND.
 * RLY1 and RLY_FET are held off: no test stage uses the discharge path yet.
 *
 * 'k1 1' is refused unless EN_COS is high, the last self-test passed and none is running, and OUT+ (LDO_VOLT,
 * fresh) is within CFG_RELAY_WINDOW_MV of the setpoint. K1 opens by itself when EN_COS goes low.
 * OVP and a failed self-test open it through openK1(). Never waits.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class Relay {
public:
    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);
    static void           task();
    static void           safe();   /* all three off */

    static void        openK1();
    static const char *closeK1();   /* nullptr = closed, else why refused */
    static bool        k1Closed();

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
