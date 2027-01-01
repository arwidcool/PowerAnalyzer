// sense_quick_test.cpp - remote sense switched on, the output on with it, a new voltage: how soon the voltage at the device is right, and that the
// output never goes far over what the wires need. The real board/Sense.cpp, LeadFix.h, VoltTrim.h and TapEnd.h on a model: DAC ramp and
// shaping as board/Setpoints, the two slow parts behind it, the regulator with its current limit, 44 uF, two wires, a device (capacitor and
// load), the two 4.1 ms taps of the slow ADC with the 1 % its stream pulls them, and the ADS1115's timing. Steps of 20 us.
// sense_quick_test [cases]. Build: test/host_tests.bat.
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "system/Arduino_h417.h"
#include "board/ProtectLogic.h"
#if __has_include("board/TapEnd.h")
#define HAVE_TAP
#endif
#include "../src/board/Sense.cpp"
#include "board/VoltTrim.h"

enum Kind { kSteady, kOutOn, kOutOnAgain, kVoltUp, kVoltDown, kRamp, kLoadNear, kPulsed, kSwing, kBigCap, kOpen, kReversed, kPulledOff, kLimit, kSupply, kLocal, kKinds };
static const char *const kName[kKinds] = {"sense on, steady", "sense on, first OUTP ON", "OUTP ON again", "voltage up", "voltage down", "sense on in a ramp", "sense on, load moves near it", "pulsed load", "swinging load",
    "big capacitor", "leads open", "leads reversed", "lead pulled off", "current limit", "supply drops", "no remote sense"};
struct Case {
    Kind   kind; double v, v2, r, rm, i, c, esr, when, per, low, tau, pull, drift, offset, fast; int load; uint32_t pass; bool jitter; uint32_t seed;
};
struct Res { double over, under, t2, t10, t05; int moves, turns, falls, top; double end; long trims; uint32_t sum; };

static Case   C;
static double kNoise = 1.0;
static double T;   // ms
static double y, z, xR, vb, vd, vc, I, tap[2];
static bool   k1, cos_; static uint32_t goal; static int32_t trim; static uint16_t want, sent;
static ProtectLogic::VsetShape shape; static ProtectLogic::RampEase ease;
static const double kTrue = (double)CFG_VREF_UV * 1e6 / CFG_CV_GAIN_PPM / 65536.0 * 1e-6, kDt = 0.02;   // V a code; ms
static double loadA; static double iSum, oSum; static int mN1; static double avgMa4, outMs; static double rail;
static uint32_t rng; static double rnd() { rng = rng * 1664525u + 1013904223u; return (rng >> 8) / 16777216.0; }
static double gauss() { return (rnd() + rnd() + rnd() + rnd() - 2.0) * 1.73; }
uint32_t millis() { return (uint32_t)T; }
uint32_t micros() { return (uint32_t)((uint64_t)(T * 1000.0)); }

