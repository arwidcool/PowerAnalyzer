/*
 * v5f/DisplayLink.h - the V5F side of the display (owner 2026-12-14: V3F runs the display, V5F everything else).
 *
 * Publishes the measured values for the live screen (seqlock in include/shared_mailbox.hpp, every
 * CFG_LIVE_PERIOD_MS), posts console requests to V3F ('lcd', 'shot') and reads its answers, watches the V3F beat
 * (FAULT_V3F_LOST) and the font load (FAULT_FONTS). 'shot' freezes V3F's frame buffer and sends it over the console
 * UART by DMA from V5F (src/display/Shot).
 * Touches shared SRAM only from task() and at most once per CFG_DISPLAY_POLL_MS: never a spin on the mailbox.
 */
#pragma once

#include <stdint.h>

#include "system/Console.h"

namespace DisplayLink {

void begin();   // after the ladder: owns EXTI15_8 (TE count), starts the beat watch
void task();

extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace DisplayLink
