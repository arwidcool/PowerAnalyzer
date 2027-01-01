/* rangeunit.h - the unit's own board/RangeCmp.cpp (with SoftRange, FastRange, LowLift) on the PC. What it calls is modelled here: the range
 * pins, the gate waits and the trip of Acq, the wave of Setpoints. sample() takes the three amplifiers' currents every 2 us.
 * RANGECMP: the file under test, so an older one can run beside it. */
#pragma once
#include <initializer_list>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#ifdef _MSC_VER
#include <functional>
#include <string>
#include <xutility>
#define __asm
#define volatile(...)
#endif
#include "system/Arduino_h417.h"
#ifndef RANGECMP
#define RANGECMP "../src/board/RangeCmp.cpp"
#endif
#include RANGECMP
#ifndef OLD_FW
#include "board/LowLift.h"
#endif
#undef volatile
#undef __asm

namespace Unit {
double   now = 10e6;                                   /* us */
double   noise[3] = {.35e-6, 19e-6, 2e-3};             /* A, one sample */
double   zero[3] = {73e-6, 219e-6, 5e-3};              /* A, read with no load */
double   mv = 4000.;
uint32_t vset = 16982u;
bool     on = true, settingNew = false;
ChargePump::Hold hold = ChargePump::Hold::None;
uint32_t seed = 1u;
double   uni() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.; }
double   gauss() { double s = 0; for (int i = 0; i < 12; i++) s += uni(); return s - 6.; }

const double kLsb[3] = {2.5 / 65536 / 4000., 2.5 / 65536 / 40., 2.5 / 65536 / .4};
constexpr double kPed = CFG_INA_REF_UV * 65536. / 2.5e6;

/* Acq */
uint8_t  rd = 2, aim = 2;
double   aimUs = -1e9, blankTo = 0., tripAt = -1., liftAt = -1.;
bool     wOn = false;
uint16_t limit = 0xFFFFu, w[4] = {};
int      k = 0;
void   (*over)() = nullptr;
void   (*pair)(const uint16_t *, uint8_t) = nullptr;

int      lift = 0, liftUa = 0, lifts = 0;              /* codes on the DAC now */
struct Ev { double t; int r; };                        /* 0 to 2 the pins; 10 a wave, 11 it stopped early */
std::vector<Ev> ev;
int      wave = 0;
#ifndef OLD_FW
LowLift  up;
#endif

int pins()
{
    switch (hold) {
    case ChargePump::Hold::Low: return 0;
    case ChargePump::Hold::Fine: case ChargePump::Hold::Mid: case ChargePump::Hold::Step: return 1;
    default: return 2;
    }
}
void sample(const double (&i)[3])
{
    now += 2.;
#ifndef OLD_FW
    if (liftAt >= 0. && now >= liftAt) {
        liftAt = up.on() ? liftAt + CFG_CC_TICK_US : -1.;
        lift   = up.next();
        if (!up.on()) { liftAt = -1.; lift = 0; }
    }
#endif
    if (tripAt >= 0. && now >= tripAt) {
        tripAt = -1.; wOn = false;
        over();
    }
    if (!wOn || now < blankTo) return;
    const double c0 = kPed + i[rd] / kLsb[rd] + noise[rd] / kLsb[rd] * gauss(), v = mv * (CFG_DIV_LDO_VOLT_PPM / 1000u) / 1e3 * 65536. / 2500.;
    const double c  = CFG_ACQ_FIVE ? c0 + (v - c0) * CFG_ACQ_CARRY_1 / 65536. * .4 : c0;
    const uint16_t s = (uint16_t)(c < 1. ? 1. : c > 65535. ? 65535. : c);
    if (limit != 0xFFFFu && s > limit && tripAt < 0.) { tripAt = now + 1.; }
    if (tripAt >= 0.) return;
    w[k & 3] = s;
    if ((++k & 1) == 0) pair(w, (k & 3) == 0 ? 1u : 0u);
}
void pass() { RangeCmp::task(); }                      /* the main loop */
}  // namespace Unit