// ---- the slow ADC: a conversion is the mean of the tap over it; read by the main loop, one pass to ask, one to take
static int aSt; static uint32_t aT; static double aConvEnd, aStart; static uint8_t aCh, aWant, aMask, aMaskLeft; static bool aOn; static Ads1115::ScanFn aFn; static double aSum; static int aCnt; static bool aRdy, aFlight; static uint32_t aRdyUs, aReadUs, aAskUs; static int16_t aCode, aGot, aLast[4];
static int64_t mSum; static uint32_t mN; static uint32_t aStreamT0;
#ifdef HAVE_TAP
static TapEnd aTail;
#endif
namespace Ads1115 {
bool up() { return true; }
bool scan(uint8_t m, ScanFn f, void *) { if (aMaskLeft) return false; aMask = aMaskLeft = m; aFn = f; if (aSt == 2) aSt = 3; return true; }
bool streamStart(uint8_t c) { aOn = true; aWant = c; return true; }
void streamStop() { aOn = false; }
bool streaming() { return aOn && (aSt == 2 || aSt == 1); }
uint32_t streamLost() { return 0u; }
void meanReset(Mean) { mSum = 0; mN = 0u; }
uint32_t meanN(Mean) { return mN; }
int32_t meanOutUv(Mean) { return mN ? (int32_t)(mSum * CFG_ADS_OUT_UV_STEP / (int64_t)mN) : 0; }
uint8_t streamCh() { return aCh; }
uint32_t streamMs() { return aSt == 2 ? millis() - aStreamT0 : 0u; }
int32_t uv(uint8_t c) { return aLast[c] * 625 / 10; }
int32_t rawUv(uint8_t c) { return aLast[c] * 625 / 10; }
#ifdef HAVE_TAP
TapEnd &tail() { return aTail; }
#endif
}
static void adsPass()   // Ads1115::task()
{
    if (aFlight) {
        aFlight = false;
        aLast[aCh] = aGot; mSum += aGot; mN++;
#ifdef HAVE_TAP
        if (aRdyUs - aAskUs > CFG_ADS_READ_US) aTail.add(aGot, aReadUs);
#endif
    }
#ifdef HAVE_TAP
    const uint32_t stop = (aMaskLeft >> aCh & 1u) ? CFG_ADS_STOP_MS : CFG_ADS_STOP_SHORT_MS;
#else
    const uint32_t stop = CFG_ADS_STOP_MS;
#endif
    switch (aSt) {
    case 0: if (aMaskLeft) { aSt = 5; aStart = T; aConvEnd = T + 1.25; } else if (aOn) { if (aCh != aWant) { aCh = aWant; Ads1115::meanReset(Ads1115::Mean::Loop); } aSt = 1; } break;
    case 1: aSt = 2; aStreamT0 = millis(); aStart = T; aConvEnd = T + 1.163; aSum = 0; aCnt = 0; aRdy = false;
#ifdef HAVE_TAP
        aTail.reset(micros());
#endif
        break;
    case 2: if (!aOn || aMaskLeft || aCh != aWant) { aSt = 3; } else if (aRdy) { aRdy = false; aReadUs = aRdyUs; aAskUs = micros(); aGot = aCode; aFlight = true; } break;
    case 3: aT = millis(); aSt = 4; break;
    case 4: if (millis() - aT >= stop) aSt = 0; break;
    case 5: if (T >= aConvEnd) { uint8_t c = 0; while (!(aMaskLeft >> c & 1)) c++; const bool on = C.kind != kOpen && !(C.kind == kPulledOff && T > C.when);
            aLast[c] = (int16_t)floor((c < 2 ? tap[c] * 1e6 : on ? (C.kind == kReversed ? vd * 1e6 : I * C.rm * 1e6) : 1.64e6) / 62.5 + 0.5); aMaskLeft &= (uint8_t)~(1 << c); aStart = T; aConvEnd = T + 1.25; if (!aMaskLeft) { aSt = 0; aFn(true, nullptr); } } break;
    }
}
// ---- the rest of the firmware
uint32_t Setpoints::goalMv() { return goal; }
int32_t Setpoints::vsetTrimNow() { return trim; }
static VoltTrim vt;
static long g_trims; static int g_moves, g_turns, g_dir; static uint32_t g_hash;
void Setpoints::vsetTrim(int32_t c) {
    const int d = c > trim ? 1 : -1; if (abs(c - trim) > 2) { g_turns += g_dir && d != g_dir; g_dir = d; } g_moves++; g_trims++; trim = c; g_hash = (g_hash ^ (uint32_t)c ^ millis() * 31u) * 16777619u; }
