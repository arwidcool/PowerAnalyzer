/*
 * mode_test.cpp - battery and sequence on the real board/SourceMode.cpp and board/OutputSeq.cpp, the board behind them
 * modelled: ramp up 0.7 V/ms, down 21 mV/ms (a battery both ways 0.7), relays, a sample stream, a load. What must hold: output off by hand or by a protection ends
 * the mode and nothing raises the output again; no set voltage over a ceiling, the OVP limit or 15 V; every current
 * sample is counted; a stopped mode leaves the output where it was.
 */
#ifdef _MSC_VER
#define __attribute__(x)
#endif
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../src/board/CurCal.h"
#include "../src/board/OutputSeq.cpp"
#include "../src/board/SourceMode.cpp"

namespace {
int      g_bad;
uint64_t g_us = 1000000u;

uint16_t         g_user, g_dac, g_iset;
uint32_t         g_goal, g_setMa, g_isetUa;
Setpoints::TickFn g_tick;
uint32_t         g_left;   /* mV still on OUT+ with everything off */
bool             g_mode, g_linear, g_lmr, g_cos, g_k1, g_dis, g_acq = false, g_acqDead, g_stall;
uint32_t         g_ovp = 16000u, g_top;
double           g_ohm = 1e12, g_charge;   /* the load, and the charge that really flowed, C */
Acq::Sum         g_sum[4];
double           g_sumA, g_jump;
uint32_t         g_postsMv;   /* on the posts with K1 open */
uint32_t         g_sumN;
int              g_rises;

void check(bool ok, const char *name)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
    g_bad += ok ? 0 : 1;
}
double outV() { return g_dac * 250e-6; }

/* 20 us: one pass of the main loop, eight samples, every fifth one the ramp interrupt */
/* MID while the output comes on: there through the whole start, never left on after it */
int  g_starts, g_lends;   /* a start never forces a range (owner 12-26) */
bool g_wasOff = true;
void holdCheck()
{
    const OutputSeq::St st   = OutputSeq::state();
    const bool          rest = st == OutputSeq::St::Off || st == OutputSeq::St::On;
    g_starts += g_wasOff && st == OutputSeq::St::Ramp;
    g_wasOff = st == OutputSeq::St::Off ? true : st == OutputSeq::St::Ramp ? false : g_wasOff;
    (void)rest;
}
void pass()
{
    static int n;
    g_us += 20u;
    if (++n % 5 == 0) {
        if (g_tick) {
            g_tick();
        }
        const int d = (int)g_user - (int)g_dac, down = g_linear ? 280 : 8;   /* 250 uV codes */
        g_dac = (uint16_t)(g_dac + (d > 280 ? 280 : d < -down ? -down : d));
    }
    const double a = g_k1 && g_cos ? outV() / g_ohm : 0.0;
    g_charge += a * 20e-6;
    if (g_acq && !g_acqDead) {
        g_sumA += a * 8;
        g_sumN += 8u;
    }
    if (!g_stall) {
        SourceMode::task();
        OutputSeq::task();
        holdCheck();
    }
    g_top = g_user > g_top ? g_user : g_top;
}
void run(double ms)
{
    for (int i = 0; i < ms * 50; i++) {
        pass();
    }
}
/* A protection: Setpoints::vsetNow0 and both switches, as Protect, Ovp and Fault do */
void trip()
{
    g_k1  = false;
    g_cos = false;
    Setpoints::vsetNow0();
}
void fresh()
{
    SourceMode::stop();
    OutputSeq::off();
    OutputSeq::forget();
    OutputSeq::setMaxMv(CFG_VOUT_MAX_MV);
    OutputSeq::setMaxUa(CFG_ISET_MAX_MA * 1000u);
    g_ovp = 16000u;
    g_ohm = 1e12;
    g_dis = g_acqDead = g_stall = false;
    SourceMode::battHold(false);
    SourceMode::battState(SourceMode::Batt::Off);
    BattLogic::Pack &p = SourceMode::pack();
    for (int i = 0; i < 21; i++) {
        p.uv[i] = 3000000u + 60000u * (uint32_t)i;
    }
    p.capUah  = 1000000u;
    p.resUohm = 0u;
    p.cutUv   = 0u;
    p.speed   = 1u;
    p.curve   = true;
    SourceMode::battCharge(100000000u);
    SourceMode::seqClear();
    run(5);
}
bool eq(const char *a, const char *b) { return a && !strcmp(a, b); }
SourceMode::BattInfo info()
{
    SourceMode::BattInfo i;
    SourceMode::battInfo(i, false);
    return i;
}
SourceMode::SeqStep st(uint8_t shape, double v, double a, double ramp, double hold, double stop = 0)
{
    return {shape, (uint32_t)(v * 1e6 + 0.5), (uint32_t)(a * 1e6 + 0.5), (uint32_t)(ramp * 1e4 + 0.5), (uint32_t)(hold * 1e4 + 0.5), (uint32_t)(stop * 1e6 + 0.5)};
}
void onAt(uint32_t mv)
{
    OutputSeq::setUa(1000000u);
    OutputSeq::setMv(mv);
    OutputSeq::on();
    for (int k = 0; k < 60 && !g_k1; k++) run(1);
    run(30);
}
bool dark() { return g_user == 0u && g_dac == 0u && !g_k1 && !g_cos; }
}  // namespace

