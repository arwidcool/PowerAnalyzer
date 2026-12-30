/*
 * board/Sense.h - input and switched-output voltage, NTC and VREFINT (FIRMWARE-LIST items 4 and 13).
 *
 * ADC1 injected group, four channels (IN_PSU_V IN1, OUT_PSU_V IN4, NTC IN8, VREFINT IN17), started every
 * millisecond by the key scan, which also times its steps by shorter groups (group()). The end-of-group interrupt filters the four results and
 * classes the input the moment they land. VREFINT corrects the 3.3 V rail. Calibration runs as a state machine in
 * task(), one check per pass.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class Sense {
public:
    enum class Input : uint8_t { None, Usb5V, Good, Bad };   /* none, 4.5-5.5 V, 17.0-26.0 V, anything else */

    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);
    static void           task();
    static void           group(uint8_t n, bool take);   /* interrupts only: n conversions of 20 us, take = read all four */
    static bool           ready();                       /* calibrated: groups run */

    static bool     running();
    static uint32_t inMv();
    static uint32_t outMv();
    static uint32_t vddaMv();
    /** NTC node as a share of the 3.3 V rail, Q16 (0 = short, 65535 = open). */
    static uint32_t ntcQ16();
    /** Input class, held CFG_SENSE_HOLD_MS before it changes. */
    static Input    input();

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
