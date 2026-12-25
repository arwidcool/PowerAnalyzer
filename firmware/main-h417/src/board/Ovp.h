/*
 * board/Ovp.h - test stage S5: the firmware over-voltage window (CURRENT-SPEC 3g: software + relay only).
 *
 * While the buck is on (EN_LMR high), task() checks LDO_VOLT (TPC51701 IN3, OUT+_BUF x 0.153976): every sample of the
 * running stream (400 kSPS), or one read per CFG_OVP_PERIOD_US with the stream off:
 *   LDO on   OUT+ over the limit ('ovp <V>'), or over the setpoint window: envelope + CFG_OVP_MARGIN_MV
 *            + CFG_OVP_MARGIN_PPM. The envelope follows the VSET code in the DAC up at once and down at
 *            CFG_OVP_FALL_MV_PER_MS, but not below an OUT+ that the DUT side holds up (K1 or the cal switch closed,
 *            the LDO sourcing nothing). A setpoint over the limit trips before the output gets there.
 *   LDO off  OUT+ over the limit: a shorted pass element. EN_LMR goes low too.
 * Trip: EN_COS low, VSET 0, K1 open (RELAY_CTRL low), FAULT_OVP. CFG_OVP_TRIP_COUNT samples in a row.
 * Relay is mechanical: milliseconds. A dead OUT+ buffer is invisible here: SelfTest covers it.
 * K1 belongs to board/Relay: openK1() goes through it.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class Ovp {
public:
    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);
    static void           task();
    static void           safe();   /* K1 open */

    static bool     ready();         /* the TPC51701 answers: the window can see OUT+ */
    static void     openK1();
    static void     contact(bool on);                    /* K1 closes at VSET 0: a rise of OUT+ is the posts' charge */
    static uint32_t limitMv();
    static bool     setLimit(uint32_t mv);                /* false = out of range */
    static uint32_t codeMv(uint16_t code);                /* OUT+ for a VSET code, uncalibrated */
    static uint32_t targetMv();                          /* OUT+ for the VSET target, uncalibrated */
    static bool     outMv(uint32_t &mv, uint32_t maxAgeMs);   /* last LDO_VOLT reading as OUT+, if fresh */

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
