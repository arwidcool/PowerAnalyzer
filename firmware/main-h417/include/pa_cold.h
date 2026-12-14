/* pa_cold.h - marks code that does not run in a hot path (console handlers, print code, init).
 * Section .text.cold: the V5F linker script puts it in ITCM today (*(.text.*)); one line there sends it to flash
 * once the I-cache is on (MEMORY_MAP rule 2). */
#pragma once
#define PA_COLD __attribute__((noinline, section(".text.cold")))