uint16_t Setpoints::vsetUserCode() { return (uint16_t)(goal * 1e-3 / kTrue + 0.5); }
int32_t Setpoints::outUv(uint32_t) { return 0; }
static uint16_t to() { return cos_ ? (uint16_t)fmin(65535.0, goal * 1e-3 / kTrue + 0.5 + trim) : 0u; }
uint16_t Setpoints::vsetCode() { return want; }
uint16_t Setpoints::vsetTargetCode() { return to(); }
static uint32_t limMa = 3000u;
uint32_t Setpoints::limitMa() { return limMa; }
bool Setpoints::modeOn() { return false; }
bool SourceEnable::cosOn() { return cos_; }
bool SelfTest::calOn() { return false; }
static uint32_t g_ovp;
uint32_t Ovp::limitMv() { return g_ovp; }
bool Ovp::outMv(uint32_t &mv, uint32_t) { mv = (uint32_t)(outMs * 1000.0 + 0.5); return true; }
bool OutCurrent::avgMa(uint32_t &ma, uint32_t) { ma = (uint32_t)(avgMa4 * 1000.0); return true; }
bool Relay::k1Closed() { return k1; }
void Retain::fitKeep(Retain::Fit, const DriftFit &) {}
void Retain::fitForget(Fit) {}
void Retain::fitBack(Retain::Fit, DriftFit &) {}
void Retain::fitForget(Retain::Fit) {}
bool Cal::tapKnown() { return true; }
int32_t Cal::tapUv(uint8_t, int32_t uv) { return (int32_t)(uv / (1.0 - C.pull) + C.offset); }
namespace ScpiBoard {
int32_t dropUv() { return vt.drop; } bool dropFits() { return vt.fits; } void dropMoved(int32_t uv) { vt.moveDrop(uv); } int32_t outMeanUv() { return vt.on(vt.goal + vt.sum / (int32_t)(vt.n ? vt.n : 1u)) + Sense::leadUv(); } int32_t outSpan() { return vt.n == 0u ? INT32_MAX : vt.hi - vt.lo; } int32_t fixAt(uint32_t) { return 0; } int32_t fixMiss() { return 0; }
bool outMoved() { return Sense::remote() ? vt.moved || vt.n == 0u : vt.hi - vt.lo > CFG_SENSE_SAG_MV * 1000; }
}
static int falls;
namespace Fault { void raise(uint8_t, uint16_t, Sev) { falls++; } }
Fault::Sev faultRuntimeSeverity(uint8_t) { return Fault::Warn; }
namespace Debug { void print(const char *) {} void printf(const char *, ...) {} char *fixed(char *b, size_t, int32_t, uint8_t) { return b; } }

