// sensepulse_test.cpp - remote sense and a load that pulses: the output never goes far over what the highest load needs at the wires. The real
// board/Sense.cpp, LeadFix.h and VoltTrim.h on a model of the output, two wires, the load and the two 4.1 ms taps of the slow ADC, 2500 loads
// of 1 mA to 1 A, 2 to 200 ms, wires of 0 to 0.8 ohm. Build: test/host_tests.bat.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "system/Arduino_h417.h"
#include "../src/board/Sense.cpp"
#include "board/VoltTrim.h"
static double T;   // ms
uint32_t millis() { return (uint32_t)T; }
uint32_t micros() { return (uint32_t)(T * 1000.0); }
// ---- case
struct Case { double v, r, i; int kind; double leak, drift; uint32_t pass; };
static Case C;
static double out, tap[2], I, sensePost; static bool k1, cos_; static uint32_t goal; static int32_t trim; static double code, target;
static const double kUv = (double)((int32_t)((uint64_t)CFG_VREF_UV * 1000000u / CFG_CV_GAIN_PPM >> CFG_DAC8551_BITS));
static const double kTrue = (double)CFG_VREF_UV * 1e6 / CFG_CV_GAIN_PPM / 65536.0;
static uint32_t rng = 1u; static double rnd() { rng = rng * 1664525u + 1013904223u; return (rng >> 8) / 16777216.0; }
// ---- ads
static int aSt; static double aT, aNext, aStreamT0; static uint8_t aCh, aWant; static bool aOn, aPend; static uint8_t aMask; static Ads1115::ScanFn aFn; static int64_t mSum; static uint32_t mN; static int aConv; 
static TapEnd aTail;
namespace Ads1115 {
TapEnd &tail() { return aTail; }
bool streaming() { return aOn && aSt == 2; }
bool up() { return true; }
bool scan(uint8_t m, ScanFn f, void *) { if (aPend) return false; aPend = true; aMask = m; aFn = f; return true; }
bool streamStart(uint8_t ch) { aOn = true; aWant = ch; return true; }
void streamStop() { aOn = false; }
uint32_t streamLost() { return 0u; }
void meanReset(Mean) { mSum = 0; mN = 0u; }
uint32_t meanN(Mean) { return mN; }
int32_t meanOutUv(Mean) { return mN ? (int32_t)(mSum * CFG_ADS_OUT_UV_STEP / (int64_t)mN) : 0; }
uint8_t streamCh() { return aCh; }
uint32_t streamMs() { return aSt == 2 ? (uint32_t)(T - aStreamT0) : 0u; }
int32_t uv(uint8_t) { return k1 ? 1000 : 1640000; }
int32_t rawUv(uint8_t ch) { return (int32_t)(tap[ch & 1] / 8.0); }
}
static void ads()
{
    switch (aSt) {
    case 0: if (aPend) { aSt = 3; aT = T + 0.5; aConv = 0; } else if (aOn) { if (aCh != aWant) { aCh = aWant; Ads1115::meanReset(Ads1115::Mean::Loop); } aSt = 1; aT = T + 0.4; } break;
    case 1: if (T >= aT) { aSt = 2; aStreamT0 = T; aNext = T + 1.163; aTail.reset(micros()); } break;
    case 2:
        if (!aOn || aPend || aCh != aWant) { aSt = 4; aT = T + CFG_ADS_STOP_MS; break; }
        if (T >= aNext) { aNext += 1.163; const double c = tap[aCh] / CFG_ADS_OUT_UV_STEP + (rnd() + rnd() + rnd() - 1.5) * 0.6; mSum += (int64_t)floor(c + 0.5); mN++; aTail.add((int16_t)floor(c + 0.5), micros()); }
        break;
    case 4: if (T >= aT) aSt = 0; break;
    case 3: if (T >= aT) { int n = 0; for (int k = 0; k < 4; k++) n += aMask >> k & 1; if (++aConv > n) { aPend = false; aSt = 0; aFn(true, nullptr); } else aT = T + 1.6; } break;
    }
}
// ---- the rest
uint32_t Setpoints::goalMv() { return goal; }
int32_t Setpoints::vsetTrimNow() { return trim; }
void Setpoints::vsetTrim(int32_t c) { trim = c; }
uint16_t Setpoints::vsetUserCode() { return 0u; }
int32_t Setpoints::outUv(uint32_t) { return 0; }
uint16_t Setpoints::vsetCode() { return (uint16_t)code; }
uint16_t Setpoints::vsetTargetCode() { return (uint16_t)target; }
uint32_t Setpoints::limitMa() { return 3000u; }
bool Setpoints::modeOn() { return false; }
bool SourceEnable::cosOn() { return cos_; }
bool SelfTest::calOn() { return false; }
uint32_t Ovp::limitMv() { return 17000u; }
bool Ovp::outMv(uint32_t &mv, uint32_t) { mv = (uint32_t)(out / 1000.0 + 0.5); return true; }
bool OutCurrent::avgMa(uint32_t &ma, uint32_t) { ma = (uint32_t)(I / 1000.0); return true; }
bool Relay::k1Closed() { return k1; }
void Retain::fitKeep(Retain::Fit, const DriftFit &) {}
void Retain::fitForget(Fit) {}
void Retain::fitBack(Retain::Fit, DriftFit &) {}
void Retain::fitForget(Retain::Fit) {}
bool Cal::tapKnown() { return true; }
int32_t Cal::tapUv(uint8_t, int32_t uv) { return (int32_t)(uv / (1.0 - C.leak)); }   // calibrated with the stream's input current in it
static VoltTrim vt;
namespace ScpiBoard {
int32_t dropUv() { return vt.drop; } bool dropFits() { return vt.fits; } void dropMoved(int32_t uv) { vt.moveDrop(uv); } int32_t fixAt(uint32_t) { return 0; } int32_t fixMiss() { return 0; }
int32_t outSpan() { return vt.n == 0u ? INT32_MAX : vt.hi - vt.lo; }
bool outMoved() { return Sense::remote() ? vt.moved || vt.n == 0u : vt.hi - vt.lo > CFG_SENSE_SAG_MV * 1000; }
}
static int falls;
namespace Fault { void raise(uint8_t, uint16_t, Sev) { falls++; } }
Fault::Sev faultRuntimeSeverity(uint8_t) { return Fault::Warn; }
namespace Debug { void print(const char *) {} void printf(const char *, ...) {} char *fixed(char *b, size_t, int32_t, uint8_t) { return b; } }
static void wipe()
{
    s_ask = s_remote = s_bad = s_open = s_haveLead = s_scanBusy = s_locked = s_farOut = s_leadMove = false; s_fit = DriftFit(); s_outUv = 0; s_goalMv = s_means = s_epoch = 0; s_changeMs = s_fallMs = s_dropMs = 0u;
    s_need = CFG_VTRIM_N; s_wait = CFG_VTRIM_FIRST_MS; s_firstMs = 0u; s_creepUv = 0; s_offRow = 0u; s_farSum = 0; s_farN = 0u; s_lead = LeadFix{}; s_agree = Agree{}; s_quick = 0u;
    vt = VoltTrim{}; aSt = 0; aOn = aPend = false; aCh = 9; mSum = 0; mN = 0u; out = tap[0] = tap[1] = I = code = target = 0.0; trim = 0; goal = 0u; k1 = cos_ = false; falls = 0; T = 5000.0;
}
static double load = 0.0;
static double per, low; static void tick()   // 1 ms
{
    load = fmod(T, per) < per * 0.4 ? C.i : C.i * low;
    for (int k = 0; k < 10; k++) {
        T += 0.1;
        target = cos_ ? floor(goal * 1000.0 / kTrue + 0.5) + trim : 0.0;
        const double step = 418.0 * 1.0;
        code = fabs(target - code) <= 40.0 ? target : code + (target > code ? step : -step) * (fabs(target - code) < step ? fabs(target - code) / step : 1.0);
        const double want = code * kTrue * (1.0 + C.drift * 1e-6);
        out += (want - out) * (1.0 - exp(-0.1 / 0.15));
        const double li = !k1 ? 0.0 : C.kind == 0 ? (out > 300000.0 ? load : 0.0) : load > 0.0 ? out / (C.v * 1e6 / load + C.r) : 0.0;   // constant current, or a resistor that draws it at the set voltage
        I = li;
        sensePost = k1 ? out - I * C.r : 0.0;
        for (int c = 0; c < 2; c++) {
            const double src = (c ? out : sensePost) * (1.0 - (aSt == 2 && aCh == c ? C.leak : 0.0));
            tap[c] += (src - tap[c]) * (1.0 - exp(-0.1 / 4.1));
        }
        ads();
    }
    Sense::feed((int32_t)(I * 1000.0 / 1024.0));
    int32_t slow = 0; uint32_t m = 0u, e = 0u; const bool have = Sense::slowUv(slow, m, e);
    (void)vt.step((int32_t)out - Sense::leadUv(), (int32_t)(goal * 1000u), have, slow, m, e, Sense::remote());
    if ((uint32_t)T % C.pass == 0u) Sense::task();
}
int main()
{
    static const double V[] = {1.0, 3.3, 5.0, 12.0, 15.0}, R[] = {0.0, 0.02, 0.1, 0.3, 0.8}, L[] = {1e3, 2e4, 2e5, 1e6};
    double worst = -1e9; int far = 0, never = 0; const int kN = 5000;
    for (int n = 0; n < kN; n++) {
        rng = 7u + (uint32_t)n * 2654435761u; for (int k = 0; k < 9; k++) rnd();
        C.v = V[(int)(rnd() * 5)]; C.r = R[(int)(rnd() * 5)]; C.i = L[(int)(rnd() * 4)]; C.kind = rnd() < 0.5;
        C.leak = n % 2 ? 0.01 : 0.0; C.drift = (rnd() - 0.5) * 400.0; C.pass = rnd() < 0.5 ? 1u : 4u;   // the stream loads its tap by 1 % (run 26.74)
        per = 2.0 * pow(100.0, rnd()); low = n % 2 ? 0.1 : 0.2 + rnd() * 0.75; wipe(); load = C.i; goal = (uint32_t)(C.v * 1000.0); cos_ = k1 = true;
        for (int k = 0; k < 3000; k++) tick();
        Sense::enable(true);
        double hi = -1e9, top = -1e9;
        for (int k = 0; k < 1500; k++) {
            tick();
            if (!Sense::remote()) continue;
            const double e = out - goal * 1000.0 - C.i * C.r;
            hi = e > hi ? e : hi;
            if (k > 700) top = sensePost - goal * 1000.0 > top ? sensePost - goal * 1000.0 : top;
        }
        if (hi > 20000.0) printf("  %.1f V, %.2f ohm, %.0f mA for %.1f of %.1f ms, else %.0f %%: %.1f mV over\n", C.v, C.r, C.i / 1000.0, per * 0.4, per, low * 100.0, hi / 1000.0);
        worst = hi > worst ? hi : worst; far += hi > 20000.0; never += top < -2000.0;
    }
    const bool ok = worst < 100000.0 && far <= kN / 500 && falls == 0;
    printf("  highest %.1f mV over the need, %d of %d over 20 mV\n%s\n", worst / 1000.0, far, kN, ok ? "SENSE PULSE TEST PASS" : "SENSE PULSE TEST FAIL");
    return ok ? 0 : 1;
}
