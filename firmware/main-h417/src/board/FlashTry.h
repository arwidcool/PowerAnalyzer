/*
 * board/FlashTry.h - 'flash': how fast code and tables in the code flash are read, and two switches of the chip.
 *   eh     enhanced read mode, "suitable for user programs to run in FLASH" (RM 46.3), both cores. Off: 9 % faster at most [V].
 *   cache  the V5F's 32 KB instruction cache, flash range only (RM 4.2.3.9, CSR 0xBC2). On from the start (CFG_V5F_ICACHE).
 */
#pragma once

#include "system/Console.h"

namespace FlashTry {

extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace FlashTry