static double rw() { return C.r + C.rm; }
static bool leadOn() { return C.kind != kOpen && !(C.kind == kPulledOff && T > C.when); }
static double nextPass, nextMs; static int dacDiv;
static void wipe()
{
    s_ask = s_remote = s_bad = s_open = s_haveLead = s_scanBusy = s_locked = s_farOut = s_leadMove = false; s_why = 0; s_fit = DriftFit(); s_outUv = 0; s_goalMv = s_means = s_epoch = 0; s_retMv = 0; s_lostBase = 0;
    s_changeMs = s_fallMs = s_dropMs = 0u; s_steps = s_falls = 0; s_need = CFG_VTRIM_N; s_wait = CFG_VTRIM_FIRST_MS; s_firstMs = 0u; s_creepUv = 0; s_offRow = 0u; s_farSum = 0; s_farN = 0u; s_lead = LeadFix{}; s_agree = Agree{}; s_quick = 0u;
#ifdef HAVE_TAP
    s_early = s_earlyOn = false; s_earlyN = 0; s_stillMs = 0; s_sagMs = s_meanMs = 0; aTail.reset(micros()); aTail.end = aTail.miss = 0; s_earlyLo = INT32_MAX; s_earlyHi = INT32_MIN;
#endif
    vt = VoltTrim{}; aSt = 0; aOn = aRdy = aFlight = false; aMaskLeft = 0; aCh = 2; aWant = 0; mSum = 0; mN = 0u; memset(aLast, 0, sizeof aLast);
    y = z = xR = vb = vd = vc = I = tap[0] = tap[1] = 0.0; trim = 0; goal = 0u; k1 = cos_ = false; want = sent = 0; shape = {}; ease = {}; loadA = 0; iSum = oSum = avgMa4 = outMs = 0; mN1 = 0; falls = 0; T = 5000.0; nextPass = T + 0.5; nextMs = T + 1.0; dacDiv = 0; rail = 20.0;
    g_trims = 0; g_moves = g_turns = g_dir = 0; g_hash = 2166136261u; limMa = 3000u; g_ovp = 17000u; rng = C.seed;
}
static void tick()   // 20 us
{
    T += kDt;
    if (++dacDiv == 5) {   // Setpoints' ramp interrupt, 0.1 ms
        dacDiv = 0;
        const uint16_t t = to();
        if (!cos_) { want = 0; shape.reset(0); ease.stop(); sent = 0; }
        else if (t > want) { want = (uint16_t)(want + (uint16_t)fmin(ease.step(418u, (uint32_t)(t - want)), t - want)); sent = shape.update(want, true, 100u); }
        else { ease.stop(); if (t < want) { const int s = want < CFG_FALL_LOW_CODES ? CFG_FALL_LOW_STEP : want - t > (int)CFG_FALL_SLOW_CODES ? 418 : CFG_FALL_SLOW_STEP; want = (uint16_t)(want - t < s ? t : want - s); } sent = shape.update(want, true, 100u); }
    }
    const double tA = 3.3, tB = 5.04;
    y += (sent * kTrue * (1.0 + C.drift * 1e-6) - y) * kDt / tA; z += (y - z) * kDt / tB;
    // regulator 25 mOhm that comes back with 3 ms, limit, 44 uF, wires, device: implicit
    const double rs = 0.025, cb = 44e-6, dt = kDt * 1e-3, lim = limMa * 1e-3, vs = fmin(z + xR, rail), R = fmax(rw(), 1e-3);
    double g = 0, il = 0; const double at = C.kind == kVoltUp || C.kind == kVoltDown ? fmax(C.v, C.v2) : C.v;
    if (C.load == 0) g = loadA / at; else il = vd > 0.3 ? loadA : 0.0;
    const double re = fmax(C.esr, 1e-3), cd = C.c, ge = cd > 0 ? 1.0 / (re + dt / cd) : 0.0;
    auto solve = [&](bool cc, double &nb, double &nd) {
        if (!k1) { const double gb = cb / dt + (cc ? 0 : 1 / rs) + 1e-6; nb = (cb / dt * vb + (cc ? lim : vs / rs)) / gb; const double gd = g + ge + 1e-5; nd = (ge * vc - (vd > 0.05 ? il : 0.0)) / gd; return; }
        const double gw = 1 / R, gb = cb / dt + gw + (cc ? 0 : 1 / rs), ib = cb / dt * vb + (cc ? lim : vs / rs), gd = gw + g + ge, id = ge * vc - il;
        nb = (ib + gw * id / gd) / (gb - gw * gw / gd); nd = (id + gw * nb) / gd;
    };
    double nb, nd; solve(false, nb, nd); double iR = (vs - nb) / rs; const bool cc = iR > lim;
    if (cc) { solve(true, nb, nd); iR = lim; }
    if (iR < 0) iR = 0;
    vc = cd > 0 ? vc + (nd - vc) / (re + dt / cd) * dt / cd : nd; vb = nb > 0 ? nb : 0; vd = nd > 0 ? nd : 0;
    xR = cc ? vb + iR * rs - z : xR + (fmin(z, rail) - vb) * kDt / 3.0; if (xR > 0.3) xR = 0.3; if (xR < -0.3) xR = -0.3;
    I = k1 ? (vb - vd) / R : 0.0;
    avgMa4 += (iR - avgMa4) * kDt / 4.0;
    for (int c = 0; c < 2; c++) {   // SENSE+ at the device's plus; without the lead it follows OUT+ through 10 M
        const double src = c ? vb : !leadOn() ? vb : C.kind == kReversed ? 0.0 : k1 ? vb - I * C.r : vd;
        tap[c] += (src / 8.0 * (1.0 - (aSt == 2 && aCh == c ? C.pull : 0.0)) - tap[c]) * kDt / C.tau;
    }
    if (aSt == 2) {
        aSum += tap[aCh < 2 ? aCh : 0]; aCnt++;
        if (T >= aConvEnd) { aConvEnd += 1.163; aCode = (int16_t)fmin(32767, floor(aSum / aCnt * 1e6 / 62.5 + gauss() * 0.3 + 0.5)); aSum = 0; aCnt = 0; aRdy = true; aRdyUs = micros(); }
    }
    iSum += I; oSum += vb; mN1++;
    if (T >= nextMs) {   // CapModel's step
        nextMs += 1.0; outMs = oSum / mN1 + gauss() * 60e-6 * kNoise;
        Sense::feed((int32_t)((iSum / mN1) * (1.0 + gauss() * 2e-5 * kNoise) * 1e9 / 1024.0 + gauss() * 1.0 * kNoise));
        int32_t slow = 0; uint32_t m = 0u, e = 0u; const bool have = Sense::slowUv(slow, m, e);
        (void)vt.step((int32_t)(outMs * 1e6 * (1.0 + C.fast * 1e-6)) - Sense::leadUv(), (int32_t)(goal * 1000u), have, slow, m, e, Sense::remote());
        iSum = oSum = 0; mN1 = 0;
    }
    if (T >= nextPass) { nextPass = T + (C.jitter ? 0.4 + rnd() * rnd() * 5.6 : C.pass * 0.5); adsPass(); Sense::task(); }
}
static void run(double ms) { for (const double e = T + ms; T < e;) tick(); }

