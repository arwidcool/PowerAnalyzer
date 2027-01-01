/* window_test: the front panel's 100 ms readings (CapModel::takeWindow) with the real CapModel.cpp on made-up samples.
 * One reading per 100 ms and no gap, the plain mean of its samples, cleaned as MEAS is; lowest and highest; a setpoint
 * move over the whole time gives no current; a range change inside; over 2.147 A; power with V and I moving together.
 * The 1 ms steps for the graph (SharedUi::ms): one a ms, the same lowest and highest as the reading they are in. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#define __attribute__(x)
#include "../src/board/CapModel.cpp"
ChargePump::Range ChargePump::asked() { return Range::Auto; }
namespace OutputSeq { bool lifting(bool) { return false; } bool behindRelay() { return false; } }

static uint32_t s_t = 0xFFFFFFFFu - 700000u;   /* the clock wraps during the test */
uint32_t micros() { return s_t; }
uint32_t millis() { return s_t / 1000u; }
static bool     s_moving, s_on = true, s_k1 = true, s_cal = true;
static int16_t  s_nf[32];
static Acq::Sum s_in[4];
static double s_dip, s_top;   /* one sample of the ms this far under and over its mean, nA in the range read */
static double s_dipV, s_topV;   /* uV at the pin */
static const double kPer[4] = {4.0, 0.04, 0.4e-3, 1.0};   /* uV at the pin per nA */
static uint16_t endCode(const Acq::Sum &s, double uv) { return (uint16_t)llround((double)s.sum / s.n + uv / CFG_VREF_UV * 65536.0); }
void Acq::takeStep(Sum (&s)[4], Ends (&e)[4])
{
    for (int k = 0; k < 4; k++) {
        s[k] = s_in[k]; s_in[k] = {}; e[k] = {0xFFFFu, 0u};
        if (s[k].n != 0u) e[k] = {endCode(s[k], -(k == 3 ? s_dipV : s_dip * kPer[k])), endCode(s[k], k == 3 ? s_topV : s_top * kPer[k])};
    }
}
uint32_t Acq::doneTo() { return 0u; }
int32_t Cal::ldoUv(int32_t uv) { return uv; }
void ScpiBoard::learnUv(uint32_t) {}
int32_t ScpiBoard::addUv(uint32_t) { return 0; }
int32_t Cal::streamBaseNa(uint32_t) { return 0; }
int32_t Cal::streamTurn(uint8_t, uint32_t) { return 0; }
int32_t Cal::currentUv(Rng, int32_t raw, uint32_t) { return raw; }
const int16_t *Cal::capNf() { return s_cal ? s_nf : nullptr; }
void Cal::zlJumpSee(int32_t, uint32_t, bool) {}
void Cal::zeroLearn(uint8_t, int32_t, uint32_t) {}
namespace CurCal { void see(uint8_t, int32_t) {} }
namespace CalGuide { bool g_see = false; void see(int32_t, int32_t) {} void seeUv(int32_t) {} }
namespace ZeroAll { void see(uint8_t, int32_t) {} }
namespace ZeroSweep { void see(int32_t, uint32_t) {} void seeWide(uint8_t, int32_t, uint32_t) {} bool running() { return false; } bool away() { return false; } }
void Cal::zeroAdd(uint8_t, int32_t) {}
static int32_t s_ref;
int32_t Cal::refNa() { return s_ref; }
void Cal::refSet(int32_t na) { s_ref = na; }
static int32_t s_own[3];
void Cal::refClear() { s_ref = 0; s_own[0] = s_own[1] = s_own[2] = 0; }
void Cal::ownSet(uint8_t r, int32_t na) { s_own[r] += na; }
int32_t Cal::ownNa(uint8_t r) { return s_own[r]; }
void Cal::zeroStep(int32_t, bool, uint32_t, bool) {}
static Settings::Data s_set;
const Settings::Data &Settings::get() { return s_set; }
bool Setpoints::moving() { return s_moving; }
static bool s_cc;
bool Setpoints::ccHolds() { return s_cc; }
bool SourceEnable::cosOn() { return s_on; }
bool Relay::k1Closed() { return s_k1; }
bool Relay::holding() { return false; }
static bool s_remote; static int32_t s_disMv;
int32_t Relay::dischargeMv() { return s_disMv; }
bool Sense::on() { return s_remote; }
void Sense::feed(int32_t) {}
bool Ovp::outMv(uint32_t &, uint32_t) { return false; }
void Retain::creepKeep(const CreepLogic::Model &) {}
void Retain::creepBack(CreepLogic::Model &) {}
void Debug::printf(const char *, ...) {}

