/*
 * board/Relay.h - test stage S6: the output relays (netlist 2026-12-13).
 *
 *   RELAY_CTRL (PD9)       K1 coil low side: closes OUT+ to PWR_OUT, the output posts.
 *   RELAY_CTRL_FET (PA8)   RLY1 coil low side: PWR_OUT to 2 x 47 R in series to the RLY_FET drain.
 *   RLY_FET (PD11)         the discharge FET: with RLY1 closed, PWR_OUT sees about 94 R to GND.
 * RLY1 and RLY_FET are off at boot. 'dis 1' (test stage S11) turns the discharge path on: RLY1 coil, settle
 * CFG_DISCHARGE_RLY1_MS, RLY_FET. Off: RLY_FET first, then RLY1. Refused while EN_COS is high, VSET is not 0 or
 * K1 is closed. Runs at least CFG_DISCHARGE_MIN_MS (1 s), then stops below CFG_DISCHARGE_STOP_MV on SENSE+ (ADS1115 AIN0;
 * needs the sense lead on the cap, else the fixed 1 s) and at the 10 s guard
 * time-out CFG_DISCHARGE_MAX_MS (fault discharge_timeout). EN_COS, 'k1' and 'vout' are refused while it is on.
 *
 * 'k1 1' is refused unless EN_COS is high, the last self-test passed and none is running, and OUT+ (LDO_VOLT,
 * fresh) is within CFG_RELAY_WINDOW_MV of the setpoint and the posts are not charged above it (S11). K1 opens by itself when EN_COS goes low.
 * OVP and a failed self-test open it through openK1(). Never waits.
 * Auto discharge (setAutoDischarge, 'dis auto 1|0', default off): the one hook is the falling edge of EN_COS seen in
 * Relay::task(). Every way EN_COS ends (en cos 0, OVP, fold, supply drop) passes it, and the fault of a trip is
 * raised before and never hidden. It then starts the same discharge with the same interlocks, minimum and guard.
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
    static uint16_t    streamWord(uint32_t first);   /* StreamCorr::RelayLog, for the stream frame from first on */
    static const char *closeK1();   /* nullptr = closed, else why refused */
    static bool        k1Closed();
    static void        letDown();   /* output off by the user: K1 opens once OUT+ is down (board/LetDown.h) */
    static bool        holding();   /* ... and until then: LDO off, K1 closed */
    static bool        offTail();   /* output just switched off: the range switches are still driven (CFG_OFF_TAIL_MS) */

    static const char *dischargeOn();    /* nullptr = started, else why refused */
    static void        dischargeOff();   /* RLY_FET low, then RLY1 */
    static bool        discharging();
    static int32_t     dischargeMv();   /* SENSE+ while the discharge runs, 0 = it does not or was not read yet */    /* any part of the path is on or going off */
    static void        setAutoDischarge(bool on);   /* setting for the PC app and the panel; RAM only, off at boot */
    static bool        autoDischarge();
    static void        setDischargeMs(uint32_t ms);   /* longest pulse, CFG_DISCHARGE_MIN_MS..CFG_DISCHARGE_MAX_MS; RAM only */
    static uint32_t    dischargeMs();

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
