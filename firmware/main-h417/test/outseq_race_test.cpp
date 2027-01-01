// outseq_race_test.cpp - a new set voltage while the output starts with "charge first": what OUT+ has when the relay closes.
// The real board/OutputSeq.cpp. Build: test/host_tests.bat.
#include <stdio.h>
#include <stdint.h>
#include "system/Arduino_h417.h"
#include "../src/board/OutputSeq.cpp"
#include "board/ZeroSweep.h"

static uint32_t T = 100000u;
uint32_t millis() { return T; }
uint32_t micros() { return T * 1000u; }
static bool k1, cos_, lmr_; static uint16_t code; static uint32_t goal, ua; static uint32_t closedAtMv = UINT32_MAX, closes;
uint16_t Setpoints::codeForMv(uint32_t mv, bool) { return (uint16_t)(mv * 4u); }
int32_t  Setpoints::outUv(uint32_t c) { return (int32_t)c * 250; }
void     Setpoints::vsetMv(uint32_t mv) { code = (uint16_t)(mv * 4u); goal = mv; }
void     Setpoints::vsetJump(uint32_t mv) { code = (uint16_t)(mv * 4u); goal = 0u; }
void     Setpoints::vsetNow0() { code = 0u; goal = 0u; }
uint16_t Setpoints::vsetUserCode() { return code; }
uint16_t Setpoints::vsetCode() { return code; }
uint16_t Setpoints::vsetTargetCode() { return code; }
bool     Setpoints::vsetAtZero() { return code == 0u; }
uint32_t Setpoints::goalMv() { return goal; }
void     Setpoints::isetStart(bool) {}
void     Setpoints::isetSetUa(uint32_t u, bool, bool) { ua = u; }
static uint32_t outNow() { return cos_ ? code / 4u : 0u; }   /* OUT+ follows the set voltage at once, nothing on the posts */
uint32_t Ovp::limitMv() { return CFG_OVP_DEFAULT_MV; }
uint32_t Ovp::targetMv() { return code / 4u; }
bool     Ovp::outMv(uint32_t &mv, uint32_t) { mv = outNow(); return true; }
void     Ovp::contact(bool) {}
const char *Relay::closeK1() { if (!k1) { k1 = true; closes++; closedAtMv = outNow(); } return nullptr; }
void     Relay::openK1() { k1 = false; }
void     Relay::letDown() { k1 = false; }
bool     Relay::holding() { return k1; }
bool     Relay::k1Closed() { return k1; }
bool     Relay::discharging() { return false; }
const char *SourceEnable::cos(bool on) { cos_ = on && lmr_; return nullptr; }
void     SourceEnable::lmr(bool on) { lmr_ = on; if (!on) cos_ = false; }
bool     SourceEnable::lmrGood() { return lmr_; }
bool     SourceEnable::cosOn() { return cos_; }
bool     SourceEnable::lmrOn() { return lmr_; }
bool     SelfTest::running() { return false; }
uint32_t SelfTest::postsMv() { return 0u; }
void     SelfTest::postsForget() {}
namespace SourceMode {
bool startAt(uint32_t &, uint32_t &) { return false; }
bool active() { return false; }
bool sequence() { return false; }
void newVoltage() {}
uint32_t stepUa() { return 0u; }
uint32_t topMv() { return 0u; }
uint32_t topUa() { return 0u; }
}
namespace ZeroAll { void cancel() {} }
bool ZeroSweep::running() { return false; }
void ZeroSweep::stop() {}
ChargePump::Range ChargePump::asked() { return Range::Auto; }
void Cal::guideOff() {}
namespace Debug { void printf(const char *, ...) {} }

static int bad;
static void check(bool ok, const char *what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }

static uint32_t start(bool chargeFirst, uint32_t first, uint32_t then, uint32_t &high)
{
    OutputSeq::off(); k1 = cos_ = lmr_ = false; code = 0u; closedAtMv = UINT32_MAX; closes = 0u; T += 5000u; high = 0u;
    OutputSeq::setChargeFirst(chargeFirst);
    OutputSeq::setMv(first); OutputSeq::setUa(100000u);
    const char *no = OutputSeq::on(); if (no) { printf("     on() refused: %s\n", no); return UINT32_MAX; }
    bool sent = false;
    for (uint32_t n = 0u; n < 3000u; n++) {
        T++;
        OutputSeq::task();
        if (!sent && (chargeFirst ? OutputSeq::charging() : OutputSeq::state() == OutputSeq::St::Ramp)) { sent = true; OutputSeq::setMv(then); }   /* VOLT arrives now */
        if (k1 && outNow() > high) high = outNow();
    }
    if (!sent) printf("     the new voltage was never sent\n");
    return closedAtMv;
}

int main()
{
    uint32_t high;
    uint32_t at = start(true, 12000u, 12000u, high);
    printf("     charge first, 12 V, no change: relay closes with OUT+ at %lu mV, state %u\n", (unsigned long)at, (unsigned)OutputSeq::state());
    check(at == 10800u && OutputSeq::state() == OutputSeq::St::On, "charge first: the relay closes at 9/10 of the set voltage, output on");
    at = start(true, 12000u, 1000u, high);
    printf("     charge first, 12 V, then 1 V while OUT+ charges: relay closes with OUT+ at %lu mV, highest with the relay closed %lu mV, state %u (%s), set %lu mV\n",
           (unsigned long)at, (unsigned long)high, (unsigned)OutputSeq::state(), OutputSeq::why() ? OutputSeq::why() : "-", (unsigned long)OutputSeq::mv());
    check(at == UINT32_MAX || at <= 1000u, "a new, lower voltage during the start: the relay never closes over it");
    at = start(false, 12000u, 1000u, high);
    printf("     relay first, 12 V, then 1 V: relay closes with OUT+ at %lu mV, highest %lu mV\n", (unsigned long)at, (unsigned long)high);
    check(at <= 1000u && high <= 1000u, "without charge first the device never has more than the new voltage");
    printf("outseq_race_test: %s\n", bad ? "FAIL" : "pass");
    return bad != 0;
}