static int fails;
#define CK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static Acq::Sum codes(double uvPin, uint32_t n) { return {n, (uint32_t)llround(uvPin / CFG_VREF_UV * 65536.0 * n)}; }
static double pinOf(int r, double na) { return CFG_INA_REF_UV + na * (r == 0 ? 4.0 : r == 1 ? 0.04 : 0.4e-3); }   /* uV per nA */
static void add(int r, double na, uint32_t n) { const Acq::Sum a = codes(pinOf(r, na), n); s_in[r].n += a.n; s_in[r].sum += a.sum; }

static double s_v = 5e6;
static CapModel::Window s_w;
static int    s_got;
static double s_iSum, s_pSum;   /* what really flowed in the window being summed */
static double s_i1, s_p1;       /* in the one that has just closed */
static int    s_n;              /* its steps so far */

/* the steps of the window being summed, and of the one that has just closed */
static SharedUi s_ui;
struct Steps { int n, t, amps; int64_t lo, hi; uint32_t vLo, vHi; };
static const Steps kEmpty = {0, 0, 0, INT64_MAX, INT64_MIN, 0xFFFFFFFFu, 0u};
static Steps    s_r = kEmpty, s_r1 = kEmpty;
static uint32_t s_stepRd;
static bool     s_big;
static void ring()
{
    CK(s_ui.msWr - s_stepRd == 1u, "%u steps in a ms, %u in", s_ui.msWr - s_stepRd, s_ui.msWr);
    const UiShare::Ms m = s_ui.ms[s_stepRd++ % UiShare::kMsRing];
    const uint32_t    v = (m.v & UiShare::kMsV) * 4u;
    s_r.n++; s_r.t += (int)(m.v >> UiShare::kMsShift);
    s_r.vLo = v < s_r.vLo ? v : s_r.vLo; s_r.vHi = v > s_r.vHi ? v : s_r.vHi;
    if (!(m.v & UiShare::kMsNone)) {
        const int64_t i = m.v & UiShare::kMsBig ? (int64_t)m.i * 1024 : m.i;
        s_big |= (m.v & UiShare::kMsBig) != 0u;
        s_r.amps++; s_r.lo = i < s_r.lo ? i : s_r.lo; s_r.hi = i > s_r.hi ? i : s_r.hi;
    }
    if (s_r.n == 100) { s_r1 = s_r; s_r = kEmpty; }
}
static int s_rings;
static void ringSee()
{
    if (s_n != 4 || s_r.n != 4) return;   /* not in step with the windows */
    s_rings++;
    CK(s_r1.t == 100 && (s_w.none ? s_r1.amps < (int)(CapRead::kMinUs / 1000u) + 4 : s_r1.amps >= 5), "steps: %d ms, %d with a current, none %d", s_r1.t, s_r1.amps, s_w.none);
    CK(s_w.uvLo - s_r1.vLo < 4u && s_w.uvHi - s_r1.vHi < 4u, "steps: %u to %u uV, reading %u to %u", s_r1.vLo, s_r1.vHi, s_w.uvLo, s_w.uvHi);
    CK(s_w.none || (llabs(s_w.naLo - s_r1.lo) < 1024 && llabs(s_w.naHi - s_r1.hi) < 1024 && (s_r1.hi > INT32_MAX || s_w.naHi == s_r1.hi)), "steps: %lld to %lld nA, reading %lld to %lld",
       (long long)s_r1.lo, (long long)s_r1.hi, (long long)s_w.naLo, (long long)s_w.naHi);
}

