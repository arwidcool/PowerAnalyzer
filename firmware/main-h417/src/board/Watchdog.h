/*
 * board/Watchdog.h - a held V5F or a dead guard of the LDO heat switches the output off (HW-28: Q13 off the board).
 *
 * 1. The 1 ms tick interrupt (board/WatchLogic.h): main loop or power limit silent for CFG_WDG_STALE_MS with the LDO on:
 *    K1 open, EN_COS low, at once, from the interrupt. The main loop then finishes the trip (Protect) and raises
 *    FAULT_WATCHDOG. No restart if the loop still runs.
 * 2. The chip's independent watchdog (IWDG, RM chapter 7), on its own 40 kHz oscillator: resets both cores
 *    CFG_WDG_IWDG_MIN_MS to CFG_WDG_IWDG_MAX_MS after the last feed. Fed once per ms at the end of a main loop pass.
 *    Every pin is then an input: the pull-downs hold EN_COS and K1 off until the loader drives them.
 * It starts CFG_WDG_ARM_MS after a start or with the first LDO enable, and only a reset stops it: the loader runs without it.
 * V3F is not watched here: FAULT_V3F_LOST, output stays on.
 */
#pragma once

#include <stdint.h>

#include "board/WatchLogic.h"
#include "system/Console.h"
#include "system/Hal.h"

namespace Watchdog {

/* FAULT_WATCHDOG's arg */
enum Arg : uint8_t { kLoop = 1, kPower = 2, kRestart = 3, kCrash = 4, kLockUp = 5 };

void             start(Hal::Reset cause);   /* once, from Retain: keeps what the last run left */
void             arm();
const char      *notReady();                /* nullptr = the hardware watchdog runs with our time */
void             passEnd();                 /* end of a main loop pass */
void             powerOk();                 /* the power limit has worked with fresh readings */
WatchLogic::What take();                    /* the interrupt switched the output off: once */
void             lapDone(const char *task); /* the task that just ended, kept over a reset */
void             report();

extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace Watchdog
