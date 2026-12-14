/*
 * pa_cold.h - marks code that is not hot: protocol, console, init, print (owner 12-14: only ISRs and per-frame code
 * belong in ITCM). Section .text.cold. The V5F linker script has no flash section for it yet, so today the code still
 * lands in ITCM through *(.text.*). When the script gets a .text.cold output in FLASH (MEMORY_MAP open item 2), every
 * PA_COLD function moves there with no source change.
 */
#pragma once

#define PA_COLD __attribute__((section(".text.cold")))
