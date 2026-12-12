/*
 * board_faults.h - runtime fault codes 32..63.
 *
 * Codes 0..31 are ladder rungs (src/v3f/Ladder.cpp). APPEND ONLY - a code number is permanent once logged.
 */
#pragma once

#include <stdint.h>

#include "system/Fault.h"

enum FaultCode : uint8_t {
    FAULT_V5F_LOST = 32,   /* V5F heartbeat stopped; arg = seconds since the last beat */
};

/** A code's declared severity - the single source of truth, so a raise() site does not repeat it. */
Fault::Sev faultRuntimeSeverity(uint8_t code);
