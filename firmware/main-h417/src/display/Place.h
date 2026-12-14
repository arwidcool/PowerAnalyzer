#pragma once
// Place - where the display code and its const data sit (F23/F24). PORTABLE: empty off the board.
//
// Until 2026-12-14 the V3F ran the whole instrument and its 64 KB RAM_CODE was full, so these macros moved the display
// code and the fonts into .data (shared SRAM). Now V3F runs the display only (V5F is the main core) and the fonts come
// from the SD card (FONTS.BIN), so the display code fits RAM_CODE like any other code: both macros are empty.
// They stay as the one switch to move display code out of RAM_CODE again if it ever fills
// (tools/size_budget.py reports it after every build).
#define LCD_CODE
#define LCD_DATA
