/*
 * board/Retain.h - the block system/Fault and the boot table write into, kept over every reset but power-on.
 *
 * It lives in .noinit, the RETAIN region at 0x2017FD00 in shared SRAM (ldscripts/CH32H417_v5f_shared.ld): the startup
 * neither copies nor zeroes it. A magic pair and the block size decide whether the last boot's contents are trusted;
 * anything else (power-on, a new layout) starts it fresh.
 */
#pragma once

#include <stdint.h>

#include "board/CreepLogic.h"
#include "board/DriftFit.h"

/* Strong overrides of the weak hooks in system/LadderRunner.cpp and system/Console.cpp. The boot header calls
 * conbatBootCount() before the first rung, which binds the fault store before anything can raise. */
extern "C" uint32_t conbatBootCount(void);
extern "C" void     conbatRetainReport(void);

/* The learned live zero (board/Cal), nA x 256 per range, and its steps: the draw is the same after a reset, and without
 * it the reading stood +300 nA off until the relay had been open 45 s [V] 26.227. Zero after power-on. */
namespace Retain {
int32_t  *zlive();
uint32_t *zliveN();
int16_t  *zfine();    /* CFG_ZFINE_N of MID, then of HIGH, then where the first one was, 10 uV over CFG_ZFINE_MV; 0x7FFF at the end = none */
/* The creep model's branches (board/CapModel): the 47 uF remembers minutes, so a reset must not make it look rested: it
 * read up to +275 nA off on the first step after one [V] 26.310. Not over power-on: how long it was off is not known. */
void creepKeep(const CreepLogic::Model &m);
void creepBack(CreepLogic::Model &m);   /* unchanged when none is kept */
/* The learned drift of the set voltage and of the fast reading (board/Sense, board/ScpiBoard): the parts are as warm after
 * a reset as before it. Not over power-on. */
enum Fit : uint8_t { kSet = 0, kFast, kFits };
void fitKeep(Fit k, const DriftFit &f);
void fitBack(Fit k, DriftFit &f);   /* unchanged when none is kept */
void fitForget(Fit k);
}  // namespace Retain
