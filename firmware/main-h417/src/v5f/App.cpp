#include "App.h"

#include "board/Acq.h"
#include "board/Cal.h"
#include "board/Ads1115.h"
#include "board/Adc51701.h"
#include "board/Cores.h"
#include "board/I2c4.h"
#include "board/OutCurrent.h"
#include "board/Ovp.h"
#include "board/Protect.h"
#include "board/PumpMon.h"
#include "board/RailMon.h"
#include "board/Sense.h"
#include "board/RangeCmp.h"
#include "board/Relay.h"
#include "board/SelfTest.h"
#include "board/Pins.h"
#include "board/Setpoints.h"
#include "board/ChargePump.h"
#include "board/SourceEnable.h"
#include "board/Spi2.h"
#include "board/UsbPd.h"   /* S15-PD */
#include "board_config.h"
#include "board_info.h"
#include "system/Console.h"
#include "system/Debug.h"
#include "system/Fault.h"
#include "system/Hal.h"
#include "system/Ladder.h"
#include "v5f/DisplayLink.h"
#include "board/Logic.h"       /* S18 */
#include "board/PanelLink.h"   /* S17 */
#include "board/Usb.h"   /* S16 */
#include "board/Eth.h"
#include "board/ScpiBoard.h"
#include "pa_cold.h"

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

PA_COLD void begin(uint64_t faults)
{
    if (Ladder::verdict() == Ladder::Verdict::Degraded) {
        Debug::line("APP  ", "up, DEGRADED - 'faults' for why, '?' for help");
    } else if (faults != 0u) {
        Debug::line("APP  ", "up - non-critical faults logged, 'faults' for why");
    }

    /* Console LAST: begin() prints the prompt. */
    Console::begin();
    Console::add(Pins::cmds, Pins::kCmdCount);
    Console::add(Setpoints::cmds, Setpoints::kCmdCount);
    Console::add(SourceEnable::cmds, SourceEnable::kCmdCount);
    Console::add(ChargePump::cmds, ChargePump::kCmdCount);
    Console::add(Spi2::cmds, Spi2::kCmdCount);
    Console::add(I2c4::cmds, I2c4::kCmdCount);
    Console::add(Ads1115::cmds, Ads1115::kCmdCount);
    Console::add(Adc51701::cmds, Adc51701::kCmdCount);
    Console::add(SelfTest::cmds, SelfTest::kCmdCount);
    Console::add(Ovp::cmds, Ovp::kCmdCount);
    Console::add(Relay::cmds, Relay::kCmdCount);
    Console::add(RangeCmp::cmds, RangeCmp::kCmdCount);
    Console::add(Cores::cmds, Cores::kCmdCount);
    Console::add(Fault::cmds, Fault::kCmdCount);
    Console::add(Protect::cmds, Protect::kCmdCount);
    Console::add(Acq::cmds, Acq::kCmdCount);   /* S12 */
    Console::add(Sense::cmds, Sense::kCmdCount);     /* S13 */
    Console::add(RailMon::cmds, RailMon::kCmdCount);   /* S15 */
    Console::add(PanelLink::cmds, PanelLink::kCmdCount);   /* S17 */
    Console::add(Logic::cmds, Logic::kCmdCount);           /* S18 */
    Console::add(Cal::cmds, Cal::kCmdCount);   /* S14 */
    DisplayLink::begin();   /* V3F runs the display; this side publishes values and forwards 'lcd', 'shot' */
    Console::add(DisplayLink::cmds, DisplayLink::kCmdCount);
    /* S15-PD */
    UsbPd::begin();
    Console::add(UsbPd::cmds, UsbPd::kCmdCount);
    /* S15-PD end */
    Console::add(Usb::cmds, Usb::kCmdCount);   /* S16 */
    Console::add(Eth::cmds, Eth::kCmdCount);
}

void task()
{
    Console::task();
    Spi2::task();
    Setpoints::task();
    SourceEnable::task();
    I2c4::task();
    Ads1115::task();
    Acq::task();        /* S12: before the readers, so a served read lands this pass */
    Cal::task();        /* S14: EEPROM, store, guided-cal capture */
    Adc51701::task();   /* before Ovp: a console 'adc' read goes first */
    Ovp::task();
    OutCurrent::task();   /* after Ovp: a due OVP sample goes first */
    Protect::task();      /* F21 rides on OutCurrent reads; supply-drop watch */
    PumpMon::task();
    RailMon::task();   /* S15 */
    Sense::task();     /* S13: after Ovp, so its limit check sees this pass */
    SelfTest::task();
    Relay::task();
    RangeCmp::task();
    DisplayLink::task();
    PanelLink::task();   /* S17 */
    Logic::task();       /* S18 */
    UsbPd::task();   /* S15-PD */
    Usb::task();   /* S16: USB 3.0 stream and command channel */
    ScpiBoard::task();   /* output sequence and MEAS */
    Eth::task();         /* frames, TCP, SCPI, stream */
}

PA_COLD void haltSafe()   /* once, on a failed boot */
{
    Debug::nl();
    Debug::line("FAULT", "CRITICAL RUNG DOWN - not starting. safeState() has run.");
    Debug::line("FAULT", "console stays up: 'faults', 'boot', 'check', 'pins' still answer.");
    Console::begin();
    Console::add(Pins::cmds, Pins::kCmdCount);
    Console::add(Setpoints::cmds, Setpoints::kCmdCount);
    Console::add(SourceEnable::cmds, SourceEnable::kCmdCount);
    Console::add(ChargePump::cmds, ChargePump::kCmdCount);
    Console::add(Spi2::cmds, Spi2::kCmdCount);
    Console::add(I2c4::cmds, I2c4::kCmdCount);
    Console::add(Ads1115::cmds, Ads1115::kCmdCount);
    Console::add(Adc51701::cmds, Adc51701::kCmdCount);
    Console::add(SelfTest::cmds, SelfTest::kCmdCount);
    Console::add(Ovp::cmds, Ovp::kCmdCount);
    Console::add(Relay::cmds, Relay::kCmdCount);
    Console::add(RangeCmp::cmds, RangeCmp::kCmdCount);
    Console::add(Cores::cmds, Cores::kCmdCount);
    Console::add(Fault::cmds, Fault::kCmdCount);
    DisplayLink::begin();
    Console::add(DisplayLink::cmds, DisplayLink::kCmdCount);
    /* S15-PD: PD keeps answering the source, so a USB-powered board is not reset by it */
    UsbPd::begin();
    Console::add(UsbPd::cmds, UsbPd::kCmdCount);
    /* S15-PD end */
    for (;;) {
        Console::task();
        Spi2::task();
        Setpoints::task();   /* VSET 0 still goes out in the safe state */
        I2c4::task();        /* 'ads', 'adc', 'i2c' still answer */
        Ads1115::task();
        Adc51701::task();
        Ovp::task();
        OutCurrent::task();
        PumpMon::task();
        SelfTest::task();
        DisplayLink::task();   /* the display still shows the values and the fault */
        UsbPd::task();         /* S15-PD */
    }
}

}  // namespace App
