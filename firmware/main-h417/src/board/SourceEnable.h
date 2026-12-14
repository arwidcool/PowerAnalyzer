/*
 * board/SourceEnable.h - test stage S2: the output pre-regulator (LMR51450, VPRE) enable and its power good.
 *
 * Boot state: EN_LMR and EN_COS driven low. Pull-downs alone are not trusted (S1 1.9c).
 * Order (CURRENT-SPEC req #22): EN_LMR on before EN_COS, EN_COS off before EN_LMR.
 * EN_COS on needs: buck on, PG_LMR high, ISET set from the console since power-up, VSET at 0 (it then ramps),
 * and the OUT+ buffer self-test (SelfTest): 'en cos 1' starts it, EN_COS goes high only if it passes.
 * EN_COS drops by itself if PG_LMR falls.
 * PG_LMR is an input on its 10 k pull-up. task() watches it and reports each change with the time since the
 * last enable or disable. Never waits.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class SourceEnable {
public:
    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);
    static void           task();   /* reports PG_LMR edges */
    static void           safe();   /* EN_LMR low */

    static void        lmr(bool on);         /* off turns EN_COS off first */
    static const char *cos(bool on);         /* nullptr = done (on: self-test started), else why refused */
    static const char *cosApply();           /* EN_COS high after the self-test: same checks, no test */
    static bool        cosOn();
    static bool lmrOn();
    static bool lmrGood();

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
