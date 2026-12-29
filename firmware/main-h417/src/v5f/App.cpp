#include "App.h"

#include "board/Acq.h"
#include "board/Cal.h"
#include "board/Ads1115.h"
#include "board/Adc51701.h"
#include "board/Cores.h"
#include "board/FlashTry.h"
#include "board/FwBoard.h"
#include "board/I2c4.h"
#include "board/OutCurrent.h"
#include "board/CapModel.h"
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
#include "net/FwUpdate.h"
#include "net/Http.h"
#include "v5f/WebCard.h"
#include "v5f/DisplayLink.h"
#include "v5f/PanelUi.h"
#include "board/Logic.h"       /* S18 */
#include "board/PanelLink.h"   /* S17 */
#include "board/Usb.h"   /* S16 */
#include "board/Eth.h"
#include "net/Services.h"
#include "board/ScpiBoard.h"
#include "board/Settings.h"
#include "board/SourceMode.h"
#include "board/CurCal.h"
#include "board/ZeroAll.h"
#include "board/ZeroSweep.h"
#include "board/Disturb.h"
#include "board/Watchdog.h"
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

extern const Console::Cmd kLoop[1];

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
    Sense::begin();
    ScpiBoard::begin();
    Console::add(RailMon::cmds, RailMon::kCmdCount);   /* S15 */
    Console::add(PanelLink::cmds, PanelLink::kCmdCount);   /* S17 */
    Console::add(PanelUi::cmds, PanelUi::kCmdCount);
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
    Console::add(kLoop, 1u);
    Console::add(FlashTry::cmds, FlashTry::kCmdCount);
    Console::add(ZeroSweep::cmds, ZeroSweep::kCmdCount);
    Console::add(Disturb::cmds, Disturb::kCmdCount);
    Console::add(Watchdog::cmds, Watchdog::kCmdCount);
    Console::add(FwBoard::cmds, FwBoard::kCmdCount);
    FwBoard::begin();
    if (Settings::startZero()) {   /* the Cal rung has read the settings */
        Cal::autoZero();
    }
}

/* Main loop time: protection runs once a pass, so a long pass delays it. Read and cleared by 'loop'. */
static uint32_t    s_pass, s_lap, s_worst, s_worstTask, s_worstWeb;   /* s_worstWeb: while port 80 is busy (review 5) */
static const char *s_worstName = "";
/* The three longest tasks of one pass, and those of the longest pass: which of them met in it */
struct Top {
    const char *name[3];
    uint32_t    us[3];
};
static Top  s_top, s_worstTop, s_shown;
static bool s_topOut;   /* its line is printed, the network's comes with the next pass */

__attribute__((noinline)) void lap(const char *name)
{
    const uint32_t now = micros(), us = now - s_lap;
    s_lap = now;
    Watchdog::lapDone(name);
    if (us > s_worstTask) {
        s_worstTask = us;
        s_worstName = name;
    }
    for (uint8_t k = 0u; k < 3u; k++) {
        if (us > s_top.us[k]) {
            for (uint8_t j = 2u; j > k; j--) {
                s_top.us[j]   = s_top.us[j - 1u];
                s_top.name[j] = s_top.name[j - 1u];
            }
            s_top.us[k]   = us;
            s_top.name[k] = name;
            break;
        }
    }
}

/* The rest, a line a pass: printed at once, this command was itself the longest pass it measured, 2 to 3 ms. */
PA_COLD static bool loopNet()
{
    static PA_COLD_DATA const char *const kPart[8] = {"in", "stream", "console", "scpi", "hislip", "web", "send", "phy"};
    const Top &t = s_shown;
    if (!s_topOut) {
        s_topOut = true;
        Debug::printf("  in that pass: %s %lu, %s %lu, %s %lu us\r\n", t.name[0], (unsigned long)t.us[0], t.name[1], (unsigned long)t.us[1],
                      t.name[2], (unsigned long)t.us[2]);
        return true;
    }
    Debug::printf("  network:");
    for (uint8_t k = 0u; k < 8u; k++) {
        Debug::printf(" %s %lu", kPart[k], (unsigned long)Services::g_part[k]);
        Services::g_part[k] = 0u;
    }
    Debug::printf(" us, longest command %lu us: %s\r\n", (unsigned long)Services::g_part[8], Services::g_slow);
    Services::g_part[8] = 0u;
    Services::g_slow[0] = '\0';
    return false;
}

