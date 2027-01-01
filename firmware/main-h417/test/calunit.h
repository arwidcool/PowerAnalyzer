/*
 * calunit.h - a unit with known errors round the real board/Cal.cpp, CalGuide.cpp, CurCal.cpp and OutputSeq.cpp, the wires on its posts
 * and a meter. Included once. 1 ms a step. What a converter reads is made from the true volts and amps here; what the unit says comes
 * from the real code.
 */
#pragma once
#include <initializer_list>
#include <math.h>
#include <random>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <map>
#include <vector>

#include "../src/board/Cal.cpp"
#include "../src/board/CalGuide.h"
#include "../src/board/CurCal.h"
#include "../src/board/Protect.h"
#include "../src/board/LimitMode.h"
#include "../src/board/SourceMode.h"
#include "../src/board/ZeroAll.h"
#include "../src/board/ChargePump.h"
#include "../src/board/OutCurrent.h"

static uint32_t g_ms = 1000u;
uint32_t millis() { return g_ms; }
uint32_t micros() { return g_ms * 1000u; }
int      digitalRead(uint32_t) { return 0; }

static std::mt19937 g_rand(7);
static double noise(double s) { return std::normal_distribution<double>(0.0, 1.0)(g_rand) * s; }

/* ---- the errors */
struct Err {
    double gain = 0.0, off = 0.0, bend = 0.0, phase = 0.0;   /* V: off and bend */
    double at(double v) const { return v * gain + off + bend * sin(v * 0.55 + phase) + bend * 0.5 * (v > 12.0 ? (v - 12.0) * (v - 12.0) / 4.0 : 0.0); }
};
struct Unit {
    Err    dac, slow, fast;
    double sense = 0.0;                       /* V: the divider of SENSE+ against the one of OUT+, in proportion */
    double cur[3] = {0.0, 0.0, 0.0};          /* gain of each range */
    double curOff[3] = {0.0, 0.0, 0.0};       /* A */
    double own[3] = {1.0, 1.0, 0.0};          /* the board's own draw in each range, times draw() */
    double iset = 0.0, isetOff = 0.0;
} g_u;
static double draw(double v) { return v < 3.285 ? 12e-6 * v : 66e-6 + 1e-6 * v; }   /* A, as LOW sees it: with the jump */

/* ---- the wires */
struct Wires {
    double rLoad = 0.0;     /* 0: nothing on the post */
    double cc = -1.0;       /* an electronic load: A */
    double burden = 0.0;    /* of the meter's A path */
    double rIn = 1e7;       /* of its V sockets, 0 = not connected */
    bool   shorted = false;
    double extra = 0.0;     /* something else on the posts, Ohm */
    bool   fuse = true, dialOpens = false;
    bool   vOnly = false, onAmps = false;   /* the V socket draws only with the dial on V; where the dial is */
} g_w;

/* ---- board */
static bool     g_on, g_relay, g_tie, g_trip, g_discharge;
static uint16_t g_code;
static int32_t  g_trimC;
static uint32_t g_goal, g_codeMs, g_ovp = CFG_OVP_DEFAULT_MV, g_over = CFG_ISET_MAX_MA, g_isetMs;
static double   g_lim = 0.0, g_v, g_i, g_iLoad, g_top;   /* true: volts at the posts, amps out of them, amps of the load; the most volts there ever were */
static bool     g_nudged;
constexpr double kCode = 250e-6;
static uint32_t g_uaNow;
static ChargePump::Range g_range = ChargePump::Range::Auto;