ExtiStub g_exti;
int      digitalRead(uint32_t) { return 1; }
uint32_t micros() { return (uint32_t)Unit::now; }
uint32_t millis() { return (uint32_t)(Unit::now / 1000.); }

/* ChargePump: the holds as the real one leaves them */
static void autoHold()
{
#ifdef OLD_FW
    Unit::hold = ChargePump::Hold::None;
#else
    Unit::hold = Gates::fast() ? ChargePump::Hold::High : ChargePump::Hold::None;
#endif
}
bool ChargePump::holdFine(Hold h)
{
    const int was = Unit::pins();
    Unit::hold = h;
    if (Unit::pins() != was) Unit::ev.push_back({Unit::now, Unit::pins()});
    Acq::rangeChanged();
    return true;
}
void ChargePump::releaseFine() { if (heldFine() || Unit::hold == Hold::None) { autoHold(); Acq::rangeChanged(); } }
#ifndef OLD_FW
void ChargePump::park() { if (!heldFine()) autoHold(); }
bool Settings::newParts() { return Unit::settingNew; }
bool Settings::setNewParts(bool on) { Unit::settingNew = on; return true; }
bool Setpoints::lift(uint32_t ua)
{
    if (Unit::wave == 0 || Unit::liftAt >= 0. || !Unit::up.start(Unit::vset, ua)) return false;
    Unit::lift = Unit::up.next(); Unit::liftAt = Unit::now + CFG_CC_TICK_US; Unit::liftUa = (int)ua; Unit::lifts++;
    Unit::ev.push_back({Unit::now, 10});
    return true;
}
void Setpoints::liftStop()
{
    if (Unit::liftAt >= 0. || Unit::lift != 0) { Unit::up.stop(); Unit::liftAt = -1.; Unit::lift = 0; Unit::ev.push_back({Unit::now, 11}); }
}
#endif
bool ChargePump::heldFine() { return Unit::hold == Hold::Low || Unit::hold == Hold::Fine || Unit::hold == Hold::Top; }
bool ChargePump::heldLow() { return Unit::hold == Hold::Low; }
bool ChargePump::heldHigh() { return Unit::hold == Hold::High; }
bool ChargePump::held() { return Unit::hold == Hold::Mid; }
bool ChargePump::holdMid(bool) { return false; }
bool ChargePump::holdHigh(bool) { return false; }
bool ChargePump::stepMid() { return false; }
bool ChargePump::going() { return false; }
bool ChargePump::pumpOn() { return true; }
void ChargePump::range(Range) {}
void ChargePump::task() {}
void ChargePump::releaseHoldIsr() {}
ChargePump::Range ChargePump::rangeNow() { return Range::Auto; }
ChargePump::Hold  ChargePump::holdNow() { return Unit::hold; }

/* Acq: rangeChanged(), settling(), gateOff() as in Acq.cpp */
bool Acq::settling() { return Unit::aim < Unit::rd; }
bool Acq::gateOff()
{
    const bool low = Unit::aim == 0;
#ifdef OLD_FW
    return (uint32_t)(Unit::now - Unit::aimUs) >= (low ? CFG_GATE_OFF_LOW_US : CFG_GATE_OFF_MID_US);
#else
    return (uint32_t)(Unit::now - Unit::aimUs) >= (Gates::fast() ? (low ? CFG_FAST_OFF_LOW_US : CFG_FAST_OFF_MID_US) : low ? CFG_GATE_OFF_LOW_US : CFG_GATE_OFF_MID_US);
#endif
}
static uint8_t s_readAsU;   /* as Acq::readAs(): a coarser amplifier than the pins say */
static uint8_t physU() { const int p = Unit::pins(); return (uint8_t)(p < s_readAsU ? s_readAsU : p); }
void Acq::rangeChanged()
{
    const uint8_t r = physU();
    if (r != Unit::aim) { Unit::aim = r; Unit::aimUs = Unit::now; }
    if (r == Unit::rd || (settling() && (Unit::wOn || !gateOff()))) return;
    Unit::rd = r;
}
bool Acq::watch(uint16_t l, void (*o)(), void (*p)(const uint16_t *, uint8_t), bool (*)(uint16_t))
{
    Unit::limit = l; Unit::over = o; Unit::pair = p; Unit::wOn = true; Unit::blankTo = Unit::now + 7.; Unit::k = 0; Unit::tripAt = -1.;
    for (auto &x : Unit::w) x = 0;
    return true;
}
void Acq::watchLimit(uint16_t l) { Unit::limit = l; }
void Acq::unwatch() { Unit::wOn = false; Unit::tripAt = -1.; }
bool Acq::watching() { return Unit::wOn; }
bool Acq::running() { return true; }
void Acq::readAs(uint8_t to)
{
    if (to == s_readAsU) return;
    s_readAsU = to; Unit::aim = physU(); Unit::aimUs = Unit::now - 1e6;   /* no gate moves: at once */
    rangeChanged();
}
Acq::Mark Acq::mark() { return {}; }
uint16_t Acq::codeAt(uint32_t) { return 0u; }
uint8_t  Acq::channelAt(uint32_t) { return 0u; }
uint32_t Acq::doneTo() { return 0u; }

