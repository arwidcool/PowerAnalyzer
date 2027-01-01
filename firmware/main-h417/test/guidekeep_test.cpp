/*
 * guidekeep_test.cpp - what the front panel keeps for the next start while a guided calibration has the output at 14 V. The real
 * v5f/PanelUi.cpp, linked with /FORCE:UNRESOLVED: only what this way through it calls is here. Build: test/host_tests.bat
 */
#include <stdio.h>
#include "pins_pre.h"
#include "../src/v5f/PanelUi.cpp"

static uint32_t T = 1000u, g_mv = 5000u;
static bool     g_guide;
uint32_t millis() { return T; }
uint32_t micros() { return T * 1000u; }
namespace ScpiDev {
uint32_t volt() { return g_mv * 1000u; }
uint32_t curr() { return 100000u; }
uint32_t ovp() { return 15000000u; }
uint8_t  rangeSet() { return 0u; }
bool     sense() { return false; }
}
uint32_t Protect::powerMw() { return 5000u; }
bool     Protect::foldOn() { return true; }
uint32_t Protect::overDelayUs() { return 0u; }
uint32_t Protect::overMa() { return 3300u; }
bool     Relay::autoDischarge() { return false; }
uint32_t Relay::dischargeMs() { return 1000u; }
namespace OutputSeq { uint32_t maxMv() { return 15000u; } uint32_t maxUa() { return 3000000u; } }
namespace LimitMode { LimitLogic::Set get() { return LimitLogic::unpack(0u); } }
namespace SourceMode { bool active() { return false; } }
bool CurCal::busy() { return false; }
bool Cal::guiding() { return g_guide; }

int main()
{
    int bad = 0;
    follow();
    const unsigned first = s_sv.mv;
    g_guide = true;
    g_mv    = 14000u;   /* the point for 14 V: VOLT? tells it */
    follow();
    const unsigned mid = s_sv.mv;
    g_guide = false;
    g_mv    = 3300u;
    follow();
    printf("  kept: 5 V set %u mV, calibration at 14 V %u mV, 3.3 V set %u mV\n", first, mid, (unsigned)s_sv.mv);
    bad = first != 5000u || mid != 5000u || s_sv.mv != 3300u;
    printf("guidekeep_test: %s\n", bad ? "FAIL" : "pass");
    return bad;
}
