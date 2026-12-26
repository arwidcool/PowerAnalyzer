/*
 * Ladder.cpp - THE ORDER, for the main board V5F core (CH32H417QEU6), the main core since 2026-12-14.
 * V3F ran before it: clock tree, VIO18, its display and SD pins, then the wake (v3f/main.cpp).
 *
 * The bring-up order, the dependencies, the budgets and the failure policy, on one screen. No logic here.
 * RUNGS THAT ARE NOT IMPLEMENTED ARE NOT LISTED.
 *
 * ADDING A RUNG: APPEND to the Rung enum, never insert or renumber (the fault code IS the rung number).
 */
#include "system/Ladder.h"

#include "board_config.h"
#include "pa_cold.h"

#include "board/Acq.h"
#include "board/Cal.h"
#include "board/Ads1115.h"
#include "board/Adc51701.h"
#include "board/Clock.h"
#include "board/ChargePump.h"
#include "board/Cores.h"
#include "board/DebugUart.h"
#include "board/I2c4.h"
#include "board/Ovp.h"
#include "board/Pins.h"
#include "board/PumpMon.h"
#include "board/RailMon.h"
#include "board/RangeCmp.h"
#include "board/Relay.h"
#include "board/SelfTest.h"
#include "board/Setpoints.h"
#include "board/SourceEnable.h"
#include "board/Spi2.h"
#include "board/Vio.h"
#include "board/Logic.h"       /* S18 */
#include "board/PanelLink.h"   /* S17 */
#include "board/Usb.h"   /* S16 */
#include "board/Eth.h"

/* Append only - see the note above. */
enum class Rung : uint8_t {
    Clock,
    Vio,
    DebugUart,
    Pins,
    Cores,
    Spi2,
    Setpoints,
    SourceEn,
    ChargePump,
    I2c4,
    Ads1115,
    Adc51701,
    SelfTest,
    Ovp,
    Relay,
    PumpMon,
    RangeCmp,
    Acq,
    RailMon,   /* S15 */
    Panel,   /* S17 */
    Logic,   /* S18 */
    Cal,   /* S14 */
    Usb,   /* S16 */
    Eth,
    PumpUp,
    Count,
    None = Ladder::kNoRung
};

static constexpr uint8_t r(Rung x) { return static_cast<uint8_t>(x); }

using L = Ladder;