int32_t Cal::current(Cal::Rng r, int32_t na, uint32_t) { return r == Cal::High ? na - (int32_t)(Unit::zero[2] * 1e6) : na - (int32_t)(Unit::zero[r] * 1e9); }
bool    Cal::zeroKnown(Cal::Rng) { return true; }
bool    Ovp::outMv(uint32_t &m, uint32_t) { m = (uint32_t)Unit::mv; return true; }
uint32_t Ovp::codeMv(uint16_t) { return 0u; }
bool    RangeTrip::ok() { return true; }
bool    RangeTrip::forcedOrHigh() { return Unit::tripAt < 0.; }
void    RangeTrip::force(bool) {}
bool    SourceEnable::cosOn() { return Unit::on; }
bool    Relay::k1Closed() { return Unit::on; }
static bool s_falling = false;   /* after OFF, the relay still closed */
bool    Relay::holding() { return s_falling; }
bool    Relay::offTail() { return false; }
OutputSeq::St OutputSeq::state() { return Unit::on ? OutputSeq::St::On : OutputSeq::St::Off; }
uint8_t OutCurrent::range() { return 2u; }
uint32_t OutCurrent::ua(uint32_t &s) { s = 0u; return 0u; }
bool    OutCurrent::ma(uint32_t &m, uint32_t) { m = 0u; return true; }
static bool s_moving = false;    /* the set voltage on its way */
bool    Setpoints::moving() { return s_moving; }
bool    Setpoints::rising() { return false; }
bool    Setpoints::slowFall() { return false; }
bool    Setpoints::justCharged() { return false; }
uint16_t Setpoints::vsetCode() { return (uint16_t)Unit::vset; }
uint16_t Setpoints::vsetTargetCode() { return (uint16_t)Unit::vset; }
uint16_t Setpoints::codeForMv(uint32_t, bool) { return 0u; }
bool    Setpoints::parseMilli(const char *, uint32_t &) { return false; }
void    Setpoints::vsetRaw(uint16_t) {}
void    Setpoints::rangeTaken() {}
bool    Spi2::inSlot() { return false; }
bool    Adc51701::up() { return false; }
bool    Adc51701::busy() { return true; }
bool    Adc51701::read(uint8_t, DoneFn, void *) { return false; }
uint32_t Adc51701::uvOf(uint16_t) { return 0u; }
static Settings::Data s_unitSet;
const Settings::Data &Settings::get() { return s_unitSet; }
bool    Settings::setRange(uint8_t, uint8_t) { return false; }
void    Debug::print(const char *s) { fputs(s, stderr); }
void    Debug::printf(const char *, ...) {}
char   *Debug::fixed(char *b, size_t, int32_t, uint8_t) { return b; }
int     Fmt::format(char *, size_t, const char *, ...) { return 0; }
