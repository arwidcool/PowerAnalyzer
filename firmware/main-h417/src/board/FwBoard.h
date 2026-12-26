/*
 * board/FwBoard.h - the board side of net/FwUpdate: one flash operation at a time, when an update may run, 'fw' on the console.
 *
 * Flash (RM 46.5.4, 46.5.6): a sector erase takes 3 to 10 ms, a page 1.5 to 3 ms (DS Table 3-17). The manual does not say
 * what a flash read does meanwhile, so nothing reads it: the V5F waits in ITCM, its interrupt handlers and their data are
 * in RAM (tools/irq_flash.py), and the V3F runs from RAM (its flash code is start-up and card files, and V5F asked for none).
 * The watchdog and the power limit allow 30 ms without a main loop pass. The output is off during all of it.
 */
#pragma once

#include "system/Console.h"

namespace FwBoard {

void begin();
bool onTrial();   /* this start is one of the three a new firmware gets: the loader's watchdog runs */
extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace FwBoard
