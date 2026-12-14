/*
 * board/Display.h - the display on the board (F23/F24): framebuffer, panel, shot, and their console commands.
 *
 * No boot rung yet: begin() only sets up the framebuffer in RAM (no pin, no bus). 'lcd init' starts the bus and
 * the panel. Drawing and 'shot' work without a panel: the frame is in RAM.
 * The portable driver is src/display (Ili9488, Gfx, TestScreens, Shot); the bus is board/LcdBus_h417.
 */
#pragma once

#include <stdint.h>

#include "system/Console.h"

namespace Display {

void begin();   /* RAM only: framebuffer and Gfx */
void task();    /* every loop pass: panel script, flush, shot */

extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace Display
