/*
 * overcurr_test.cpp - the over-current trip (CURR:PROT) on the real board/Protect.cpp. The unit's own 47 uF takes up to 36 mA while the
 * set voltage rises: that is no current of the device, and with nothing connected a trip at 20 mA must not act. A device over the trip does.
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

static struct { uint32_t CTLR; } g_rcc = {0xFFFFFFFFu};
#define RCC (&g_rcc)
#define RCC_HSERDY 1u
enum { PE1 = 0x41 };
#include "../src/board/Protect.cpp"

static uint32_t g_us = 1000000u, g_ms;
static bool     g_cos, g_k1, g_step = true;
static int32_t  g_own;   /* nA into our own capacitor */
static int      g_bad;

uint32_t micros() { return g_us; }
uint32_t millis() { return g_us / 1000u; }
int      digitalRead(uint32_t) { return 1; }
const char *SourceEnable::cos(bool on) { g_cos = on; return nullptr; }
bool SourceEnable::cosOn() { return g_cos; }
bool SourceEnable::lmrOn() { return true; }
bool SourceEnable::lmrGood() { return true; }
void SourceEnable::lmr(bool) {}
bool Relay::k1Closed() { return g_k1; }
void Relay::openK1() { g_k1 = false; }
void     Setpoints::vsetNow0() {}
void     Setpoints::isetCap(uint32_t, bool) {}
uint32_t Setpoints::limitMa() { return 1000u; }
uint32_t Setpoints::setLimitMa() { return 1000u; }
void     Setpoints::ccSample(uint32_t) {}
bool     Setpoints::rampCurrent(uint32_t, uint32_t, uint32_t) { return false; }
bool     Setpoints::parseMilli(const char *, uint32_t &) { return false; }
bool Ovp::outMv(uint32_t &mv, uint32_t) { mv = 15000u; return true; }
namespace CapModel {
int32_t gives() { return g_own; }
bool    outUvNow(uint32_t &uv) { uv = 15000000u; return g_step; }
}
namespace Acq { void keepTrip() {} void dead() {} }
namespace Adc51701 { bool read(uint8_t, DoneFn, void *) { return false; } uint32_t uvOf(uint16_t) { return 0u; } }
bool     PumpMon::mv(uint32_t &mv, bool &sat, uint32_t) { mv = 26000u; sat = false; return true; }
uint32_t PumpMon::outThen() { return 15000u; }
uint32_t PumpMon::atMs() { return millis(); }
bool RailMon::vinMv(uint32_t &mv, uint32_t) { mv = 24000u; return true; }
bool ChargePump::testMode() { return false; }
bool UsbPd::contractOk() { return false; }
bool UsbPd::regaining() { return false; }
namespace Watchdog { void powerOk() {} WatchLogic::What take() { return WatchLogic::None; } }
namespace LimitMode { void sample(uint32_t, uint32_t) {} uint32_t cap(uint32_t ma) { return ma; } bool watches() { return false; } void cmd(uint8_t, char **) {} }
namespace Fault { void raise(uint8_t, uint16_t, Sev) {} }
Fault::Sev faultRuntimeSeverity(uint8_t) { return Fault::Error; }
namespace Debug {
void  print(const char *) {}
void  printf(const char *, ...) {}
char *fixed(char *b, size_t, int32_t, uint8_t) { b[0] = 0; return b; }
}

/* ms at own + device mA, a reading every 50 us. What the model says comes one step of 1 ms later. */
static void run(double ms, double own, double dut)
{
    static double was;
    for (int k = 0; k < ms * 20; k++) {
        g_us += 50u;
        if (k % 20 == 0) {
            g_own = (int32_t)(was * 1e6);
            was   = own;
        }
        Protect::foldSample(g_us, (uint32_t)((own + dut > 0 ? own + dut : 0) * 1000));
    }
}
static void check(const char *what, bool stays, double own, double ms, double dut, bool model = true)
{
    g_cos = g_k1 = true;
    g_step = model;
    Protect::overCurrent(20u, CFG_OCP_DELAY_US);
    run(20, 0, dut < 20 ? dut : 0);
    run(ms, own, dut);
    run(20, 0, dut < 20 ? dut : 0);
    const bool ok = g_cos == stays;
    g_bad += !ok;
    printf("%-4s %s: %s\n", ok ? "ok" : "FAIL", what, g_cos ? "stays on" : "OUTPUT OFF");
}

int main()
{
    check("trip 20 mA, 0 to 5 V, nothing connected: 33 mA for 7 ms", true, 33, 7.2, 0);
    check("... 0 to 15 V: 36 mA for 21 ms", true, 36, 21.5, 0);
    check("... with a device of 15 mA", true, 33, 7.2, 15);
    check("... with a device of 25 mA", false, 33, 7.2, 25);
    check("a device of 25 mA, the voltage stands", false, 0, 7.2, 25);
    check("a device of 25 mA for 4 ms: under the delay", true, 0, 4, 25);
    check("a short: the capacitor gives 500 mA, the device takes 1 A", false, -500, 7.2, 1000);
    check("the model stands still, nothing is taken off: 33 mA", false, 33, 7.2, 0, false);
    puts(g_bad ? "OVERCURR FAIL" : "OVERCURR PASS");
    return g_bad != 0;
}