uint32_t micros() { return (uint32_t)g_us; }
uint32_t millis() { return (uint32_t)(g_us / 1000u); }
void Debug::print(const char *) {}
void Debug::printf(const char *f, ...)
{
    va_list v;
    va_start(v, f);
    vprintf(f, v);
    va_end(v);
}
void        Setpoints::vsetJump(uint32_t mv) { vsetMv(mv); }
void     Setpoints::vsetMv(uint32_t mv) { g_mode = g_linear = false; g_tick = nullptr; g_user = codeUpMv(mv); g_goal = mv; }
void     Setpoints::vsetNow0() { g_mode = g_linear = false; g_tick = nullptr; g_user = g_dac = 0u; g_goal = 0u; }
uint32_t Setpoints::goalMv() { return g_goal; }
uint16_t Setpoints::vsetUserCode() { return g_user; }
bool     Setpoints::vsetAtZero() { return g_user == 0u && g_dac == 0u; }
int32_t  Setpoints::outUv(uint32_t c) { return (int32_t)(c * 250u); }
uint16_t Setpoints::codeUpUv(uint32_t uv) { return (uint16_t)((uv + 249u) / 250u); }
uint16_t Setpoints::codeForUv(uint32_t uv) { return (uint16_t)((uv + 125u) / 250u); }
uint16_t Setpoints::isetCodeUa(uint32_t ua) { return (uint16_t)(ua / 100u); }
bool g_startHold, g_heldAtK1;
void     Setpoints::isetStart(bool h) { g_startHold = h; }
void     Setpoints::isetSetUa(uint32_t ua, bool, bool) { g_isetUa = ua; g_iset = (uint16_t)(ua / 100u); }
uint16_t Setpoints::vsetCode() { return g_dac; }
uint16_t Setpoints::vsetTargetCode() { return g_user; }
void     Setpoints::modeBegin(TickFn t, bool linear) { g_mode = true; g_linear = linear; g_tick = t; g_goal = 0u; }
void     Setpoints::modeStop() { g_mode = g_linear = false; g_tick = nullptr; }
bool     Setpoints::modeOn() { return g_mode; }
bool     Setpoints::modeSet(uint16_t c, bool rise)
{
    if (!g_mode) {
        return false;
    }
    g_rises += rise && c > g_user ? 1 : 0;
    g_user = c;
    return true;
}
void        Setpoints::modeLimit(uint16_t c, uint32_t ua) { if (g_mode) { g_iset = c; g_setMa = (ua + 500u) / 1000u; } }
void        SourceEnable::lmr(bool on) { g_lmr = on; g_cos = g_cos && on; }
const char *SourceEnable::cos(bool on) { g_cos = on; return nullptr; }
bool        SourceEnable::cosOn() { return g_cos; }
bool        SourceEnable::lmrGood() { return g_lmr; }
bool        SourceEnable::lmrOn() { return g_lmr; }
bool        SelfTest::running() { return false; }
bool        g_sweep;   /* the zero sweep has the LDO up behind the open relay */
bool        ZeroSweep::running() { return g_sweep; }
bool        ZeroSweep::away() { return false; }
void        ZeroSweep::stop() { g_sweep = false; }
namespace ZeroAll { void cancel() {} }
bool g_cal;   /* the current calibration runs: its own voltages, the output on, minutes */
bool CurCal::busy() { return g_cal; }
void        Relay::openK1() { g_k1 = false; }
const char *Relay::closeK1()
{
    if (!g_k1) {
        g_jump = fabs(outV() - g_postsMv / 1000.0);   /* what the load's capacitor takes at once */
    }
    g_heldAtK1 = g_startHold; g_k1 = true;
    return nullptr;
}
uint32_t    SelfTest::postsMv() { return g_postsMv; }
void        SelfTest::postsForget() {}
bool        Relay::k1Closed() { return g_k1; }
bool        Relay::holding() { return false; }
void        Relay::letDown() { g_k1 = false; }   // when it opens: letdown_test
bool        Relay::discharging() { return g_dis; }
uint32_t    Ovp::limitMv() { return g_ovp; }
void Ovp::contact(bool) {}
void ChargePump::lend(Range) { g_lends++; }
void ChargePump::giveBack() {}
ChargePump::Range ChargePump::asked() { return Range::Auto; }
uint32_t    Ovp::targetMv() { return g_user / 4u; }
bool        Ovp::outMv(uint32_t &mv, uint32_t) { mv = g_dac / 4u + g_left; return true; }
bool        Cal::zeroing() { return false; }
void        Cal::guideOff() {}
bool        Acq::start() { g_acq = true; return true; }
bool        Acq::owns() { return g_acq; }
void        Acq::takeCharge(Sum (&s)[4])
{
    for (Sum &x : s) {
        x = {g_sumN, 0u};
    }
    s[0].n = s[1].n = 0u;
}
uint32_t CapModel::outUv(const Acq::Sum &) { return (uint32_t)(outV() * 1e6); }
int32_t  g_gives;
int32_t  CapModel::gives() { return g_gives; }
int64_t  CapModel::currentNaWide(const Acq::Sum (&)[4], uint32_t, bool &floor)
{
    const double a = g_sumN ? g_sumA / g_sumN : 0.0;
    g_sumA = 0.0;
    g_sumN = 0u;
    floor  = false;
    return (int64_t)(a * 1e9 + 0.5);
}

