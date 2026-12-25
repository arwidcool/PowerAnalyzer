/*
 * App.cpp - the panel's loop. Each module's task() once per pass; nothing here waits.
 */
#include "App.h"

#include "board/Clock.h"
#include "board/Backlight.h"
#include "board/KeyLeds.h"
#include "board/Sense.h"
#include "board/Power.h"
#include "board/Rtc.h"
#include "board/Iwdg.h"
#include "board/Link.h"
#include "board/Fan.h"
#include "board/Buzzer.h"
#include "board/Encoder.h"
#include "board/Matrix.h"
#include "board/Pins.h"
#include "board/Retain.h"
#include "board_config.h"
#include "board_info.h"
#include "pa_age.h"
#include "pa_cold.h"
#include "system/Arduino_v203.h"
#include "system/Console.h"
#include "system/DbgUart_v203.h"
#include "system/Debug.h"
#include "system/Fault.h"
#include "system/Hal.h"
#include "system/Ladder.h"

/* Board identity, for the report header and `ver`. Declared extern by system/Hal.h. */
namespace Board {
const char *const kProduct   = BOARD_PRODUCT;
const char *const kHwName    = BOARD_HW_NAME;
const char *const kHwRev     = BOARD_HW_REV;
const char *const kMcu       = BOARD_MCU;
const char *const kFwVersion = FW_BUILD_STR;
const char *const kBuilt     = FW_BUILT_STR;
const uint32_t    kDebugBaud = CFG_DEBUG_BAUD;
}  // namespace Board

namespace App {

namespace {

uint32_t s_passes, s_passT0, s_passS, s_rests, s_restS;   /* passes in the last second */

/* Standby: the core sleeps until the next interrupt, 1 ms at most (the tick). DMA stands still meanwhile [V] FP.51 (an LED
 * frame took 93 ms, the console lost bytes), so it stays awake while a light frame, a tone or the console needs it.
 * With interrupts off it never woke, and as WFE it never slept [V]. A frame that starts right between the check and the sleep
 * goes out wrong: `keys` counts those. */
void rest()
{
    s_passes++;
    if (msSince(s_passT0) >= 1000u) {
        s_passT0 = millis();
        s_passS  = s_passes;
        s_passes = 0u;
        s_restS  = s_rests;
        s_rests  = 0u;
    }
    if (!Power::on() && !Buzzer::playing()) {
        if (!Matrix::framing() && DbgUart::mayRest()) {
            __WFI();
            s_rests++;
        }
    }
}

PA_COLD void cmdLoop(uint8_t, char **)
{
    Debug::printf("  %lu passes and %lu sleeps in the last second\r\n", (unsigned long)s_passS, (unsigned long)s_restS);
}
PA_COLD_DATA const Console::Cmd kCmds[] = {{"loop", "main loop passes a second, standby sleep", cmdLoop}};

PA_COLD void addCommands()
{
    Console::begin();
    Console::add(Clock::cmds, Clock::kCmdCount);
    Console::add(Pins::cmds, Pins::kCmdCount);
    Console::add(Matrix::cmds, Matrix::kCmdCount);
    Console::add(Encoder::cmds, Encoder::kCmdCount);
    Console::add(Buzzer::cmds, Buzzer::kCmdCount);
    Console::add(Fan::cmds, Fan::kCmdCount);
    Console::add(Link::cmds, Link::kCmdCount);
    Console::add(Iwdg::cmds, Iwdg::kCmdCount);
    Console::add(Rtc::cmds, Rtc::kCmdCount);
    Console::add(Power::cmds, Power::kCmdCount);
    Console::add(Sense::cmds, Sense::kCmdCount);
    Console::add(KeyLeds::cmds, KeyLeds::kCmdCount);
    Console::add(Backlight::cmds, Backlight::kCmdCount);
    Console::add(Fault::cmds, Fault::kCmdCount);
    Console::add(kCmds, 1u);
}

/* The crystal stopped and the clock is another one now: every divider that depends on it. */
PA_COLD void retune()
{
    Backlight::retune();
    Fan::retune();
    Buzzer::retune();
    Link::retune();
    KeyLeds::retune();   /* its next frame sets TIM1 and the key scan */
}

}  // namespace

PA_COLD void begin(uint64_t faults)
{
    if (Ladder::verdict() == Ladder::Verdict::Degraded) {
        Debug::line("APP  ", "up, DEGRADED - 'faults' for why, '?' for help");
    } else if (faults != 0u) {
        Debug::line("APP  ", "up - non-critical faults logged, 'faults' for why");
    } else {
        Debug::line("APP  ", "up - '?' for help");
    }
    if (Retain::trapped()) {
        Debug::line("APP  ", "the last boot ended in a crash:");
        conbatRetainReport();
    }
    addCommands();
    Pins::handOver();
}

void task()
{
    Hal::dbgPoll();
    Console::task();
    if (Clock::task()) {
        retune();
    }
    Matrix::task();
    Encoder::task();
    Sense::task();
    Power::task();
    Rtc::task();
    Link::task();
    Fan::task();
    Iwdg::task();
    rest();
}

PA_COLD void haltSafe()   /* once, on a failed boot */
{
    Debug::nl();
    Debug::line("FAULT", "CRITICAL RUNG DOWN - not starting. safeState() has run.");
    Debug::line("FAULT", "console stays up: 'faults', 'boot', 'check', 'pins' still answer.");
    addCommands();
    for (;;) {   /* the loop() of a failed boot: the console keeps answering */
        Hal::dbgPoll();
        Console::task();
    }
}

}  // namespace App
