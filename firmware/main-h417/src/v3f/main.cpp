/*
 * main.cpp - the V3F entry point, and deliberately the whole of it. Same file as on the Water Meter boards.
 *
 * Cold boot, V3F:
 *   1. system/Arduino_h417.cpp main(): SystemInit() (HSE + PLL), VIO18 LDO off, 1 ms tick, then setup() below
 *        Ladder::run()   opens the console, prints the boot report, walks src/v3f/Ladder.cpp in order
 *        App::begin()    or App::haltSafe() if a Critical rung is down
 *   2. loop() -> App::task() forever
 * The "v5f" rung wakes the other core. Its image is src/v5f/main.cpp.
 */
#include "App.h"
#include "system/Arduino_h417.h"
#include "system/Fault.h"
#include "system/Ladder.h"

void setup()
{
    if (Ladder::run() == Ladder::Verdict::Failed) {
        App::haltSafe();   /* does not return */
    }
    App::begin(Fault::live());
}

void loop()
{
    App::task();
}