/* 1 ms: OUT+ goes to v, the DUT takes na, the capacitor what its move needs */
static void ms(double v, double na, int r, int r2 = -1, double na2 = 0)
{
    const double cap = (v - s_v) * 44.0;   /* 44 uF, uV per ms: nA */
    s_v = v;
    s_t += 1000u;
    s_in[3] = codes(v * CFG_DIV_LDO_VOLT_PPM / 1e6, 400u);
    if (r2 < 0) { add(r, na + cap, 400u); } else { add(r, na + cap, 200u); add(r2, na2 + cap, 200u); na = (na + na2) / 2; }
    CapModel::task();
    s_iSum += na / 100.0; s_pSum += na * v / 1e6 / 100.0;
    if (++s_n == 100) { s_i1 = s_iSum; s_p1 = s_pSum; s_iSum = s_pSum = 0; s_n = 0; }
    if (s_ui.msWr != 0u) ring();   /* the first ms starts the clock */
    if (CapModel::takeWindow(s_w)) { s_got++; ringSee(); CK(s_n == (s_k1 && s_cal ? 4 : 0), "taken %d ms after its end", s_n); }
}
static void rest(double na, int r, int n = 300) { for (int k = 0; k < n; k++) ms(s_v, na, r); }
static void see(const char *what, double tolI, double tolP)
{
    CK(!s_w.none && fabs(s_w.na - s_i1) <= tolI && fabs(s_w.nw - s_p1) <= tolP, "%s: %.1f nA for %.1f, %.1f nW for %.1f, none %d",
       what, (double)s_w.na, s_i1, (double)s_w.nw, s_p1, s_w.none);
    CK(s_w.none || (s_w.naLo <= s_w.na && s_w.na <= s_w.naHi && s_w.nwLo <= s_w.nw && s_w.nw <= s_w.nwHi), "%s: order", what);
}

