/*
 * main.cpp - the V3F entry point, and deliberately the whole of it. Same file as on the Water Meter boards.
 *
 * Cold boot, V3F:
 *   1. system/Arduino_h417.cpp main(): SystemInit() (HSE + PLL), VIO18 LDO off, 1 ms tick, then setup() below
 *        Ladder::start() opens the console and prints the header
 *   2. loop(): Ladder::task() walks src/v3f/Ladder.cpp one step per pass, then App::begin()
 *      (or App::haltSafe() if a Critical rung is down), then App::task() forever
 * The "v5f" rung wakes the other core. Its image is src/v5f/main.cpp.
 */
#include "App.h"
#include "system/Arduino_h417.h"
#include "system/Fault.h"
#include "system/Hal.h"
#include "system/Ladder.h"

namespace {
bool s_up;   /* the boot walk is over and the app has started */
}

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
    App::begin(Fault::live());
}
