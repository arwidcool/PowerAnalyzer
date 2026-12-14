#pragma once
// Place - where the display code and fonts sit in the V3F image (F23/F24). PORTABLE: empty off the board.
//
// The V3F linker map runs .text and .rodata from the 64 KB RAM_CODE region (ldscripts/CH32H417_v3f_shared.ld), and it
// is full. The display does not need it: the same 512 KB shared SRAM holds .data, zero-wait for V3F fetch and load
// alike (DATA/DUAL_CORE.md 2), copied from flash by the startup like any .data.
//   LCD_CODE: functions, in .srodata.lcd_code (inside the .data output section, after the gp anchor)
//   LCD_DATA: const tables, in .data.lcd_fonts (inside .data, before the gp anchor)
// Section names chosen so the assembler sees no flag clash (".data.*" with code warns; ".srodata.*" does not).
#if defined(__GNUC__) && defined(CH32H417)
#define LCD_CODE __attribute__((section(".srodata.lcd_code")))
#define LCD_DATA __attribute__((section(".data.lcd_fonts")))
#else
#define LCD_CODE
#define LCD_DATA
#endif