int main()
{
    CapModel::stepsTo(&s_ui);
    s_nf[CapLogic::kN] = 4400;   /* 10 nF: the plain capacitor, no branches */
    ms(5e6, 2000, 0);   /* the clock starts here */
    s_n = 0; s_iSum = s_pSum = 0;
    for (int k = 0; k < 104; k++) ms(5e6, 2000, 0);   /* the first one has no mark at its start */
    CK(s_got == 0, "a window without a start mark was given");
    /* 1. still: one per 100 ms, exact, lowest and highest the same */
    rest(2000, 0, 1000);
    CK(s_got == 10, "%d windows in 1 s", s_got);
    see("still", 3, 30);
    CK(s_w.us == 100000u && abs((int)s_w.uv - 5000000) < 100 && s_w.naHi - s_w.naLo < 60, "still: %u us, %u uV, spread %lld", s_w.us, s_w.uv,
       (long long)(s_w.naHi - s_w.naLo));
    rest(-300, 0); see("under 0", 3, 30);
    /* 1b. the Zero button with the output on: the reference holds in every range, over 1 mA too, and goes without a trace */
    const auto shows = [](const char *what, double na, double tol) {
        CK(!s_w.none && fabs(s_w.na - na) <= tol && fabs(CapModel::cleanNow((int32_t)s_i1) - na) <= tol, "%s: %lld nA for %.0f", what, (long long)s_w.na, na);
    };
    rest(2000, 0, 1300); CK(CapModel::userZero(), "2 uA refused"); rest(2000, 0); shows("zero at 2 uA", 0, 3);
    rest(10e6, 1); shows("then 10 mA", 10e6 - 2000, 3000);
    CapModel::userZeroOff(); rest(10e6, 1); shows("undone", 10e6, 3000);
    CK(CapModel::userZero(), "10 mA refused"); rest(10e6, 1); shows("zero at 10 mA", 0, 3000);
    rest(100000, 0); shows("then 100 uA, LOW", 100000 - 10e6, 3000);
    CapModel::userZeroOff(); rest(0.5e9, 2, 1300); CK(CapModel::userZero(), "0.5 A refused"); rest(0.5e9, 2); shows("zero at 0.5 A", 0, 1e6);
    rest(3.0e9, 2); CK(llabs(s_w.na - 2500000000ll) < 3000000, "3 A less 0.5 A: %lld", (long long)s_w.na);
    CapModel::userZeroOff(); CK(!CapModel::userZero() && Cal::refNa() == 0, "3 A taken as a reference");
    rest(0.2e9, 2, 1000); rest(0.3e9, 2, 260); CK(CapModel::userZero() && abs(Cal::refNa() - 300000000) < 1000000, "the load changed 0.26 s before: %d", Cal::refNa());
    CapModel::userZeroOff(); rest(2000, 0, 1300);
    /* 1c. a small zero in HIGH or MID is that range's own error: no reference for the others, and undone without a trace */
    rest(89000, 2, 1300); CK(CapModel::userZero() && Cal::refNa() == 0 && abs(Cal::ownNa(2) - 89000) < 1100 /* HIGH counts in uA */ && Cal::ownNa(0) == 0, "89 uA in HIGH: own %d, for all %d", Cal::ownNa(2), Cal::refNa());
    CapModel::userZeroOff(); CK(Cal::ownNa(2) == 0, "HIGH's own zero stays"); rest(1500, 1, 1300);
    CK(CapModel::userZero() && Cal::refNa() == 0 && abs(Cal::ownNa(1) - 1500) < 50, "1.5 uA in MID: own %d, for all %d", Cal::ownNa(1), Cal::refNa());
    CapModel::userZeroOff(); rest(2000, 0, 1300);
    /* 2. a load step: whole, in its own reading */
    while (s_n != 0) ms(s_v, 0, 0);
    for (int k = 0; k < 104; k++) ms(s_v, k < 37 ? 0 : k < 100 ? 100000 : 0, 0);
    see("load step", 60, 600);
    CK(llabs(s_w.naLo) < 60 && llabs(s_w.naHi - 100000) < 60, "load step: %lld to %lld", (long long)s_w.naLo, (long long)s_w.naHi);
    /* 3. a range change inside, one step with both ranges */
    while (s_n != 0) ms(s_v, 0, 0);
    for (int k = 0; k < 104; k++) { if (k == 50) ms(s_v, 100000, 0, 1, 10e6); else ms(s_v, k < 50 ? 100000 : 10e6, k < 50 ? 0 : 1); }
    see("range change", 3000, 20000);
    CK(llabs(s_w.naLo - 100000) < 100 && llabs(s_w.naHi - 10000000) < 3000, "range change: %lld to %lld", (long long)s_w.naLo, (long long)s_w.naHi);
    /* 4. over what 32 bits hold, and across the line */
    rest(3.0e9, 2); see("3 A", 3e6, 15e6);
    CK(s_w.naHi > 2990000000ll && s_w.nw > 14900000000ll, "3 A held at %lld", (long long)s_w.naHi);
    while (s_n != 0) ms(s_v, 3.0e9, 2);
    for (int k = 0; k < 104; k++) ms(s_v, k < 50 ? 1.0e9 : 3.0e9, 2);
    see("1 A and 3 A", 3e6, 15e6);
    /* 5. V falls while I rises: the power is the mean of the products, not the product of the means */
    while (s_n != 0) ms(s_v, 0, 2);
    for (int k = 0; k < 204; k++) ms(k / 10 % 2 ? 4.5e6 : 5e6, k / 10 % 2 ? 1.0e9 : 0, 2);
    see("V and I together", 4e6, 12e6);
    CK(fabs(s_p1 - s_i1 * 4.75) > 1e8, "the case is too weak");
    /* 6. the setpoint moves: no current while it takes the whole window, readings again after it */
    s_v = 0.5e6; rest(0, 0, 1300);
    while (s_n != 4) ms(s_v, 2000, 1);   /* the window before the move is taken */
    s_moving = true; const int before = s_got; int none = 0, seen = 0;
    for (int k = 0; k < 200; k++) { const int g = s_got; ms(0.5e6 + (k + 1) * 0.07e6, 2000, 1); if (s_got != g) { seen++; none += s_w.none; } }
    CK(s_got == before + 2 && seen == 2 && none == 2, "a move over the whole window: %d given, %d of them none", seen, none);
    CK(s_w.uvHi > s_w.uvLo + 6000000u, "the voltage is still there: %u to %u", s_w.uvLo, s_w.uvHi);
    s_moving = false; rest(2000, 1, 1400);
    CK(!s_w.none, "no reading after the move");
    /* 6b. CC at 2 A, the load moves OUT+ by 130 mV while the held setpoint still counts as moving: every reading has its current */
    for (int cc = 0; cc <= 1; cc++) {
        s_cc = cc != 0; s_moving = true; const double v0 = s_v; rest(2.0e9, 2, 1300); while (s_n != 4) ms(v0, 2.0e9, 2);
        int no = 0, lost = 0; double worst = 0;
        for (int k = 0; k < 1000; k++) {
            const int g = s_got; ms(v0 + 65000 * sin(k * .55), 2.0e9, 2);
            lost += CapModel::cleanNow(2000000000) == CapModel::kNone;
            if (s_got != g && k > 110) { no += s_w.none; if (!s_w.none) worst = fmax(worst, fabs(s_w.na - 2.0e9)); }
        }
        printf("  CC %d, OUT+ moved by the load: %d of 1000 steps and %d readings without a current, worst error %.3f mA\n", cc, lost, no, worst / 1e6);
        CK(cc ? lost == 0 && no == 0 && worst < 1e6 : lost > 300, "CC %d: %d steps, %d readings without a current, error %.3f mA", cc, lost, no, worst / 1e6);
        ms(v0, 2.0e9, 2);   /* back where it was, as a move */
    }
    s_cc = s_moving = false; rest(2000, 1, 1400);
    /* 7. the same number as MEAS over the same time */
    rest(0, 0, 1000); while (s_n != 0) ms(s_v, 5000, 0);
    CapModel::Mark a, b; Acq::Sum t[4] = {}; CapModel::mark(a);
    for (int k = 0; k < 104; k++) {
        const double i = 5000 + rand() % 2000, v = s_v + rand() % 90 - 45;
        const Acq::Sum v3 = codes(v * CFG_DIV_LDO_VOLT_PPM / 1e6, 400u), i0 = codes(pinOf(0, i + (v - s_v) * 44.0), 400u);
        ms(v, i, 0);
        if (k < 100) { t[3].n += v3.n; t[3].sum += v3.sum; t[0].n += i0.n; t[0].sum += i0.sum; }
        if (k == 99) CapModel::mark(b);
        CapModel::ready(a); if (k > 99) CapModel::ready(b);
    }
    bool fl; const int32_t meas = CapModel::clean(a, b, CapModel::currentNa(t, CapModel::outUv(t[3]), fl));
    CK(s_w.na == meas, "window %lld, MEAS %d", (long long)s_w.na, meas);
    /* 7b. the hide setting: off shows every reading after a move, on leaves its time out and nothing more, the stream too */
    for (int hide = 0; hide <= 50; hide += 50) {
        s_set.hide = (uint8_t)hide; rest(2000, 1, 1300); while (s_n != 4) ms(s_v, 2000, 1);
        s_moving = true; for (int k = 0; k < 96; k++) ms(s_v + 5000, 2000, 1);
        s_moving = false; int no = 0, yes = 0, noStep = 0;
        for (int k = 0; k < 904; k++) { const int g = s_got; ms(s_v, 2000, 1); noStep += CapModel::cleanNow(0) == CapModel::kNone; if (s_got != g && k > 10) { no += s_w.none; yes += !s_w.none; } }
        CK(no == hide / 10 && yes == 9 - hide / 10, "hide %d0 ms: %d readings left out, %d given", hide, no, yes);
        CK(noStep >= hide * 10 - 2 && noStep <= hide * 10 + 6, "hide %d0 ms: %d steps left out", hide, noStep);
    }
    s_set.hide = 0;
    /* 8. relay open: 0. No calibration: still a mean */
    /* 7c. the single readings of a step: with the calibration, the capacitor and the zero of its mean */
    {
        const auto key = [](uint16_t k) { const int e = k >> 10 & 31; const double m = e == 0 ? k & 1023 : ldexp(1024 + (k & 1023), e - 1); return k >> 15 ? -m : m; };
        const auto last = [] { return s_ui.ms[(s_ui.msWr - 1u) % UiShare::kMsRing]; };
        static const double kX[] = {0.0, 1.0, 1023.0, 1024.0, 2047.0, 2048.0, 4095.0, 4096.0, 123456.0, 3.3e9, 4.6e9}; for (const double x : kX) for (int s = 1; s >= -1; s -= 2)
            CK(fabs(key(UiShare::msKey((int64_t)(s * x))) - s * x) <= x / 2048 + .5, "key of %.0f: %.0f", s * x, key(UiShare::msKey((int64_t)(s * x))));
        rest(5000, 0, 1300); s_dip = 2200; s_top = 100000; ms(s_v, 5000, 0);
        UiShare::Ms m = last(); CK(abs(m.i - 5000) < 1000 && fabs(key(m.iLo) - m.i + 2200) < 50 && fabs(key(m.iHi) - m.i - 100000) < 150, "LOW: %d, %.0f to %.0f", m.i, key(m.iLo), key(m.iHi));
        s_dip = s_top = 0; rest(5000, 0, 1300); CapModel::userZero(); s_top = 50000; ms(s_v, 5000, 0);
        m = last(); CK(abs(m.i) < 200 && fabs(key(m.iHi) - m.i - 50000) < 100, "zeroed: %d, highest %.0f", m.i, key(m.iHi)); CapModel::userZeroOff();
        s_top = 0; rest(2.0e6, 1, 1300); s_top = 0.7e9; ms(s_v, 2.0e6, 1, 2, 10e6); m = last();
        CK(m.i < 7000000 && key(m.iHi) > 0.7e9 && fabs(key(m.iHi) - 710e6) < 1e6 && fabs(key(m.iLo) - 2.0e6) < 5000, "MID and HIGH in one ms: %d, %.0f to %.0f", m.i, key(m.iLo), key(m.iHi));
        s_top = 0; rest(2000, 0, 1300); s_dipV = 1000; s_topV = 2000; ms(s_v, 2000, 0); m = last();
        const double v = (m.v & UiShare::kMsV) * 4.0, k = 1e6 / CFG_DIV_LDO_VOLT_PPM;
        CK(fabs(v - m.vLo * 256.0 - 1000 * k) < 700 && fabs(m.vHi * 256.0 - v - 2000 * k) < 700, "OUT+ %.0f: %.0f to %.0f", v, m.vLo * 256.0, m.vHi * 256.0);
        s_dipV = s_topV = 0;
    }
    s_k1 = false; s_top = 5000; rest(700, 0); CK(!s_w.none && s_w.na == 0, "relay open: %lld", (long long)s_w.na);
    {   /* the graph then: nothing at the posts, in a discharge what the sense leads read there */
        UiShare::Ms m = s_ui.ms[(s_ui.msWr - 1u) % UiShare::kMsRing]; const auto still = [&](uint32_t uv) { return (m.v & UiShare::kMsV) * 4u == uv && m.i == 0 && m.iLo == 0 && m.iHi == 0 && m.vLo == m.vHi && m.vLo == UiShare::msVolt(uv); };
        CK(still(0u), "relay open, the graph: %u uV, %d nA", (m.v & UiShare::kMsV) * 4u, m.i);
        s_remote = true; s_disMv = 2500; rest(1, 0, 1); m = s_ui.ms[(s_ui.msWr - 1u) % UiShare::kMsRing]; CK(still(2500000u), "a discharge: %u uV", (m.v & UiShare::kMsV) * 4u);
        s_remote = false; rest(1, 0, 1); m = s_ui.ms[(s_ui.msWr - 1u) % UiShare::kMsRing]; CK(still(0u), "a discharge without the leads"); s_top = 0;
    }
    s_k1 = true; s_cal = false; rest(700, 0); see("no calibration", 3, 40);
    CK(s_rings > 40 && s_big, "steps: compared with %d readings, over 2.147 A %d", s_rings, s_big);
    printf("window_test: steps against %d readings\n", s_rings);
    printf("window_test: %s\n", fails ? "FAIL" : "PASS");
    return fails != 0;
}
