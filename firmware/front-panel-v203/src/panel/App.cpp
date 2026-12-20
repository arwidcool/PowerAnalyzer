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
#include "board_config.h"
#include "board_info.h"
#include "pa_cold.h"
#include "system/Console.h"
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
    addCommands();
}

void task()
{
    Hal::dbgPoll();
    Console::task();
    Clock::task();
    Matrix::task();
    Encoder::task();
    Sense::task();
    Power::task();
    Rtc::task();
    Link::task();
    Fan::task();
    Iwdg::task();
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
