/*
 * The cause is the +3.3V supply: after a start it can drop out 6600 times a second and stays so, whatever the firmware
 * does; the next restart sets it right in about one of two (26.1046). So the first 0.3 s of a start look at it through
 * the chip's supply detector and restart at once when it is bad, before the output can go on. How often: `disturb`.
 *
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