static void g_set(uint16_t c) { g_code = c; g_codeMs = g_ms; g_trimC = 0; g_nudged = false; }
uint16_t Setpoints::codeForMv(uint32_t mv, bool cal) { return (uint16_t)((cal ? Cal::vsetReqUv((int32_t)mv * 1000) : (int32_t)mv * 1000) / 250); }
uint16_t Setpoints::codeUpUv(uint32_t uv) { return (uint16_t)CalMath::codeUp([](uint32_t c) { return Setpoints::outUv(c); }, (int32_t)uv + (uv ? CFG_VSET_UP_UV : 0), (uint32_t)Cal::vsetReqUv((int32_t)uv) / 250u, 250, 64000u); }
int32_t  Setpoints::outUv(uint32_t code) { return code == 0u ? 0 : Cal::outUvOf(code, (int32_t)code * 250); }
void     Setpoints::vsetRaw(uint16_t code) { g_set(code); g_goal = 0u; }
void     Setpoints::vsetMv(uint32_t mv) { g_set(codeUpUv(mv * 1000u)); g_goal = mv; }
void     Setpoints::vsetJump(uint32_t mv) { vsetMv(mv); }
void     Setpoints::vsetNow0() { vsetRaw(0u); }
uint16_t Setpoints::vsetUserCode() { return g_code; }
uint16_t Setpoints::vsetCode() { return (uint16_t)(g_code + g_trimC); }
uint16_t Setpoints::vsetTargetCode() { return vsetCode(); }
bool     Setpoints::vsetAtZero() { return g_code == 0u; }
uint32_t Setpoints::goalMv() { return g_goal; }
void     Setpoints::isetStart(bool) {}
void     Setpoints::isetSetUa(uint32_t ua, bool cal, bool) { g_uaNow = ua; const double ask = (cal ? Cal::isetReqUa(ua) : ua) * 1e-6; g_lim = ask * (1.0 + g_u.iset) + g_u.isetOff; }
uint32_t Ovp::limitMv() { return g_ovp; }
uint32_t Ovp::targetMv() { return (uint32_t)Setpoints::outUv(Setpoints::vsetCode()) / 1000u; }
bool     Ovp::outMv(uint32_t &mv, uint32_t) { mv = (uint32_t)(g_v * 1000.0); return true; }
void     Ovp::contact(bool) {}
const char *Relay::closeK1() { g_relay = true; return nullptr; }
void     Relay::openK1() { g_relay = false; }
void     Relay::letDown() { g_relay = false; }
bool     Relay::holding() { return false; }
bool     Relay::k1Closed() { return g_relay; }
bool     Relay::discharging() { return g_discharge; }
const char *SourceEnable::cos(bool on) { g_on = on; return nullptr; }
void     SourceEnable::lmr(bool) {}
bool     SourceEnable::lmrGood() { return true; }
bool     SourceEnable::lmrOn() { return true; }
bool     SourceEnable::cosOn() { return g_on; }
bool     SelfTest::running() { return false; }
uint32_t SelfTest::postsMv() { return 0u; }
void     SelfTest::postsForget() {}
void     SelfTest::cal(bool on) { g_tie = on; }
const Console::Cmd SelfTest::cmds[] = {{"calsw", "", nullptr}, {"selftest", "", nullptr}};
static bool g_mode;
namespace SourceMode {
bool startAt(uint32_t &, uint32_t &) { return false; }
bool active() { return g_mode; }
bool sequence() { return false; }
void newVoltage() {}
uint32_t stepUa() { return 0u; }
uint32_t topMv() { return 0u; }
uint32_t topUa() { return 0u; }
}
namespace ZeroAll { void cancel() {} }
ChargePump::Range ChargePump::asked() { return Range::Auto; }
void ChargePump::lend(Range r) { g_range = r; }
void ChargePump::giveBack() { g_range = Range::Auto; }
uint32_t OutCurrent::ua(uint32_t &seq) { seq = 0u; return (uint32_t)(g_i * 1e6); }
uint32_t Protect::overMa() { return g_over; }
static bool g_sense = true;
bool Sense::on() { return g_sense; }
bool Sense::enable(bool on) { g_sense = on; return true; }
void Sense::forget() {}
static LimitLogic::Set g_limMode = {LimitLogic::Trip, 100u};
LimitLogic::Set LimitMode::get() { return g_limMode; }
void            LimitMode::set(LimitLogic::Set s) { g_limMode = s; }
static uint32_t g_sweeps, g_sweepAt;
namespace ZeroSweep {
void request() { g_sweepAt = g_ms + 500u; }
void yield() {}
void stop() {}
void show() {}
bool running() { return false; }
uint32_t count() { return g_sweeps; }
uint8_t  percent() { return 50u; }
}
namespace ScpiBoard { void tableNew() {} }
int32_t CapModel::gives() { return 0; }
bool    CapModel::userZero() { return true; }
void    CapModel::show() {}
static int32_t  g_zl[3];
static uint32_t g_zn[3];
int32_t  *Retain::zlive() { return g_zl; }
uint32_t *Retain::zliveN() { return g_zn; }
int16_t  *Retain::zfine() { static int16_t z[2u * CFG_ZFINE_N + 2u]; return z; }
namespace Fault { void raise(uint8_t, uint16_t, Sev) {} }
Fault::Sev faultRuntimeSeverity(uint8_t) { return Fault::Error; }
void Console::more(bool (*)()) {}
static bool g_say;
namespace Debug {
void  print(const char *) {}
void  printf(const char *f, ...) { if (g_say) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); } }
char *fixed(char *b, size_t, int32_t, uint8_t) { b[0] = 0; return b; }
}
#ifndef CALUNIT_SERVE
namespace Fmt { int format(char *d, size_t n, const char *f, ...) { va_list a; va_start(a, f); const int r = vsnprintf(d, n, f, a); va_end(a); return r; } }
#endif

