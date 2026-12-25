/*
 * pa_lock.h - interrupts off for the life of the object, as they were after it. For state shared with an interrupt.
 */
#pragma once

#include <stdint.h>

#include "system/Arduino_h417.h"

struct IrqLock {
    uint32_t g;
    IrqLock()
    {
        __asm volatile("csrr %0, 0x800" : "=r"(g));
        __disable_irq();
    }
    ~IrqLock() { __asm volatile("csrw 0x800, %0" : : "r"(g)); }
};
