// rst_trig_test.cpp - *RST and the trigger input: TRIG:ACT ON, *RST, a pulse on the trigger pin. The real board/ScpiBoard.cpp.
// Linked with /FORCE:UNRESOLVED: only what this path calls is given here. Build: test/host_tests.bat
#include <stdio.h>
#include "pins_pre.h"
#include "../src/board/ScpiBoard.cpp"

static uint32_t T = 1000u, g_pulses, g_on, g_off, g_stops; static bool g_late;
uint32_t millis() { return T; }
uint32_t micros() { return T * 1000u; }
namespace SourceMode { void stop() {} BattLogic::Pack &pack() { static BattLogic::Pack p; return p; } bool sequence() { return false; } }
namespace OutputSeq { void task() {} void off() {} void offSeen() { g_off++; } void forget() { g_late = g_stops == 0u; } const char *on() { g_on++; return nullptr; } St state() { return St::Off; } }
void Protect::overCurrent(uint32_t, uint32_t) {}
void Protect::fold(bool) {}
bool Protect::powerMw(uint32_t) { return true; }
namespace LimitMode { void set(LimitLogic::Set) {} }
void ChargePump::range(ChargePump::Range) {}
bool Sense::enable(bool) { return true; }
bool Ovp::setLimit(uint32_t) { return true; }
void Relay::dischargeOff() {}
namespace Logic { void listen(LogicTap::Bus) {} uint32_t pulses() { return g_pulses; } void trigOff() {} }
namespace DigIo { void off() {} }
bool CurCal::busy() { return false; }
void CurCal::stop() { g_stops++; }

int main()
{
    int bad = 0;
    ScpiBoard::task();
    (void)ScpiDev::set(ScpiDev::Par::TrigAct, 1u);   /* TRIG:ACT ON */
    g_pulses++; ScpiBoard::task();
    printf("     TRIG:ACT ON, a pulse: OUTP ON asked %u times\n", (unsigned)g_on);
    if (g_on != 1u) { printf("FAIL  the pulse turns the output on\n"); bad++; } else printf("ok    the pulse turns the output on\n");
    ScpiDev::reset();                                 /* *RST */
    g_on = 0u; g_pulses++; ScpiBoard::task();
    printf("     after *RST, a pulse: OUTP ON asked %u times, TRIG:ACT? %u\n", (unsigned)g_on, (unsigned)ScpiDev::get(ScpiDev::Par::TrigAct));
    if (g_on != 0u) { printf("FAIL  after *RST a pulse on the trigger pin does nothing\n"); bad++; } else printf("ok    after *RST a pulse on the trigger pin does nothing\n");
    /* its end puts the voltage and limit from before it back: behind forget() 0 V and no limit would not stay */
    if (g_late) { printf("FAIL  a running current calibration ends before the settings go\n"); bad++; } else printf("ok    a running current calibration ends before the settings go\n");
    printf("rst_trig_test: %s\n", bad ? "FAIL" : "pass");
    return bad;
}
