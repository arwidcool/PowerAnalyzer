/*
 * board/Retain.h - the block system/Fault and the boot table write into, kept over every reset but power-on.
 *
 * It lives in .noinit, the RETAIN region at the top of V3F SRAM (ldscripts/CH32H417_v3f_shared.ld): the startup
 * neither copies nor zeroes it. A magic pair and the block size decide whether the last boot's contents are trusted;
 * anything else (power-on, a new layout) starts it fresh.
 */
#pragma once

#include <stdint.h>

/* Strong overrides of the weak hooks in system/LadderRunner.cpp and system/Console.cpp. The boot header calls
 * conbatBootCount() before the first rung, which binds the fault store before anything can raise. */
extern "C" uint32_t conbatBootCount(void);
extern "C" void     conbatRetainReport(void);
