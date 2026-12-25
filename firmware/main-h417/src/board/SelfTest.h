/*
 * board/SelfTest.h - test stage S5: the OUT+ buffer self-test (CURRENT-SPEC 3aa, mandatory).
 *
 * A dead OUT+ buffer makes the CV loop, the ADS1115 and the fast ADC all read zero while the output runs to the
 * LDO ceiling. The only independent path is SENSE+_BUF. CAL_VOLT_MOS (PD3, 300 R to the photo-MOS LED) closes the
 * photo-MOS across OUT+ and SENSE+; after CFG_ADS_SETTLE_MS, SENSE_DIV (AIN0) and OUT_DIV (AIN1) must agree
 * within CFG_SELFTEST_TOL_PPM (floor CFG_SELFTEST_FLOOR_UV). The cal switch goes back to where it was.
 *
 * Inside 'en cos 1' (SourceEnable asks requestEnable()):
 *   A  LDO off: the test runs; FAIL = enable refused.
 *   B  A passed: EN_COS high at VSET 0, test again after the settle; FAIL = EN_COS low, VSET 0, K1 open.
 *      A dead buffer shows here: OUT+ runs up, SENSE+ follows it, OUT_DIV stays at 0.
 * While the LDO is on and K1 closed it re-runs every CFG_SELFTEST_PERIOD_MS, same action on FAIL. Never waits.
 * Charged posts (S11): with K1 open the limit allows the drop across the cal switch, and SENSE+ is read every
 * CFG_SELFTEST_POSTS_MS with the switch open, so 'k1 1' knows the voltage on the posts.
 * The switch closes onto the posts only within CFG_SELFTEST_POSTS_MAX_MV of OUT+: the posts are read first.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class SelfTest {
public:
    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);
    static void           task();
    static void           safe();   /* cal switch open, any run dropped */

    static void        cal(bool on);
    static bool        calOn();
    static const char *requestEnable();   /* nullptr = test started, EN_COS follows if it passes */
    static void        cancelEnable();    /* 'en cos 0' before phase A ended: EN_COS stays low */
    static bool        running();
    static uint32_t    postsMv();         /* SENSE+ at the last reading with K1 open, UINT32_MAX = none yet */
    static void        postsForget();   /* the next postsMv() is a new reading */
    static bool        passed();          /* the last run with the LDO on passed */

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
