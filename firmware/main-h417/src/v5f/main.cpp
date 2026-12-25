/*
 * main.cpp - the V5F entry point (the main core, owner 2026-12-14), and deliberately the whole of it.
 * Same file as on the Water Meter boards.
 *
 * Cold boot:
 *   0. V3F (src/v3f/main.cpp): SystemInit() (HSE + PLL), VIO18 LDO off, its display and SD pins, wakes this core
 *   1. system/Arduino_h417.cpp main(): 1 ms tick, then setup() below
 *        Ladder::start() opens the console and prints the header
 *   2. loop(): Ladder::task() walks src/v5f/Ladder.cpp one step per pass, then App::begin()
 *      (or App::haltSafe() if a Critical rung is down), then App::task() forever
 * The "v3f" rung checks the display core answers.
 */
#include "board_config.h"
#include "App.h"
#include "system/Arduino_h417.h"
#include "system/Fault.h"
#include "system/Hal.h"
#include "system/Ladder.h"

namespace {
bool s_up;   /* the boot walk is over and the app has started */
}

extern "C" void pa_cache_set(uint32_t on);   /* runctl_v5f.S */

void setup()
{
    Ladder::start();
}

/* Never waits: the boot walk advances one step per pass (a rung that is still coming up returns WAIT and is
 * looked at again next pass), then the app runs. */
void loop()
{
    if (s_up) {
        App::task();
        return;
    }
    Hal::dbgPoll();
    if (!Ladder::task()) {
        return;
    }
    s_up = true;
    if (Ladder::verdict() == Ladder::Verdict::Failed) {
        App::haltSafe();   /* does not return: it runs the console loop */
    }
    pa_cache_set(CFG_V5F_ICACHE);   /* after the walk, which then runs at the speed it was tested at */
    App::begin(Fault::live());
}
