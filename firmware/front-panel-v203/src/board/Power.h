/*
 * board/Power.h - POWER key on/off and the POWER LED colour (FIRMWARE-LIST items 5 and 6).
 *
 * Off: a short press switches on (PWR_HOLD high) only when the input is 19.5-25.5 V or 4.5-5.5 V. On: a short press
 * tells the H417 "going down" and switches off at its STATE 2 or after CFG_PWR_ACK_MS; holding CFG_PWR_FORCE_OFF_MS
 * switches off at once. LED: yellow 5 V, pulsing yellow PD failed, red bad input, blue good and off, green H417 good.
 * Key LEDs stay dark until the H417 says good.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class Power {
public:
    enum class Host : uint8_t { None = 0, Good = 1, GoingDown = 2, Fault = 3 };   /* PANEL_LINK STATE */

    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);
    static void           task();

    /** POWER key event from the matrix (Matrix::Kind). */
    static void key(uint8_t kind, uint32_t ms);
    /** One short press (key or console `power on|off`); false when the input cannot switch on. */
    static bool press(uint32_t ms);
    /** STATE from the H417; Host::None when the link is lost. */
    static void host(Host s);
    static bool on();
    /** POWER frame kind for the H417 (1 short, 2 long, 3 release), or 0. */
    static uint8_t takeNotice();

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