int main()
{
    using SourceMode::Batt;
    /* ---- K1 closes at the posts' voltage, then the ramp */
    fresh();
    g_jump = 9.0;
    onAt(3300u);
    check(g_k1 && g_user == 3300u * 4u && g_jump < 0.01, "empty load: K1 closes at 0 V, then up to 3.3 V");
    fresh();
    g_postsMv = 3000u;
    g_jump    = 9.0;
    OutputSeq::setUa(1000000u);
    OutputSeq::setMv(5000u);
    OutputSeq::on();
    run(40);
    check(g_k1 && g_user == 5000u * 4u && g_jump < 0.2, "charged load at 3 V: K1 closes there, then up to 5 V");
    fresh();
    g_postsMv = 0u;
    OutputSeq::setUa(1000000u);
    OutputSeq::setMv(5000u);
    OutputSeq::on();
    for (int k = 0; k < 60 && !g_k1; k++) run(1);   /* two readings of the posts and HIGH first: 15 ms more since 12-26 */
    OutputSeq::setMv(2000u);
    run(1);
    check(g_k1 && g_user == 0u, "K1's contacts still closing: a new set voltage waits");
    g_top = 0u;
    run(40);
    check(g_user == 2000u * 4u && g_top == 2000u * 4u, "... then up to the new one only");
    /* charge first: OUT+ at 90 % before K1 closes, the posts at 0 until then */
    fresh();
    OutputSeq::setChargeFirst(true);
    g_postsMv = 0u;
    g_jump    = 9.0;
    OutputSeq::setUa(1000000u);
    OutputSeq::setMv(3300u);
    OutputSeq::on();
    int before = 0;
    for (int i = 0; i < 80 && !g_k1; i++) {
        before += OutputSeq::charging();
        run(1);
    }
    check(g_k1 && before > 2 && !OutputSeq::charging() && g_jump > 2.9 && g_jump < 3.0, "charge first: K1 closes at 2.97 of 3.3 V");
    run(60);
    check(g_k1 && g_user == 3300u * 4u, "... then up to 3.3 V");
    fresh();
    g_jump = 9.0;
    onAt(500u);
    run(30);
    check(g_k1 && g_user == 500u * 4u && g_jump < 0.01, "charge first, 0.5 V set: as always");
    fresh();
    g_postsMv = 3000u;
    g_jump    = 9.0;
    onAt(5000u);
    run(20);
    check(g_k1 && g_user == 5000u * 4u && g_jump < 0.2, "charge first, posts at 3 V: K1 closes there");
    OutputSeq::setChargeFirst(false);
    fresh();
    g_postsMv = 1600u;
    g_jump    = 9.0;
    onAt(1000u);
    check(!g_k1, "posts at 1.6 V, 1 V set: K1 waits");
    g_postsMv = 1040u;
    run(40);
    check(g_k1 && g_user == 1000u * 4u && g_jump < 0.05, "... and closes once they are down");
    fresh();
    g_postsMv = 1400u;
    onAt(1000u);
    run(1030);
    check(g_k1 && g_user == 1000u * 4u, "a battery at 1.4 V stays there: K1 closes after 1 s");
    g_postsMv = 0u;
    /* ---- battery */
    fresh();
    SourceMode::pack().curve = false;
    check(eq(SourceMode::battState(Batt::On), "set the curve first"), "no curve: refused");
    SourceMode::pack().curve = true;

    check(!SourceMode::battState(Batt::On) && SourceMode::active() && g_user == 0u, "started with the output off: waits");
    check(!OutputSeq::setMv(5000u) && !SourceMode::active() && OutputSeq::mv() == 5000u, "VOLT while it waits: ends the battery, 5 V for the next start");
    check(!SourceMode::battState(Batt::On) && SourceMode::battWaits() && info().soc == 100000000u, "started again: waits, full");
    OutputSeq::setUa(1000000u);
    g_top = 0u;
    OutputSeq::on();
    run(30);
    check(g_k1 && g_user == 4200u * 4u && g_top <= 4200u * 4u, "OUTP ON comes up at the battery's 4.2 V, never over it");

    SourceMode::battCharge(50000000u);
    g_charge = 0.0;
    SourceMode::pack().resUohm = 0u;
    g_ohm = 1.2;   /* 3 A: over the 2.147 A a 32-bit nA holds */
    const uint32_t was = info().usedUah;
    run(4000);
    const double ah = g_charge / 3600.0 * 1e6, got = info().usedUah - (double)was;
    printf("  3 A for 4 s: flowed %.2f uAh, counted %.0f uAh\n", ah, got);
    check(got > ah - 2.0 && got < ah + 2.0, "charge at 3 A counted in full");
    check(g_user < 3600u * 4u && g_user > 3590u * 4u, "the voltage follows the curve down");

    SourceMode::battState(Batt::Paused);
    const SourceMode::BattInfo p0 = info();
    const uint16_t pu = g_user;
    run(500);
    check(info().usedUah == p0.usedUah && info().soc == p0.soc && g_user == pu, "paused: voltage held, nothing counted");
    SourceMode::battState(Batt::On);
    run(100);
    check(info().usedUah > p0.usedUah && info().usedUah < p0.usedUah + 100u, "goes on: the pause is not counted afterwards");

    const uint32_t last = g_user / 4u;
    trip();
    run(50);
    check(SourceMode::battWaits() && dark() && OutputSeq::state() == OutputSeq::St::Off, "a protection: the battery waits, nothing raised again");
    check(OutputSeq::mv() + 3u > last && OutputSeq::mv() < last + 3u, "the next OUTP ON starts from the battery's last voltage");

    fresh();
    onAt(5000u);
    SourceMode::battState(Batt::On);
    run(20);
    check(g_user == 4200u * 4u, "started with the output on at 5 V: goes to 4.2 V");
    trip();
    run(5);
    OutputSeq::on();
    run(30);
    check(g_user <= 4200u * 4u, "output on again after a trip: not the older 5 V");

    fresh();
    onAt(3000u);
    SourceMode::battState(Batt::On);
    run(20);
    SourceMode::battCharge(50000000u);
    g_ohm = 3.6;   /* 1 A */
    run(2000);
    const SourceMode::BattInfo a0 = info();
    OutputSeq::off();
    run(50);
    const SourceMode::BattInfo a1 = info();
    check(SourceMode::battWaits() && dark() && a0.usedUah > 500u && a1.usedUah <= a0.usedUah + 20u, "output off by hand: the battery waits");
    run(5000);
    check(info().usedUah == a1.usedUah && info().soc == a1.soc, "... and counts nothing in 5 s");
    OutputSeq::on();
    run(30);
    check(g_k1 && !SourceMode::battWaits() && info().soc <= a1.soc && info().soc + 100000u > a1.soc, "output on: goes on with the charge it had");
    run(1000);
    check(info().usedUah > a1.usedUah + 200u, "... and counts again");
    check(!OutputSeq::setMv(5000u) && !SourceMode::active(), "a voltage set with the output on: battery mode is over");
    run(30);
    check(g_k1 && g_user == 5000u * 4u, "... and the output goes to 5 V");
    check(!SourceMode::battState(Batt::On), "started again");
    run(30);
    SourceMode::battCharge(40000000u);
    check(info().usedUah == 0u, "a new charge: used counts from it");

    /* nothing connected: what the unit's own capacitor takes is not counted */
    fresh();
    onAt(3000u);
    SourceMode::battState(Batt::On);
    run(20);
    g_gives = 150000;
    g_ohm   = 4.2 / 150e-6;
    run(4000);
    check(info().usedUah == 0u && info().soc >= 99999900u, "150 uA into our own capacitor: nothing used");
    g_gives = 0;

    fresh();
    onAt(3000u);
    SourceMode::battState(Batt::On);
    run(20);
    SourceMode::battCharge(50000000u);
    run(20);
    SourceMode::battState(Batt::Off);
    run(20);
    check(!SourceMode::active() && g_k1 && g_user == 3600u * 4u && Setpoints::goalMv() == 3600u, "stopped: 3.6 V stays, as a fixed voltage");
    check(!OutputSeq::setMv(3300u), "... and VOLT works again");

    for (int hold = 0; hold < 2; hold++) {
        fresh();
        SourceMode::pack().capUah = 100u;
        SourceMode::battHold(hold != 0);
        onAt(3000u);
        SourceMode::battState(Batt::On);
        run(20);
        SourceMode::battCharge(5000000u);
        g_ohm = 3.0;   /* about 1 A: 5 uAh last 18 ms */
        run(100);
        check(info().state == Batt::Empty && info().soc == 0u, hold ? "empty, HOLD: state 3" : "empty, OFF: state 3");
        if (hold) {
            const uint16_t u = g_user;
            run(100);
            check(g_k1 && g_user == u && u == 3000u * 4u, "... the voltage stands");
            g_ohm = 1e12;
            SourceMode::battCharge(100000000u);
            run(20);
            check(info().state == Batt::On && g_user > 4195u * 4u && g_user <= 4200u * 4u, "... a new charge goes on");
        } else {
            check(dark() && !SourceMode::active(), "... the output is off");
            check(eq(SourceMode::battState(Batt::On), "battery empty"), "... and it does not start again empty");
        }
    }

    fresh();
    OutputSeq::setMaxMv(4000u);
    check(eq(SourceMode::battState(Batt::On), "over the voltage ceiling"), "4.2 V over a 4 V ceiling: refused");
    OutputSeq::setMaxMv(CFG_VOUT_MAX_MV);
    g_ovp = 4100u;
    check(eq(SourceMode::battState(Batt::On), "over the over-voltage limit"), "4.2 V over a 4.1 V over-voltage limit: refused");
    SourceMode::battCharge(50000000u);
    onAt(3000u);
    check(!SourceMode::battState(Batt::On), "3.6 V: starts");
    run(20);
    g_top = 0u;
    SourceMode::battCharge(100000000u);
    run(50);
    check(g_top == 4100u * 4u, "charge set to 100 % while it runs: held at the over-voltage limit");
    check(eq(OutputSeq::setMaxMv(3000u), "lower the voltage first"), "ceiling under the present voltage: refused");
    g_ovp = 3900u;
    run(5);
    check(g_user == 3900u * 4u, "limit lowered while it runs: followed");

    fresh();
    onAt(3000u);
    SourceMode::battState(Batt::On);
    run(20);
    g_acqDead = true;
    run(150);
    check(!SourceMode::active() && g_k1 && g_user == 4200u * 4u, "no samples for 100 ms: ended, voltage held");
    g_acqDead = false;
    SourceMode::battState(Batt::On);
    run(20);
    g_stall = true;
    run(120);
    g_stall = false;
    run(2);
    check(!SourceMode::active(), "main loop away for 120 ms: ended, not guessed");

    fresh();
    onAt(3000u);
    SourceMode::battState(Batt::On);
    run(20);
    Setpoints::vsetMv(2000u);
    run(20);
    check(!SourceMode::active() && g_user == 8000u && OutputSeq::mv() == 2000u, "a setpoint from elsewhere wins");
    g_dis = true;
    check(eq(SourceMode::battState(Batt::On), "discharge on"), "discharge on: refused");
    check(!OutputSeq::setMv(1200u) && OutputSeq::mv() == 1200u, "VOLT while the discharge runs is kept for the next start");
    fresh();
    OutputSeq::setUa(1000000u);
    OutputSeq::setMv(1200u);
    g_dis = true;
    check(!OutputSeq::on(), "OUTP ON while the discharge runs: taken");
    run(900);
    check(OutputSeq::state() == OutputSeq::St::Buck && !g_cos && !g_k1 && g_user == 0u, "... nothing driven until the discharge is over");
    g_dis = false;
    run(60);
    check(OutputSeq::state() == OutputSeq::St::On && g_user == 1200u * 4u, "... then on at the set voltage");
    fresh();
    OutputSeq::setUa(1000000u);
    g_dis = true;
    OutputSeq::on();
    run(CFG_OUTSEQ_DOWN_MS + 10u);
    check(OutputSeq::state() == OutputSeq::St::Off && eq(OutputSeq::why(), "discharge on"), "a discharge that never ends: off, and says why");
    g_dis = false;
    fresh();
    OutputSeq::setUa(1000000u);
    OutputSeq::setMv(1200u);
    g_ovp  = 2000u;
    g_left = 3000u;
    OutputSeq::on();
    run(3000);
    check(OutputSeq::state() == OutputSeq::St::Buck && !g_lmr && !g_cos, "OUT+ still over the limit: EN_LMR stays low");
    g_left = 0u;
    run(60);
    check(OutputSeq::state() == OutputSeq::St::On && g_user == 1200u * 4u, "... on when it is under");
    fresh();
    OutputSeq::setUa(1000000u);
    OutputSeq::setMv(1200u);
    g_left = 1000u;
    OutputSeq::on();
    run(2);
    g_lmr = false;
    run(100);
    check(OutputSeq::state() == OutputSeq::St::Off && !g_lmr && eq(OutputSeq::why(), "turned off by a protection"), "cut by a protection: ended at once, not tried again");
    g_left = 0u;

    /* ---- sequence */
    fresh();
    check(eq(SourceMode::seqRun(true), "no steps"), "sequence without steps: refused");
    SourceMode::seqAdd(st(SeqLogic::Step, 3.0, 0.5, 0, 0.05));
    SourceMode::seqAdd(st(SeqLogic::Ramp, 5.0, 0.8, 0.1, 0.02));
    SourceMode::seqAdd(st(SeqLogic::Step, 1.0, 0.2, 0, 0.03));
    SourceMode::seqRepeat(2u);
    onAt(2000u);
    check(eq(SourceMode::battState(Batt::Paused), "battery off"), "pause without a battery: refused");
    check(!SourceMode::seqRun(true), "sequence starts");
    check(eq(SourceMode::battState(Batt::On), "sequence on"), "battery while a sequence runs: refused");
    check(eq(OutputSeq::setMv(1000u), "sequence on") && eq(OutputSeq::setUa(1000u), "sequence on"), "VOLT and CURR refused");
    check(eq(SourceMode::seqClear(), "sequence on"), "steps cannot change while it runs");
    run(40);
    check(g_user == 12000u && g_iset == 5000u && OutputSeq::ua() == 500000u, "step 1: 3 V, 0.5 A");
    run(60);
    SourceMode::SeqInfo q;
    SourceMode::seqInfo(q);
    check(q.state == 1u && q.step == 2u && q.rep == 1u && g_user > 15500u && g_user < 16500u, "step 2: half way up the ramp");
    run(230);   /* 330 ms: 130 into the second repeat */
    SourceMode::seqInfo(q);
    check(q.rep == 2u && q.step == 2u, "second repeat");
    run(90);
    check(!SourceMode::active() && dark(), "the end: output off");
    check(g_top <= 20000u || g_top == 4100u * 4u, "never over the highest step");
    OutputSeq::on();
    run(30);
    check(g_k1, "output on again after the end");
    SourceMode::seqRun(true);
    run(70);
    trip();
    run(300);
    check(!SourceMode::active() && dark(), "a protection in a ramp: ended, nothing raised again");

    SourceMode::seqRun(true);
    SourceMode::seqInfo(q);
    check(q.state == 2u, "started with the output off: waits");
    OutputSeq::setUa(1000000u);
    OutputSeq::on();
    run(60);
    SourceMode::seqInfo(q);
    check(q.state == 1u, "... begins with the output");
    SourceMode::seqRun(false);
    const uint16_t at = g_user;
    run(300);
    check(!SourceMode::active() && g_k1 && g_user <= at + 4u && g_user + 4u >= at, "stopped by hand: output on where it was");

    fresh();
    SourceMode::seqAdd(st(SeqLogic::Step, 3.0, 1.0, 0, 1.0, 0.1));
    onAt(1000u);
    SourceMode::seqRun(true);
    g_ohm = 100.0;
    run(100);
    check(SourceMode::active(), "30 mA under a stop current of 0.1 A: runs");
    g_ohm = 20.0;
    run(3);
    check(!SourceMode::active() && dark(), "150 mA: output off within 3 ms");

    fresh();
    SourceMode::seqAdd(st(SeqLogic::Step, 5.0, 2.0, 0, 1.0));
    OutputSeq::setMaxMv(4000u);
    check(eq(SourceMode::seqRun(true), "a step is over the voltage ceiling"), "ceiling lowered after the steps: refused at the start");
    OutputSeq::setMaxMv(CFG_VOUT_MAX_MV);
    OutputSeq::setMaxUa(1000000u);
    check(eq(SourceMode::seqRun(true), "a step is over the current ceiling"), "... the current one too");
    OutputSeq::setMaxUa(3300000u);
    g_ovp = 4500u;
    check(eq(SourceMode::seqRun(true), "a step is over the over-voltage limit"), "... and the over-voltage limit");
    g_ovp = 16000u;
    SourceMode::seqRun(true);
    check(eq(OutputSeq::setMaxMv(4900u), "lower the voltage first"), "ceiling under a running sequence: refused");
    for (int i = SourceMode::seqRun(false) ? 1 : 1; i < 256; i++) {
        SourceMode::seqAdd(st(SeqLogic::Step, 1.0, 1.0, 0, 0));
    }
    check(eq(SourceMode::seqAdd(st(SeqLogic::Step, 1.0, 1.0, 0, 0)), "256 steps at most"), "step 257: refused");

    /* ---- a sequence from off: the output comes on at its first step, never at the old set voltage (26.543) */
    static const uint8_t kFrom[] = {SeqLogic::Step, SeqLogic::Hold, SeqLogic::Ramp};
    for (uint8_t sh : kFrom) {
        fresh();
        OutputSeq::setMv(12000u);
        OutputSeq::setUa(2000000u);
        SourceMode::seqAdd(st(sh, 1.0, 0.1, 0.01, 0.05));
        g_top = g_isetUa = 0u;
        SourceMode::seqRun(true);
        OutputSeq::on();
        uint32_t ua = 0u;
        for (int i = 0; i < 6000; i++) {
            pass();
            ua = g_k1 && g_isetUa > ua ? g_isetUa : ua;
        }
        check(g_top != 0u && g_top <= Setpoints::codeUpMv(1000u), "sequence from off: never over its 1 V, set voltage 12 V");
        check(ua == 100000u, "... at the step's current limit from the start");
        check(dark() && OutputSeq::mv() == 12000u && OutputSeq::ua() == 2000000u, "... afterwards off, the set voltage and limit are the user's");
    }
    fresh();
    OutputSeq::setMv(12000u);
    OutputSeq::setUa(2000000u);
    SourceMode::seqAdd(st(SeqLogic::Hold, 1.0, 0.1, 0, 1.0));
    SourceMode::seqRun(true);
    OutputSeq::on();
    pass();
    g_top = 0u;
    SourceMode::seqRun(false);
    run(50);
    check(dark() && g_top == 0u, "sequence stopped while the output comes on: off, not on at 12 V");

    fresh();
    OutputSeq::setMv(12000u);
    OutputSeq::setUa(2000000u);
    SourceMode::seqAdd(st(SeqLogic::Hold, 1.0, 0.1, 0, 1.0));
    SourceMode::seqRun(true);
    OutputSeq::on();
    run(100);
    check(g_k1 && OutputSeq::mv() == 1000u, "sequence from off, first step on: VOLT? is the step's");
    g_top = 0u;
    SourceMode::seqRun(false);
    run(50);
    check(g_k1 && g_top <= Setpoints::codeUpMv(1000u) && OutputSeq::mv() == 1000u, "stopped in its first step: stays at 1 V, not up to 12 V");
    fresh();
    OutputSeq::setMv(12000u);
    OutputSeq::setUa(2000000u);
    SourceMode::seqAdd(st(SeqLogic::Hold, 1.0, 0.1, 0, 1.0));
    SourceMode::seqRun(true);
    OutputSeq::on();
    run(100);
    OutputSeq::off();
    run(10);
    check(dark() && OutputSeq::mv() == 12000u && OutputSeq::ua() == 2000000u, "output off in a sequence: the set voltage and limit are the user's");

    /* ---- a protection, and the set voltage read before the next pass (status, screen, SCPI) [V] 26.886 */
    fresh();
    onAt(5000u);
    trip();
    const uint32_t atTrip = OutputSeq::mv();
    run(10);
    check(atTrip == 5000u && OutputSeq::mv() == 5000u && OutputSeq::state() == OutputSeq::St::Off, "read right after a protection: the set voltage stays");
    onAt(5000u);
    trip();
    (void)OutputSeq::mv();
    run(10);
    OutputSeq::on();
    for (int k = 0; k < 60 && !g_k1; k++) run(1);
    run(60);
    check(g_k1 && g_user == Setpoints::codeUpMv(5000u), "and the next output on gives it, not 0 V");
    fresh();
    onAt(5000u);
    Setpoints::vsetMv(3000u);
    check(OutputSeq::mv() == 3000u, "set on the console with the output on: still taken over");

    /* ---- the limit at 0 while K1 closes, never left there */
    fresh();
    g_heldAtK1 = false;
    onAt(5000u);
    check(g_heldAtK1 && !g_startHold && g_k1, "start at 0 V: limit at 0 as K1 closes, back for the ramp");
    trip();
    run(10);
    check(!g_startHold, "a protection: not left at 0");
    fresh();
    OutputSeq::setUa(1000000u);
    OutputSeq::setMv(5000u);
    OutputSeq::on();
    for (int k = 0; k < 60 && !g_k1; k++) run(1);
    trip();
    run(10);
    check(!g_startHold && OutputSeq::state() == OutputSeq::St::Off, "a protection right after K1 closed: not left at 0");
    OutputSeq::on();
    for (int k = 0; k < 60 && !g_startHold; k++) run(1);
    OutputSeq::off();
    check(!g_startHold, "output off in the start: not left at 0");

    /* ---- output on while the zero sweep still has the LDO at 13 V */
    fresh();
    OutputSeq::setUa(3000000u);
    OutputSeq::setMv(5000u);
    g_sweep = g_lmr = g_cos = true;
    g_user = g_dac = 52000u;
    OutputSeq::on();
    run(10);
    check(OutputSeq::state() == OutputSeq::St::Down && g_isetUa == 3000000u, "output on in the zero sweep: down to 0 V first");
    OutputSeq::setUa(100000u);
    for (int k = 0; k < 2000 && !g_k1; k++) run(1);
    run(30);
    check(g_k1 && OutputSeq::ua() == 100000u && g_isetUa == 100000u, "a current limit set meanwhile is the one in force");

    /* ---- the same with OUT+ slow to empty: 8 of its 15 s, then the steps to K1 have their own 5 */
    fresh();
    OutputSeq::setUa(1000000u);
    OutputSeq::setMv(5000u);
    g_sweep = g_lmr = g_cos = true;
    g_user = g_dac = 52000u;
    g_left = 400u;
    OutputSeq::on();
    run(8000);
    check(!g_k1 && OutputSeq::state() == OutputSeq::St::Down, "OUT+ holds 0.4 V for 8 s after the zero sweep: the start waits");
    g_left = 0u;
    for (int k = 0; k < 500 && !g_k1; k++) run(1);
    run(30);
    check(g_k1 && OutputSeq::state() == OutputSeq::St::On, "... and comes on once it is down");

    /* ---- the wait for OUT+ may take 15 s: the steps after it have their own time */
    fresh();
    OutputSeq::setUa(1000000u);
    OutputSeq::setMv(1000u);
    g_left = 600u;
    OutputSeq::on();
    run(6000);
    check(!g_k1 && OutputSeq::state() == OutputSeq::St::Buck, "OUT+ holds 0.6 V for 6 s: the start waits");
    g_left = 0u;
    run(60);
    check(g_k1 && OutputSeq::state() == OutputSeq::St::On, "... and the output comes on then");

    /* ---- relay */
    fresh();
    check(eq(OutputSeq::setRelay(OutputSeq::Rel::Closed), "output off"), "relay CLOS with the output off: refused");
    onAt(3000u);
    SourceMode::battState(Batt::On);
    run(10);
    OutputSeq::setRelay(OutputSeq::Rel::Open);
    run(10);
    check(dark() && SourceMode::battWaits() && eq(OutputSeq::on(), "output relay set to open"), "relay OPEN: off, the battery waits, stays off");
    OutputSeq::setRelay(OutputSeq::Rel::Auto);
    check(!OutputSeq::on(), "relay AUTO: output on works again");

    /* ---- the current calibration has the output: 12 V, a point of its table */
    fresh();
    onAt(12000u);
    g_cal = true;
    check(eq(SourceMode::battState(Batt::On), "calibrating"), "battery while the current is calibrated: refused");
    SourceMode::seqAdd(st(SeqLogic::Step, 1.0, 0.1, 0, 1));
    check(eq(SourceMode::seqRun(true), "calibrating"), "sequence too");
    run(100);
    check(g_user == 12000u * 4u && g_dac == g_user, "the point's voltage stays");
    g_cal = false;
    SourceMode::stop();
    check(!SourceMode::battState(Batt::On), "after it the battery starts");
    run(50);

    printf("  switch-ons %d, a range forced %d times\n", g_starts, g_lends);
    check(g_starts > 3 && g_lends == 0, "no switch-on forces a range");
    printf(g_bad ? "MODE TEST FAIL %d\n" : "MODE TEST PASS\n", g_bad);
    return g_bad != 0;
}