static Case make(uint32_t n, int only)
{
    static const double V[] = {0.6, 1.0, 1.8, 3.0, 3.3, 5.0, 8.0, 12.0, 15.0}, R[] = {0.0, 0.02, 0.05, 0.1, 0.3, 0.8}, L[] = {0.0, 1e-3, 0.02, 0.1, 0.5, 1.0};
    Case c; rng = 77u + n * 2654435761u; for (int k = 0; k < 9; k++) rnd();
    c.kind = only >= 0 ? (Kind)only : (Kind)(n % kKinds); c.v = V[(int)(rnd() * 9)]; c.r = R[(int)(rnd() * 6)]; c.rm = rnd() < 0.5 ? 0.0 : c.r * 0.3; c.i = L[(int)(rnd() * 6)];
    while (c.i * c.r > 0.9 || c.i * c.r > c.v * 0.4) c.i *= 0.5;
    c.load = rnd() < 0.5; c.c = rnd() < 0.5 ? 0.0 : 1e-6 * pow(10.0, rnd() * 3.0); c.esr = rnd() * 0.05; if (c.kind == kBigCap) { c.c = 1e-3 * pow(10.0, rnd() * 1.7); c.r = fmax(c.r, 0.02); }
    c.when = rnd() < 0.4 ? rnd() * 15.0 : rnd() * 140.0; c.per = 2.0 * pow(100.0, rnd()); c.low = rnd() < 0.5 ? 0.1 : 0.2 + rnd() * 0.75;
    c.tau = 4.11 * (1.0 + (rnd() - 0.5) * 0.3); c.pull = 0.008 + rnd() * 0.004; c.drift = (rnd() - 0.5) * 400.0; c.offset = (rnd() - 0.5) * 400.0; c.fast = (rnd() - 0.5) * 400.0; c.pass = 1u; { const double p = rnd(); c.pass = p < 0.6 ? 1u : p < 0.85 ? 2u : 8u; } c.jitter = rnd() < 0.2; c.seed = 99u + n * 40503u;
    const double d = rnd() < 0.5 ? 0.3 : 2.5; c.v2 = c.kind == kVoltDown ? c.v + d : fmax(c.v - d, 0.55); if (c.v2 > 15.2) c.v2 = 15.2;
    return c;
}
static Res one(uint32_t n, int only)
{
    C = make(n, only); wipe(); Res o = {-1e9, 1e9, -1, -1, 0, 0, 0, 0, 0, 0, 0}; C.seed += 1;
    const bool start = C.kind == kOutOn || C.kind == kOutOnAgain; const double w = C.when; C.when = 1e12;
    goal = (uint32_t)((C.kind == kVoltUp || C.kind == kVoltDown || C.kind == kRamp ? C.v2 : C.v) * 1000.0 + 0.5); loadA = C.i;
    if (C.kind == kLimit) limMa = (uint32_t)fmax(C.i * 1000.0 * 0.7, 5.0);
    if (C.kind == kOutOnAgain) { cos_ = k1 = true; Sense::enable(true); run(700.0); cos_ = k1 = false; run(400.0); }
    if (C.kind == kOutOn) { Sense::enable(true); run(50.0); }
    if (C.kind == kVoltUp || C.kind == kVoltDown) { cos_ = k1 = true; Sense::enable(true); run(1800.0); }
    if (!start && C.kind != kVoltUp && C.kind != kVoltDown) { cos_ = k1 = true; run(1400.0 + C.v * 240.0 + 700.0); }
    if (C.kind == kRamp) { goal = (uint32_t)(C.v * 1000.0 + 0.5); run(w * 0.15); }
    double t0 = T, peak = C.i * C.r;
    if (start) { if (w < 30.0) { cos_ = true; run(w); k1 = true; } else { k1 = true; run(5.0); cos_ = true; } t0 = T; }
    else if (C.kind == kVoltUp || C.kind == kVoltDown) goal = (uint32_t)(C.v * 1000.0 + 0.5);
    else if (C.kind != kLocal) Sense::enable(true);
    if (C.kind == kLocal) goal = (uint32_t)(C.v2 * 1000.0 + 0.5);
    C.when = T + w; const bool many = C.kind == kLoadNear || C.kind == kPulsed || C.kind == kSwing || C.kind == kSupply || C.kind == kLimit || C.kind == kPulledOff || C.kind == kOpen || C.kind == kReversed;
    double reach = -1;
    for (const double e = T + 1100.0; T < e;) {
        if (C.kind == kPulsed) loadA = fmod(T, C.per) < C.per * 0.4 ? C.i : C.i * C.low;
        if (C.kind == kSwing) loadA = C.i * (0.5 + 0.5 * sin(T / C.per));
        if (C.kind == kLoadNear && T > C.when) loadA = C.low < 0.5 ? C.i * C.low : fmin(C.i * 1.6, 1.2), peak = fmax(peak, loadA * C.r);
        if (C.kind == kSupply) rail = T > C.when && T < C.when + 40.0 ? C.v * 0.8 : 20.0;
        tick();
        const double need = goal * 1e-3 + (many ? peak : I * C.r), over = ((many ? fmin(vb, z) : vb) - need) * 1e3, dev = ((vb - I * C.r) - goal * 1e-3) * 1e3;
        if (C.kind == kVoltDown && fabs(vb - goal * 1e-3) > 0.06 + peak && reach < 0) continue;
        reach = 1;
        o.over = fmax(o.over, over); o.under = fmin(o.under, dev);
        if (dev < -2.0 || dev > 2.0) o.t2 = T - t0;
        if (dev < 0.0 || dev > 0.5) o.t05 = T - t0;
        if (dev < -10.0 || dev > 10.0) o.t10 = T - t0;
        o.top = abs(trim) > o.top ? abs(trim) : o.top; o.end = dev;
    }
    o.moves = g_moves; o.turns = g_turns; o.falls = falls; o.sum = g_hash;
    return o;
}

