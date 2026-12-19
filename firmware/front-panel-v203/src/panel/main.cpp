/*
 * main.cpp - the front panel entry point, and deliberately the whole of it. Same file as main-h417's src/v5f/main.cpp.
 *
 * Cold boot:
 *   1. startup_ch32v20x_D6.S: C++ globals, SystemInit() (HSI 8 MHz), then system/Arduino_v203.cpp main():
 *      1 ms tick, then setup() below. Ladder::start() opens the console and prints the header.
 *   2. loop(): Ladder::task() walks src/panel/Ladder.cpp one step per pass, then App::begin()
 *      (or App::haltSafe() if a Critical rung is down), then App::task() forever.
 */
#include "App.h"
#include "system/Arduino_v203.h"
#include "system/Fault.h"
#include "system/Hal.h"
#include "system/Ladder.h"

namespace {
bool         s_up;       /* the boot walk is over and the app has started */
Fault::Store s_faults;   /* not kept over a reset yet: FIRMWARE-LIST item 16 */
}  // namespace

void setup()
{
    Fault::begin(&s_faults, true);
    Ladder::start();
}

/* Never waits: the boot walk advances one step per pass, then the app runs. */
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
