/*
 * board/Sense.h - puts the output on the asked voltage (owner 12-16: 0 to +0.5 mV over it) with one nudge, then keeps it.
 *
 * The slow ADC (Ads1115, 860 SPS) streams OUT_DIV (OUT+ / 8), or with 'sense 1' SENSE_DIV (SENSE+ / 8, at the load).
 * It is the reading that stays put with temperature [V]; the fast ADC and the setpoint path both drift about
 * 200 ppm while the board warms up (HW26-run-log). After a new set voltage one mean of CFG_VTRIM_N settled readings
 * gives one nudge, a trim that Setpoints adds to VSET in whole DAC codes. Then it is locked: only means
 * CFG_VTRIM_RELEASE_UV or more off the set voltage, CFG_VTRIM_RELEASE_TIMES in a row, give one more nudge (warm-up, a load).
 * Remote corrects until it is inside the band, then locks the same way.
 * Nothing is corrected while VSET ramps, in current limit, with the DUT holding OUT+ up, or for a raw VSET code.
 * The learned drift is carried to the next setpoint.
 * Remote: the trim stays within +-CFG_SENSE_MAX_DROP_V and under the OVP limit minus CFG_SENSE_OVP_GUARD_MV. An error past
 * the max (leads open or off), a pin at full scale or a lost stream: fault SENSE, back to OUT_DIV, retry after
 * CFG_SENSE_RETRY_MS. Never waits.
 */
#pragma once

#include <stdint.h>

#include "system/Console.h"

class Sense {
public:
    static void begin();                       /* the learned drift from before a reset */
    static void forget();                      /* ... is of no use any more: another calibration */
    static void task();
    static bool on();                          /* remote sense asked for */
    static bool enable(bool on);               /* false = the ADS1115 is down */
    static bool remote();                      /* correcting from the sense leads now */
    static bool open();                        /* the leads are not on the DUT: stays on OUT+ */
    static bool slowUv(int32_t &uv, uint32_t &means, uint32_t &epoch);   /* the last mean of OUT+, remote: of SENSE+; how many so far, how often the output moved */
    static void feed(int32_t ik);              /* every ms: the current, 1024 nA */
    static int32_t leadUv();                   /* the drop of the wires at the last 10 ms of current */
    static bool limiting();                    /* the current limit has the output */

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
