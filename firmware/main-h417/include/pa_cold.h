/* pa_cold.h - marks code that never runs in a loop (console commands, guided steps, reports). The linker script has
 * no flash section yet (MEMORY_MAP rule 2): `cold` puts it in .text.unlikely.*, which one `*(.text.*)` rule can move
 * to flash the day the I-cache is on. */
#pragma once
#define PA_COLD __attribute__((cold, noinline))