#ifndef CALUNIT_EEPROM   /* else the real board/Store.cpp is linked, with the test's own memory */
namespace Store {
static Rec *s_r; static DoneFn s_f; static bool s_sv, s_bad;
static uint32_t s_half;   /* ... and of this one only one copy is good */
static uint32_t s_mute;   /* the record with this magic number gives no answer */
static std::map<uint32_t, std::vector<uint8_t>> s_rom;
static uint32_t s_writes;
bool     busy() { return s_r != nullptr; }
bool     load(Rec &r, DoneFn f, uint32_t) { if (s_r) return false; s_r = &r; s_f = f; s_sv = false; return true; }
bool     save(Rec &r, DoneFn f) { if (s_r) return false; s_r = &r; s_f = f; s_sv = true; return true; }
void     task()
{
    if (!s_r || g_ms % 20u) {
        return;
    }
    Rec &r = *s_r;
    s_r = nullptr;
    if (s_sv) {
        s_writes++;
        if (!s_bad) s_rom[r.magic].assign(r.data, r.data + r.len);
        r.res = s_bad ? Fail : Ok;
    } else if (r.magic == s_mute) {
        r.res = Fail;
    } else if (s_rom.count(r.magic)) {
        memcpy(r.data, s_rom[r.magic].data(), r.len);
        r.res = r.magic == s_half ? Part : Ok;
    } else {
        r.res = Blank;
    }
    s_f(r);
}
uint32_t crc32(const uint8_t *p, uint32_t n, uint32_t before)
{
    uint32_t c = ~before;
    while (n--) { c ^= *p++; for (int i = 0; i < 8; i++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    return ~c;
}
}
#endif
namespace Acq {
bool running() { return true; }
bool owns() { return true; }
bool start() { return true; }
void auxInCurrentSlot(bool) {}
}

/* ---- the converters */
static double knee(double a, double v) { return CFG_CAL_HI_UA_PER_V * 1e-6 * (v - CFG_CAL_HI_REF_MV * 1e-3) * fmin(1.0, fmax(0.0, a) / (CFG_CAL_HI_KNEE_UA * 1e-6)); }   /* what Cal::currentUv adds in HIGH */
static double rangeRaw(uint8_t r, double amps, double v) { amps -= r == 2u ? knee(amps, v) : 0.0; return (amps + g_u.own[r] * draw(v)) * (1.0 + g_u.cur[r]) + g_u.curOff[r]; }
namespace Adc51701 {
static DoneFn s_f; static uint8_t s_ch; static void *s_c;
bool     read(uint8_t ch, DoneFn f, void *c) { s_f = f; s_ch = ch; s_c = c; return true; }
/* the pins: LDO_VOLT, or the shunt's amplifier over its pedestal */
static double pinUv(uint8_t ch)
{
    if (ch == 3u) {
        return (g_v + g_u.fast.at(g_v)) * CFG_DIV_LDO_VOLT_PPM;
    }
    const double nv[3] = {CFG_SHUNT_200R_NV_PER_UA * 1e-3, CFG_SHUNT_2R_NV_PER_UA * 1e-3, CFG_SHUNT_20MR_NV_PER_UA * 1e-3};   /* uV a uA */
    return CFG_INA_REF_UV + rangeRaw(ch, g_i, g_v) * 1e6 * nv[ch];
}
void     task() { if (DoneFn f = s_f) { s_f = nullptr; f(true, s_ch, (uint16_t)(pinUv(s_ch) / 38.147 + 0.5 + noise(2.0)), s_c); } }
uint32_t uvOf(uint16_t code) { return (uint32_t)(code * 38.147); }
}
static double slowAt(uint8_t ch, bool stream)   /* V at OUT+, what this tap reads: 1 % less while it streams */
{
    const double v = ch == 0u ? (g_tie ? g_v : 0.0) * (1.0 + g_u.sense) : g_v;
    return (v + g_u.slow.at(v)) * (stream ? 0.99 : 1.0);
}
namespace Ads1115 {
static bool    s_cap; static uint8_t s_ch = 1u;   /* board/Sense streams only on a unit whose slow table is there */ static uint32_t s_t0; static double s_sum; static uint32_t s_n;
static ScanFn  s_scan; static uint8_t s_mask; static int32_t s_raw[4];
uint32_t streamMs() { return g_ms - s_t0; }
void     meanReset(Mean) { s_sum = 0.0; s_n = 0u; }
uint8_t  streamCh() { return s_ch; }
uint32_t meanN(Mean) { return s_n; }
int32_t  meanOutUv(Mean) { return s_n ? (int32_t)(s_sum / s_n * 1e6) : 0; }
void     captureStart(uint8_t ch) { s_cap = true; s_ch = ch; s_t0 = g_ms; meanReset(Mean::Cal); }
void     captureEnd() { s_cap = false; s_ch = 1u; s_t0 = g_ms; }
bool     scan(uint8_t mask, ScanFn f, void *) { s_scan = f; s_mask = mask; return true; }
int32_t  rawUv(uint8_t ch) { return s_raw[ch]; }
void     task()
{
    if (ScanFn f = s_scan) {
        s_scan = nullptr;
        for (uint8_t c = 0u; c < 2u; c++) if (s_mask >> c & 1u) s_raw[c] = (int32_t)((slowAt(c, false) + noise(300e-6)) * 125000.0);
        f(true, nullptr);
    }
    if (!s_cap && !s_atOn) return;
    s_sum += slowAt(s_ch, true) + noise(400e-6);
    s_n++;
}
}
#ifndef CALUNIT_EEPROM
namespace Eeprom { void task() {} void cmd(uint8_t, char **) {} }
#endif
namespace I2c4 { void task() {} }
namespace Settings {
bool load(DoneFn) { return true; }
bool done() { return true; }
bool failed() { return false; }
uint32_t seq() { return 1u; }
const char *state() { return "ok"; }
void cmd(uint8_t, char **) {}
}

/* ---- one millisecond */
static uint32_t g_stillMs;
static double trueOf(uint32_t code) { const double v = code * kCode; return code == 0u ? 0.0 : v + g_u.dac.at(v); }
static void circuit()
{
    const double set = g_on && g_relay ? trueOf((uint32_t)(g_code + g_trimC)) : 0.0;
    double       g = g_w.shorted ? 50.0 : 0.0;
    g += g_w.extra > 0.0 ? 1.0 / g_w.extra : 0.0;
    g += g_w.rIn > 0.0 && !(g_w.vOnly && g_w.onAmps) ? 1.0 / g_w.rIn : 0.0;
    const bool path = g_w.fuse && !g_w.dialOpens;
    const double gl = path && g_w.rLoad > 0.0 ? 1.0 / (g_w.rLoad + g_w.burden) : 0.0;
    const double cc = path && g_w.cc > 0.0 ? g_w.cc : 0.0;
    double v = set, i = v * (g + gl) + (v > 0.5 ? cc : cc * v * 2.0);
    if (i > g_lim && g_lim > 0.0) {
        v = (g + gl) > 0.0 && cc == 0.0 ? g_lim / (g + gl) : cc > g_lim ? 0.05 : (g_lim - cc) / (g + gl + 1e-9);
        v = v < 0.0 ? 0.0 : v > set ? set : v;
        i = g_lim;
    }
    g_v     = v;
    g_i     = set > 0.0 ? i : 0.0;
    g_iLoad = set > 0.0 ? (cc > 0.0 ? (i < cc ? i : cc) : v * gl) : 0.0;
    g_top   = v > g_top ? v : g_top;
}
static void ms1()
{
    g_ms++;
    if (g_sweepAt != 0u && g_ms > g_sweepAt) { g_sweepAt = 0u; g_sweeps++; }
    if (g_trip) { g_on = g_relay = false; g_trip = false; }
    circuit();
    Ads1115::task();
    Adc51701::task();
    const bool still = g_on && g_relay && g_ms - g_codeMs > 100u;
    if (still && !g_nudged && g_goal >= CFG_VTRIM_MIN_MV && g_ms - g_codeMs > 2200u && s_atOn && !g_tie) {   /* board/Sense: one nudge */
        const int32_t err = Cal::tapUv(1u, (int32_t)((slowAt(1u, true)) * 1e6)) - (int32_t)g_goal * 1000;
        if (err < 60000 && err > -60000) g_trimC = CalMath::trimCodes(err, CFG_VTRIM_AIM_UV, CFG_VTRIM_LO_UV, CFG_VTRIM_HI_UV, 250);
        g_nudged = true;
    }
    if (still) {
        const double  a   = g_i;
        const uint8_t r   = g_range == ChargePump::Range::Low ? 0u : g_range == ChargePump::Range::Mid ? 1u : g_range == ChargePump::Range::High ? 2u : a < 4e-4 ? 0u : a < 0.04 ? 1u : 2u;
        const double  lsb = r == 0u ? 1e-9 : r == 1u ? 1e-9 : 1e-6, n[3] = {20e-9, 1.5e-6, 150e-6};
        const int32_t raw = (int32_t)((rangeRaw(r, a, g_v) + noise(n[r])) / lsb);
        const int32_t ldo = Cal::ldoUv((int32_t)Adc51701::pinUv(3u));
        const uint32_t uv = (uint32_t)((double)ldo * 1e6 / CFG_DIV_LDO_VOLT_PPM + noise(100e-6) * 1e6);
        const int32_t na  = Cal::currentUv((Cal::Rng)r, raw, uv);
        Cal::zlJumpSee(na, (uint32_t)(g_v * 1e6), r == 0u);
        CurCal::see(r, r == 2u ? (int32_t)fmin(2.1e9, na * 1000.0) : na);
        if (CalGuide::g_see) {
            CalGuide::see(r == 2u ? (int32_t)fmin(2.1e9, na * 1000.0) : na, r == 2u ? na : na / 1000);
            CalGuide::seeUv((int32_t)uv + Cal::fastFixUv(uv));
        }
    }
    Cal::task();
    Store::task();
    CurCal::task();
    CalGuide::task();
    OutputSeq::task();
}
static void wait(uint32_t ms) { for (uint32_t k = 0u; k < ms; k++) ms1(); }

/* ---- what the unit is worth: reading less truth */
static double eSlow(double v) { const double t = g_v; g_v = v; const double r = Cal::tapUv(1u, (int32_t)(slowAt(1u, true) * 1e6)) * 1e-6 - v; g_v = t; return r; }
static double eSense(double v) { const double t = g_v; const bool k = g_tie; g_v = v; g_tie = true; const double r = Cal::tapUv(0u, (int32_t)(slowAt(0u, true) * 1e6)) * 1e-6 - v; g_v = t; g_tie = k; return r; }
static double eFast(double v)
{
    const double t = g_v; g_v = v;
    const uint32_t uv = (uint32_t)((double)Cal::ldoUv((int32_t)Adc51701::pinUv(3u)) * 1e6 / CFG_DIV_LDO_VOLT_PPM);
    const double r = ((int32_t)uv + Cal::fastFixUv(uv)) * 1e-6 - v;
    g_v = t;
    return r;
}
static double eDac(double v)   /* set v: what comes */
{
    const uint16_t c = Setpoints::codeUpUv((uint32_t)(v * 1e6));
    return trueOf(c) - v;
}
static double eCur(uint8_t r, double a, double v)
{
    const double lsb = r == 2u ? 1e-6 : 1e-9;
    g_v = v;
    const uint32_t uv = (uint32_t)((double)Cal::ldoUv((int32_t)Adc51701::pinUv(3u)) * 1e6 / CFG_DIV_LDO_VOLT_PPM);
    const double e = Cal::currentUv((Cal::Rng)r, (int32_t)lround(rangeRaw(r, a, v) / lsb), uv) * lsb - a;
    circuit();
    return e;
}
template <typename F> static double worst(F f, double lo = 0.1, double hi = 15.0) { double w = 0.0; for (double v = lo; v <= hi; v += 0.0371) w = fmax(w, fabs(f(v))); return w; }

/* The unit as it left the owner's bench: every table measured with these errors */
static void benchTables()
{
    setDefaults();
    for (uint8_t r = 0u; r < 3u; r++) s_d.cur[r] = {(int32_t)((1.0 / (1.0 + g_u.cur[r]) - 1.0) * 16777216.0), 0};
    /* lines first, as the bench did, tables over them */
    s_d.vset = {(int32_t)(-g_u.dac.gain * 16777216.0), 0};
    s_d.ldo  = {(int32_t)(-g_u.fast.gain * 16777216.0), 0};
    s_at.of  = {(int32_t)((1.0 / 0.99 - 1.0 - g_u.slow.gain) * 16777216.0), 0};
    s_vt.of = s_d.vset; s_vt.n = CFG_VTAB_N; s_lt.of = s_d.ldo; s_lt.n = CFG_ATAB_N; s_at.n = CFG_ATAB_N;
    derive();
    for (uint16_t k = 1u; k < CFG_VTAB_N; k++) s_vt.uv[k] = (int16_t)lround(trueOf(k * 256u) * 1e6 - Cal::outUvOf(k * 256u, (int32_t)k * 64000));
    for (uint16_t k = 1u; k < CFG_ATAB_N; k++) {
        double v = k * 0.262144;
        for (int i = 0; i < 20; i++) v += (k * 0.262144 - (v + g_u.slow.at(v)) * 0.99);
        s_at.uv[k] = (int16_t)lround(v * 1e6 - lin(s_at.of, k << 18));
        v = k * 0.262144;
        for (int i = 0; i < 20; i++) v += k * 0.262144 - lin(s_d.ldo, (int32_t)((v + g_u.fast.at(v)) * CFG_DIV_LDO_VOLT_PPM)) / (double)CFG_DIV_LDO_VOLT_PPM;
        s_lt.uv[k] = (int16_t)lround(v * 1e6 - (double)(k << 18));
    }
    s_zf.n = s_d.zlN;
    derive();
    for (uint16_t k = 0u; k < s_d.zlN; k++) for (uint8_t r = 0u; r < 3u; r++) {
        const double v = s_d.zlV[k] * 1e-3, lsb = r == 2u ? 1e-6 : 1e-9;
        const double na = lin(s_d.cur[r], (int32_t)lround(rangeRaw(r, 0.0, v) / lsb)) * (r == 2u ? 1000.0 : 1.0);
        s_d.zl[r][k] = (int16_t)lround(na / zlUnit(r));
        if (r == 0u) s_zf.f[k] = (int16_t)lround(na - s_d.zl[0][k] * 16.0);
    }
    derive();
}
#ifndef CALUNIT_EEPROM
static void toRom() { memset(s_az, 0, sizeof(s_az)); for (const Tab &t : kTab) Store::s_rom[t.rec->magic].assign(t.rec->data, t.rec->data + t.rec->len); Store::s_rom[s_rec.magic].assign(s_rec.data, s_rec.data + s_rec.len); }
#endif

/* ---- the meter: its own error, noise and last digit */
struct Meter {
    double gain = 0.0, noise = 2e-6, digits = 100000.0, full = 1.2;   /* noise: of a range. Counts of a range 1, a range ends at full x 10^n */
    double show(double x, bool amps) const
    {
        double top = amps ? 1e-4 : 0.1;
        while (fabs(x) > top * full) top *= 10.0;
        const double d = top / digits;
        return round((x * (1.0 + gain) + ::noise(noise * top)) / d) * d;
    }
    double last(double x) const { double top = 0.1; while (fabs(x) > top * full) top *= 10.0; return top / digits; }
};
