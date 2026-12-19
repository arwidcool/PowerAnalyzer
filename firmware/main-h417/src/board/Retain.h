/*
 * board/Retain.h - the block system/Fault and the boot table write into, kept over every reset but power-on.
 *
 * It lives in .noinit, the RETAIN region at 0x2017FD00 in shared SRAM (ldscripts/CH32H417_v5f_shared.ld): the startup
 * neither copies nor zeroes it. A magic pair and the block size decide whether the last boot's contents are trusted;
 * anything else (power-on, a new layout) starts it fresh.
 */
#pragma once

#include <stdint.h>

/* Strong overrides of the weak hooks in system/LadderRunner.cpp and system/Console.cpp. The boot header calls
 * conbatBootCount() before the first rung, which binds the fault store before anything can raise. */
extern "C" uint32_t conbatBootCount(void);
extern "C" void     conbatRetainReport(void);

/* The learned live zero (board/Cal), nA x 256 per range, and its steps: the draw is the same after a reset, and without
 * it the reading stood +300 nA off until the relay had been open 45 s [V] 26.227. Zero after power-on. */
namespace Retain {
int32_t  *zlive();
uint32_t *zliveN();
}  // namespace Retain