PA_COLD static void cmdLoop(uint8_t, char **)
{
    Debug::printf("  longest pass %lu us, task %s %lu us, with port 80 busy %lu us\r\n",
                  (unsigned long)s_worst, s_worstName, (unsigned long)s_worstTask, (unsigned long)s_worstWeb);
    Console::more(loopNet);
    s_shown  = s_worstTop;
    s_topOut = false;
    s_worst = s_worstTask = s_worstWeb = 0u;
}

PA_COLD_DATA const Console::Cmd kLoop[1] = {{"loop", "longest main loop pass", cmdLoop}};

void task()
{
    s_pass = s_lap = micros();
    Services::passStart(s_pass);
    Console::task(); lap("Console");
    Spi2::task(); lap("Spi2");
    Setpoints::task(); lap("Setpoints");
    SourceEnable::task(); lap("SourceEnable");
    I2c4::task(); lap("I2c4");
    Ads1115::task(); lap("Ads1115");
    Acq::task(); lap("Acq");        /* S12: before the readers, so a served read lands this pass */
    Cal::task(); lap("Cal");        /* S14: EEPROM, store, guided-cal capture */
    Adc51701::task(); lap("Adc51701");   /* before Ovp: a console 'adc' read goes first */
    Ovp::task(); lap("Ovp");
    ZeroSweep::task(); lap("ZeroSweep");
    ZeroAll::task(); lap("ZeroAll");
    CurCal::task(); lap("CurCal");
    Disturb::task(); lap("Disturb");
    CapModel::task(); lap("CapModel");   /* after Ovp: its OUT+ */
    OutCurrent::task(); lap("OutCurrent");   /* after Ovp: a due OVP sample goes first */
    Protect::task(); lap("Protect");      /* F21 rides on OutCurrent reads; supply-drop watch */
    SourceMode::task(); lap("SourceMode");   /* battery, sequence: after Protect, so a trip of this pass ends them */
    PumpMon::task(); lap("PumpMon");
    RailMon::task(); lap("RailMon");   /* S15 */
    Sense::task(); lap("Sense");     /* S13: after Ovp, so its limit check sees this pass */
    Services::pump(); lap("Stream");   /* after the limit checks: what Acq just read */
    SelfTest::task(); lap("SelfTest");
    Relay::task(); lap("Relay");
    RangeCmp::task(); lap("RangeCmp");
    DisplayLink::task(); lap("DisplayLink");
    PanelUi::task(); lap("PanelUi");   /* the front panel screens: readings, commands, sweep */
    WebCard::task(); lap("WebCard");   /* the web server's card, through V3F */
    PanelLink::task(); lap("PanelLink");   /* S17 */
    FwUpdate::task(); lap("FwUpdate");
    Logic::task(); lap("Logic");       /* S18 */
    UsbPd::task(); lap("UsbPd");   /* S15-PD */
    Usb::task(); lap("Usb");   /* S16: USB 3.0 stream and command channel */
    ScpiBoard::task(); lap("ScpiBoard");   /* output sequence and MEAS */
    Acq::task(); lap("Acq2");   /* once more before the network: with one a pass the reader was over 10.2 ms behind, fault 41 [V] 12-29 */
    Eth::task(); lap("Eth");         /* frames, TCP, SCPI, stream */
    const uint32_t us = s_lap - s_pass;
    if (us > s_worst) {
        s_worst    = us;
        s_worstTop = s_top;
    }
    s_top = Top{{"", "", ""}, {0u, 0u, 0u}};
    if (Http::busy()) {
        s_worstWeb = us > s_worstWeb ? us : s_worstWeb;
    }
    Watchdog::passEnd();   /* the only place that feeds it */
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
    const bool trial = FwBoard::onTrial();   /* a new firmware that does not get up: the loader's watchdog restarts it, and
                                                after three starts the old one is back */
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
        if (!trial) {
            Watchdog::passEnd();   /* a trip is never taken here: restart */
        }
    }
}

}  // namespace App
