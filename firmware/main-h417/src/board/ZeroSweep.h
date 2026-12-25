/*
 * board/ZeroSweep.h - start-up zero of LOW over the whole voltage range: after the first auto-zero pass the LDO goes through
 * CFG_ZSWEEP_MV with K1 open, and the level and slope left there (board/ZeroLine.h) go into the zero.
 * The posts stay disconnected. OUTP ON at any time ends it; it starts again when the output is next off.
 */
#pragma once

#include <stdint.h>

#include "system/Console.h"

namespace ZeroSweep {

void task();
bool running();    /* the LDO is on for the sweep: the posts have no voltage */
uint32_t count();  /* sweeps ended well since the start */
const char *why(); /* the last one: nullptr = done */
uint8_t percent(); /* of the one that runs */
bool away();       /* OUT+ is up behind the open relay for it, on the way down too: the posts have 0 V */
void request();    /* once more, as soon as the output is off */
void stop();       /* OUTP ON or OFF: the LDO is the output's now */
void yield();      /* a zero asked for: the source goes down at once, the sweep starts again after it */
void see(int32_t na, uint32_t uv);   /* CapModel, each 1 ms step in LOW with K1 open: what zero and capacitor leave */
void seeWide(uint8_t r, int32_t na, uint32_t uv);   /* the same in MID (1) and HIGH (2) */
void show();       /* 'cal show zl' */

extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace ZeroSweep
