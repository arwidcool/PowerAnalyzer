/*
 * f5_keep_test.cpp (fable5) - what the front panel stores for the next start while the guided calibration has the unit:
 * CalGuide::start() sets Hold and remote sense off for itself. The real v5f/PanelUi.cpp, as guidekeep_test does it.
 */
#include <stdio.h>
#include "pins_pre.h"
#include "D:/pio-build/rev2/calfw/src/firmware/main-h417/src/v5f/PanelUi.cpp"

static uint32_t T = 1000u;
static bool     g_busy, g_sense = true;
static LimitLogic::Set g_lm = {LimitLogic::Trip, 100u};
uint32_t millis() { return T; }
uint32_t micros() { return T * 1000u; }
namespace ScpiDev {
uint32_t volt() { return 5000000u; }
uint32_t curr() { return 100000u; }
uint32_t ovp() { return 15000000u; }
uint8_t  rangeSet() { return 0u; }
bool     sense() { return g_sense; }
}
uint32_t Protect::powerMw() { return 5000u; }
bool     Protect::foldOn() { return true; }
uint32_t Protect::overDelayUs() { return 0u; }
uint32_t Protect::overMa() { return 3300u; }
bool     Relay::autoDischarge() { return false; }
uint32_t Relay::dischargeMs() { return 1000u; }
namespace OutputSeq { uint32_t maxMv() { return 15000u; } uint32_t maxUa() { return 3000000u; } }
namespace LimitMode { LimitLogic::Set get() { return g_lm; } }
namespace SourceMode { bool active() { return false; } }
bool CurCal::busy() { return g_busy; }
bool Cal::guiding() { return false; }

int main()
{
    follow();   /* the user: switch off at the limit, remote sense on */
    const unsigned lim0 = s_lim.atLimit, sense0 = s_sv.sense;
    /* CAL:GUID:STAR: CalGuide::start() does Sense::enable(false) and LimitMode::set({Hold, ms}) */
    g_busy  = true;
    g_sense = false;
    g_lm    = {LimitLogic::Hold, 100u};
    follow();
    const bool due = (s_due & (kLimRec | kSrcRec)) != 0u;
    printf("  user: at limit %u, sense %u. In the calibration the record holds: at limit %u, sense %u, write due %d\n", lim0, sense0, (unsigned)s_lim.atLimit, (unsigned)s_sv.sense, due);
    const int bad = s_lim.atLimit != lim0 || s_sv.sense != sense0;
    printf("f5_keep_test: %s\n", bad ? "FAIL: a power cut now brings the unit back with hold and without remote sense" : "pass");
    return bad;
}