static int g_bad;
static void check(bool ok, const char *what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what); g_bad += !ok; }
static int cmp(const void *a, const void *b) { const double d = *(const double *)a - *(const double *)b; return d < 0 ? -1 : d > 0; }

#ifdef HAVE_TAP
/* the end of the tap from 4 to 8 readings, the capacitor and the resistors up to 15 % off: never further off than it says, but for the noise */
static void taps()
{
    rng = 5u; double worst = -1e9; int sure = 0;
    for (int n = 0; n < 200000; n++) {
        TapEnd t; t.reset(0u); const int m = 4 + (int)(rnd() * 5); const double tau = 4110.0 * (0.85 + rnd() * 0.3), e = 2000.0 + rnd() * 22000.0, a = (rnd() - 0.5) * 1600.0; double at = 3000.0 + rnd() * 3000.0;
        const double t0 = at;
        for (int k = 0; k < m; k++) { t.add((int16_t)floor(e + a * exp(-(at - t0) / tau) + gauss() * 0.3 + 0.5), (uint32_t)at); at += 1163.0 * (1 + (int)(rnd() * 2.2)); }
        if (!t.solve()) continue;
        sure++; worst = fmax(worst, fabs(t.end / 16.0 - e) - t.miss / 16.0);
    }
    printf("      end of the tap: %d of 200000 solved, at most %.2f codes (%.2f mV) further off than it says\n", sure, worst, worst * 0.5);
    check(sure > 150000 && worst < 3.5, "the end of the tap is where it says");
}
#else
static void taps() { check(false, "the end of the tap is worked out (board/TapEnd.h)"); }
#endif

