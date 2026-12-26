/*
 * v5f/PanelUi.h - the main core's side of the front panel screens (V3F draws them: display/PanelScreen).
 * It makes the 100 ms readings and the charge and energy totals, carries out what the keys ask for (through ScpiDev, so
 * the panel, SCPI and the console share one set of interlocks), acts on the OUTPUT key itself, and runs the sweep.
 */
#pragma once

#include <stdint.h>

#include "system/Console.h"

namespace PanelUi {

void task();
/** A key event from the panel (Mbox::KeyKind and id): OUTPUT acts here, everything else is V3F's. */
void key(uint8_t kind, uint8_t id);
bool factory();   /* what the panel keeps over power off, to its defaults, and saves; false = not read yet, ask again */
void flush();     /* before a restart: what is not saved yet goes out now, saving() until it is */
bool saving();
bool saved();
bool sweeping();   /* the front panel's sweep runs */
extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace PanelUi
