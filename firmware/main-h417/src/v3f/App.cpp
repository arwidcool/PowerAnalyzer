#include "App.h"

#include "board/Cores.h"
#include "board/Pins.h"
#include "board_config.h"
#include "board_info.h"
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

void begin(uint64_t faults)
{
    if (Ladder::verdict() == Ladder::Verdict::Degraded) {
        Debug::line("APP  ", "up, DEGRADED - 'faults' for why, '?' for help");
    } else if (faults != 0u) {
        Debug::line("APP  ", "up - non-critical faults logged, 'faults' for why");
    }

    /* Console LAST: begin() prints the prompt. */
    Console::begin();
    Console::add(Pins::cmds, Pins::kCmdCount);
    Console::add(Cores::cmds, Cores::kCmdCount);
    Console::add(Fault::cmds, Fault::kCmdCount);
}

void task()
{
    Console::task();
}

void haltSafe()
{
    Debug::nl();
    Debug::line("FAULT", "CRITICAL RUNG DOWN - not starting. safeState() has run.");
    Debug::line("FAULT", "console stays up: 'faults', 'boot', 'check', 'pins' still answer.");
    Console::begin();
    Console::add(Pins::cmds, Pins::kCmdCount);
    Console::add(Cores::cmds, Cores::kCmdCount);
    Console::add(Fault::cmds, Fault::kCmdCount);
    for (;;) {
        Console::task();
    }
}

}  // namespace App
