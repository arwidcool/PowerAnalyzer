/*
 * board/DebugUart.h - the console port: USART7 on [H1] pins 5 and 7. Debug opens it (system/Hal_h417.cpp).
 */
#pragma once

#include <stddef.h>

#include "system/Ladder.h"

class DebugUart {
public:
    static Ladder::Status verify(char *detail, size_t n);
    static void           suspend();
    static void           resume();
};