/* clang-format off */
PA_COLD_DATA constexpr L::Step L::kSteps[] = {   /* opt5: flash, read at boot and by the console */
/*  rung                phase         name           crit         requires          ms   begin         verify             suspend             resume            */
/* --- core --------------------------------------------------------------------------------------------------------------------------------------------- */
  { r(Rung::Clock),     Phase::Core,  "clock",       L::Critical, r(Rung::None),    10, nullptr,      Clock::verify,     nullptr,            nullptr           },
/* VIO18 is set by V3F's main() before any pin: every signal pin's I/O level depends on it. */
  { r(Rung::Vio),       Phase::Core,  "vio18",       L::Critical, r(Rung::None),    10, nullptr,      Vio::verify,       nullptr,            nullptr           },
  { r(Rung::DebugUart), Phase::Core,  "debug uart",  L::Critical, r(Rung::Vio),     10, nullptr,      DebugUart::verify, DebugUart::suspend, DebugUart::resume },
/* Output controls with no pull resistor, held low before anything else runs. */
  { r(Rung::Pins),      Phase::Core,  "pins safe",   L::Critical, r(Rung::Vio),     10, Pins::begin,  Pins::verify,      nullptr,            nullptr           },
/* --- the display core: a silent V3F is a fault, not a hang ------------------------------------------------------------------------------------------- */
  { r(Rung::Cores),     Phase::Core,  "v3f",         L::Degraded, r(Rung::Clock),  CFG_V3F_UP_TIMEOUT_MS, Cores::begin, Cores::verify,     nullptr,            nullptr           },
/* --- source setpoints (test stage S1): reference on, VSET 0, ISET 0. EN_COS stays low ------------------------------------------------------------------ */
  { r(Rung::Spi2),      Phase::Core,  "spi2",        L::Critical, r(Rung::Clock),   10, Spi2::begin,  Spi2::verify,      nullptr,            nullptr           },
  { r(Rung::Setpoints), Phase::Core,  "setpoints",   L::Critical, r(Rung::Spi2),    CFG_SETPOINTS_BUDGET_MS, Setpoints::begin, Setpoints::verify, nullptr, nullptr },
/* --- source enables (test stage S2): output buck held off until 'en lmr 1' --------------------------------------------------------------------------------- */
  { r(Rung::SourceEn),  Phase::Core,  "source en",   L::Critical, r(Rung::Pins),    10, SourceEnable::begin, SourceEnable::verify, nullptr, nullptr },
/* --- range-FET gate supply (CHRG_PWM on TIM11) and the forced range: pump off, range auto until the console says ---------------- */
  { r(Rung::ChargePump), Phase::Core, "charge pump", L::Critical, r(Rung::Pins),    10, ChargePump::begin, ChargePump::verify, nullptr, nullptr },
/* --- test stage S5: OUT+ buffer self-test and the OVP window. Degraded: without them 'en cos 1' is refused ------------------ */
  { r(Rung::I2c4),      Phase::Core,  "i2c4",        L::Degraded, r(Rung::Clock),   10, I2c4::begin,  I2c4::verify,      nullptr,            nullptr           },
  { r(Rung::Ads1115),   Phase::Core,  "ads1115",     L::Degraded, r(Rung::I2c4),    CFG_ADS_BOOT_BUDGET_MS, Ads1115::begin, Ads1115::verify, nullptr, nullptr },
  { r(Rung::Adc51701),  Phase::Core,  "tpc51701",    L::Degraded, r(Rung::Spi2),    CFG_ADC_BOOT_BUDGET_MS, Adc51701::begin, Adc51701::verify, nullptr, nullptr },
  { r(Rung::SelfTest),  Phase::Core,  "self-test",   L::Degraded, r(Rung::Pins),    10, SelfTest::begin, SelfTest::verify, nullptr,         nullptr           },
  { r(Rung::Ovp),       Phase::Core,  "ovp",         L::Degraded, r(Rung::Pins),    10, Ovp::begin,   Ovp::verify,       nullptr,            nullptr           },
/* --- test stage S6: K1 to the posts, the discharge path held off. Critical: an undriven relay pin is not safe ------------------ */
  { r(Rung::Relay),     Phase::Core,  "relay",       L::Critical, r(Rung::Pins),    10, Relay::begin, Relay::verify,     nullptr,            nullptr           },
/* --- test stage S7: CHR_PMP_VMON on ADC1 (VREFP = +2.5_VREF, so after the reference). Degraded: 'pump' says no reading -- */
  { r(Rung::PumpMon),   Phase::Core,  "pump vmon",   L::Degraded, r(Rung::Setpoints), CFG_PUMP_BOOT_BUDGET_MS, PumpMon::begin, PumpMon::verify, nullptr, nullptr },
/* --- the pump itself: on, voltage read, off again, before anything can turn the output on (owner 2026-12-16) -------------- */
  { r(Rung::PumpUp),    Phase::Core,  "pump up",     L::Degraded, r(Rung::PumpMon), CFG_PUMP_TEST_MS + 10u, ChargePump::upBegin, ChargePump::upVerify, nullptr, nullptr },
/* --- test stage S8: HIGH_CMP and MID_CMP edges by interrupt. Degraded: read only, the comparators act in hardware ------- */
  { r(Rung::RangeCmp),  Phase::Core,  "range cmp",   L::Degraded, r(Rung::Pins),    10, RangeCmp::begin, RangeCmp::verify, nullptr,         nullptr           },
/* --- test stage S12: TPC51701 acquisition, TIM9 CNV + DMA1 ch7/ch8. Idle until 'acq start'. Degraded: single reads stay -- */
  { r(Rung::Acq),       Phase::Core,  "acq",         L::Degraded, r(Rung::Adc51701), 10, Acq::begin,  Acq::verify,       nullptr,            nullptr           },
/* --- S15: PSU_VMON on ADC2 (VREFP = +2.5_VREF), PSU_OK, USB_DET, PD_OK. Degraded: 'rails' says no reading ---------- */
  { r(Rung::RailMon),   Phase::Core,  "rail mon",    L::Degraded, r(Rung::Setpoints), CFG_RAILS_BOOT_BUDGET_MS, RailMon::begin, RailMon::verify, nullptr, nullptr },
/* --- S17 front-panel UART (USART2, DMA2 ch2/ch3) and S18 logic port + trigger (TIM10 CH4, DMA2 ch4). Degraded: both optional ---- */
  { r(Rung::Panel),     Phase::Comms, "panel link",  L::Degraded, r(Rung::Pins),    10, PanelLink::begin, PanelLink::verify, nullptr, nullptr },
  { r(Rung::Logic),     Phase::Comms, "logic port",  L::Degraded, r(Rung::Pins),    10, Logic::begin,     Logic::verify,     nullptr, nullptr },
/* --- S14 F16: calibration and settings from the EEPROM. Optional: a bad record means defaults and a fault, the unit works -- */
  { r(Rung::Cal),       Phase::Core,  "cal",         L::Optional, r(Rung::I2c4),    CFG_CAL_BOOT_BUDGET_MS, Cal::begin, Cal::verify, nullptr, nullptr },
/* --- S16: USB 3.0 SuperSpeed device (USBSS PLL, link, WinUSB). Degraded: the unit sources and measures without it ------- */
  { r(Rung::Usb),       Phase::Comms, "usb",         L::Degraded, r(Rung::Clock),  CFG_USB_PLL_BUDGET_MS, Usb::begin, Usb::verify,   nullptr,            nullptr           },
/* --- Ethernet 10/100: the same stream, SCPI and HiSLIP. Degraded: optional, no cable is not a fault ---------------------- */
  { r(Rung::Eth),       Phase::Comms, "ethernet",    L::Degraded, r(Rung::Clock),  CFG_ETH_BUDGET_MS, Eth::begin, Eth::verify,       nullptr,            nullptr           },
};
/* clang-format on */

const uint8_t L::kStepCount = sizeof(kSteps) / sizeof(kSteps[0]);

static_assert(sizeof(L::kSteps) / sizeof(L::kSteps[0]) == (size_t)Rung::Count, "ladder and Rung disagree");

/* A Critical rung is down: every unpulled control to its safe level. */
void L::safeState()
{
    Pins::safeAll();
    SourceEnable::safe();
    ChargePump::safe();
    Setpoints::safe();
    SelfTest::safe();
    Ovp::safe();
    Relay::safe();
}

PA_COLD void ladderPumpAgain() { Ladder::recheck((int16_t)Rung::PumpUp); }
