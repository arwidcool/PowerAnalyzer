/*
 * sections.h - code and data placement for the V5F image (DATA/MEMORY_MAP.md rule 2). S16.
 *
 * Default: code and const data are copied to ITCM at boot (.highcode). Cold code (init, enumeration, console
 * commands, help text) does not need zero wait, so it stays in flash and runs from there:
 *   PA_COLD       a function in flash (.flashtext). Slow: I-cache off, about 16 V5F cycles a fetch.
 *   PA_COLD_DATA  a const object in flash (.flashrodata): descriptors, console strings.
 * String literals inside a PA_COLD function still land in .rodata (ITCM): put long ones in PA_COLD_DATA arrays.
 * Never mark an interrupt handler or a hot path PA_COLD. Only the V5F script places these sections.
 */
#pragma once

#if defined(Core_V5F)
#define PA_COLD      __attribute__((section(".flashtext"), noinline))
#define PA_COLD_DATA __attribute__((section(".flashrodata")))
#else
#define PA_COLD
#define PA_COLD_DATA
#endif
