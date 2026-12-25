/*
 * board/Disturb.h - watches the sample stream for the disturbed state (board/DisturbLogic.h) and raises FAULT_DISTURBED.
 * It is there from the start and at any time later, output on or off. The fault goes only when the state is gone for
 * CFG_DISTURB_GONE_N samples; cleared by hand while it is still there, it comes back.
 */
#pragma once

#include <stdint.h>

#include "system/Console.h"

namespace Disturb {

void task();

extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace Disturb
