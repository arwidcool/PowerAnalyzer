/*
 * board/Vio.h - the VIO18 I/O domain. On this board VIO18 is hard-tied to VDDIO (+3.3V).
 *
 * The die starts believing VIO18 is 1.8 V (no pull-down on XO). RM PWR_CTLR note: with VIO18 shorted to
 * VDDIO, firmware turns the internal LDO off (VSEL_VIO18 = 111b, VIO_SW_CR = 1). begin() runs in main()
 * before any pin is set up. verify() reads the register back.
 */
#pragma once

#include <stddef.h>

#include "system/Ladder.h"

class Vio {
public:
    static void           begin();
    static Ladder::Status verify(char *detail, size_t n);
};
