/*
 * board_faults.h - runtime fault codes 32..63. Codes 0..31 are the ladder rungs (src/panel/Ladder.cpp).
 * Append only: the number is stored in the fault log.
 */
#pragma once

#include <stdint.h>

enum FaultCode : uint8_t {
    FAULT_HSE_LOST = 32,   /* crystal stopped: CSS moved every clock to HSI 8 MHz; arg = seconds up */
};