int main(int c, char **v)
{
    const uint32_t each = c > 1 ? (uint32_t)atoi(v[1]) : 60u; char b[200];
    taps();
    /* kind, highest over what the wires need, mV */
    static const struct { Kind k; double most; } kMost[] = {{kSteady, 1.5}, {kOutOn, 3.0}, {kOutOnAgain, 6.0}, {kVoltUp, 5.0}, {kRamp, 1.5}, {kLoadNear, 2.0}, {kPulsed, 2.0}, {kSwing, 2.5}, {kBigCap, 3.0}, {kOpen, 2.5}, {kReversed, 3.0}, {kPulledOff, 1.5}, {kLimit, 3.0}, {kSupply, 4.0}};
    for (const auto &q : kMost) {
        double most = -1e9, t[4000]; uint32_t n = 0u, at = 0u; int turns = 0;
        for (uint32_t k = 0u; k < each && k < 4000u; k++) {
            const Res o = one(k * kKinds + q.k, q.k);
            if (o.over > most) { most = o.over; at = k * kKinds + q.k; }
            turns += o.turns;
            if (C.i * C.r >= 0.02 && C.c < 1e-3) t[n++] = o.t2 < 0.0 ? 0.0 : o.t2;
        }
        qsort(t, n, sizeof t[0], cmp);
        const double mid = n ? t[n / 2] : 0.0, far = n ? t[n * 95 / 100] : 0.0;
        printf("      %-27s %u cases, +-2 mV after %.0f ms, 95 of 100 %.0f ms; highest %.2f mV over (case %u), %d turns\n", kName[q.k], each, mid, far, most, at, turns);
        snprintf(b, sizeof b, "%s: at most %.1f mV over what the wires need", kName[q.k], q.most); check(most <= q.most, b);
        if (q.k == kSteady || q.k == kOutOn || q.k == kRamp) { snprintf(b, sizeof b, "%s, 20 mV and more in the wires: right after 65 ms", kName[q.k]); check(mid <= 65.0, b); }
    }
    /* the last tenths: 0 to +0.5 mV, and soon. With the early look alone the next one came 1.2 s later */
    uint32_t all = 0u, soon = 0u, in = 0u;
    for (uint32_t k = 0u; k < 500u; k++) {
        const Res o = one(k * kKinds + kSteady, kSteady);
        if (o.t2 > 0.0 && o.t2 < 1099.0) { all++; soon += o.t05 < 200.0; in += o.t05 < 1099.0; }
    }
    printf("      0 to +0.5 mV: %u cases, %u there after 200 ms, %u after 1.1 s\n", all, soon, in);
    check(soon * 100u >= all * 80u && in * 100u >= all * 90u, "sense on, steady: 0 to +0.5 mV, 8 of 10 within 200 ms and 9 of 10 within 1.1 s");
    /* 15 V with 0.8 V in the wires: past the top of the DAC. The load lets go, and the voltage comes back */
    C = make(5014u, kLoadNear); wipe(); goal = 15000u; C.r = 0.8; C.rm = 0.0; C.i = 0.96; C.c = 0.0; C.load = 0; C.when = 1e12; loadA = C.i; cos_ = k1 = true; run(6000.0); Sense::enable(true); run(1000.0);
    loadA = 0.1; run(600.0); const double left = (vb - I * C.r - 15.0) * 1e3;
    printf("      15 V, 0.96 A then 0.1 A on 0.8 ohm: %.1f mV at the device after 0.6 s\n", left); check(fabs(left) < 2.0, "at the top of the DAC the voltage comes back when the load lets go");
    /* output off, other wires, output on: what the old ones took is forgotten */
    static const double kOld[] = {0.3, 0.8};
    for (const double first : kOld) {
        C = make(5014u, kOutOn); wipe(); goal = 1800u; C.r = first; C.rm = 0.0; C.i = 1.0; C.c = 0.0; C.load = 1; C.when = 1e12; loadA = C.i; cos_ = k1 = true; Sense::enable(true); run(2500.0);
        cos_ = k1 = false; run(400.0); C.r = 0.02; k1 = true; run(5.0); cos_ = true; double most = -1e9; for (const double e = T + 800.0; T < e;) { tick(); most = fmax(most, (vb - I * C.r - 1.8) * 1e3); }
        printf("      1.8 V, 1 A, %.1f ohm, off, 0.02 ohm, on: at most %.1f mV over at the device\n", first, most); check(most < 5.0, "other wires while the output was off: never over");
    }
    /* over 1 V in the wires: a new voltage gives them no more than that either */
    C = make(5014u, kLoadNear); wipe(); goal = 5000u; C.r = 0.8; C.rm = 0.0; C.i = 1.0; C.c = 0.0; C.load = 1; C.when = 1e12; loadA = C.i; cos_ = k1 = true; run(5000.0); Sense::enable(true); run(2500.0); loadA = 1.6; run(1500.0);
    goal = 5010u; int32_t high = 0; for (const double e = T + 500.0; T < e;) { tick(); high = trim > high ? trim : high; }
    printf("      5 V then 5.01 V, 1.28 V in the wires: %.3f V for them at most\n", high * kCodeUv * 1e-6); check(high <= kMaxRemote, "a new voltage with over 1 V in the wires: 1 V for them, as before it");
    /* a new voltage just under the limit, the wires known from before: they get what is left under it, and the output stays on */
    C = make(5014u, kLoadNear); wipe(); goal = 11000u; C.r = 0.8; C.rm = 0.0; C.i = 1.0; C.c = 0.0; C.load = 1; C.when = 1e12; loadA = C.i; cos_ = k1 = true; g_ovp = 12500u; run(5000.0); Sense::enable(true); run(1500.0);
    const double was = (vb - I * C.r - 11.0) * 1e3; goal = 12000u; double up = 0.0; for (const double e = T + 1500.0; T < e;) { tick(); up = fmax(up, vb); }
    printf("      11 V then 12 V, limit 12.5 V, 1 A on 0.8 ohm: %.1f mV at the device at 11 V, output %.3f V at most, %.3f V then\n", was, up, vb); check(fabs(was) < 2.0 && up < 12.5 && vb > 12.35, "a new voltage with known wires stays under the over-voltage limit");
    /* without sense leads the early look stays out of it */
    long moved = 0; for (uint32_t k = 0u; k < 20u; k++) { C = make(k * kKinds + kLocal, kLocal); moved += one(k * kKinds + kLocal, kLocal).falls;
#ifdef HAVE_TAP
        moved += s_early || s_earlyOn;
#endif
    }
    check(moved == 0, "no remote sense: nothing of it runs");
    printf("sense_quick_test: %s\n", g_bad ? "FAIL" : "pass"); return g_bad != 0;
}
