/*
 * board/Retain.h - the block system/Fault and the boot table write into, kept over every reset but power-on.
 *
 * It lives in .noinit below the stack (ldscripts/panel_app.ld): the startup neither copies nor zeroes it, and the
 * update loader's code, buffers and stack do not reach it. A magic pair and the block size decide whether the last
 * boot's contents are trusted; anything else starts it fresh. Same as main-h417's board/Retain.
 */
#pragma once

#include <stdint.h>

/* Strong overrides of the weak hooks in system/LadderRunner.cpp and system/Console.cpp. The first call binds the fault
 * store and the boot table: setup() makes it before anything can raise. */
extern "C" uint32_t conbatBootCount(void);
extern "C" void     conbatRetainReport(void);

namespace Retain {
/** The boot before this one ended in a trap. */
bool trapped();
/** RAM came through the last reset. False: power was gone, or a new firmware layout. */
bool kept();
}  // namespace Retain
