#include "PanelScreen.h"

#include <string.h>

#include "Frame.h"
#include "PanelData.h"
#include "PanelText.h"
#include "Ui.h"
#include "div64.h"

#include "board_config.h"
#include "board_faults.h"
#include "pa_cold.h"

using namespace Ui;
using namespace UiShare;
using PanelText::Str;
using PanelText::Text;
using PanelText::Val;

namespace PanelScreen {

namespace {

/* ---- keys (DATA/PANEL_LINK.md, Mbox::KeyKind) ---- */

constexpr uint8_t kDown = 1u, kUp = 2u, kRepeat = 4u, kTurn = 5u;
constexpr uint32_t kZeroHoldMs = 2000u;   /* ZERO held this long: the full zero, released before: the quick one */
bool     s_zDown;
uint32_t s_zMs;
enum Key : uint8_t { kSoft1 = 0, kSoft5 = 4, kSide1 = 5, kSide2, kSide3, kPush, kOutput, kDot, kDel, kEnter, kDigit0 = 16, kDigit9 = 25 };

/* ---- colors ---- */

constexpr uint16_t kYellow = Gfx::rgb(0xFF, 0xE1, 0x4D), kBlue = Gfx::rgb(0x3B, 0x82, 0xF6);

/* c at pct over the ground */
constexpr uint16_t tint(uint8_t r, uint8_t g, uint8_t b, uint32_t pct)
{
    return Gfx::rgb((uint8_t)((r * pct + 0x0Du * (100u - pct)) / 100u), (uint8_t)((g * pct + 0x0Du * (100u - pct)) / 100u),
                    (uint8_t)((b * pct + 0x0Du * (100u - pct)) / 100u));
}
constexpr uint16_t kOkTint = tint(0x22, 0xC5, 0x5E, 10u), kAccTint = tint(0xFF, 0x6B, 0x00, 10u), kRedTint = tint(0xEF, 0x44, 0x44, 10u),
                   kGrayTint = tint(0x88, 0x88, 0x88, 10u);

/* ---- fields ---- */

enum Fld : uint8_t {
    fV = 0, fI, fOvp, fLdo, fSwv, fSwt, kNums,   /* typed numbers */
    fRange = kNums, fSense, fDis, fGuard, fBl, fKl, fSnd, fAvg, fIntro, fFan, fUnits, fLook, fTheme, fSrc, fEdge, fPre, fSwk, fHide,
    fAtl, fLms,                  /* at the limit, and the delay that goes with Turn off */
    fTrig, fVin, fLast, fNet, fFw,               /* read only */
};

/* Values in milli-units (mV, mW, ms) or uA. e0: the knob's first digit, lo and hi: the digits it reaches, powers of ten of
 * the unit; exp: that unit in the value. */
struct Num {
    int32_t min, max;
    int8_t  e0, lo, hi, exp;
    const char *type;
};
const Num kNum[kNums] = {
    {0, 15000, -1, -3, 1, 3, "Type volts, then "},
    {1000, 3000000, -2, -4, 0, 6, "Type mA, then "},
    {1000, CFG_OVP_LIMIT_MAX_MV, 0, -2, 1, 3, "Type volts, then "},
    {CFG_LDO_P_MIN_MW, CFG_LDO_P_MAX_MW, 0, -1, 0, 3, "Type watts, then "},
    {0, 15000, -1, -3, 1, 3, "Type volts, then "},
    {100, 999000, 0, -1, 2, 3, "Type seconds, then "},
};
const int32_t kPow[8] = {1, 10, 100, 1000, 10000, 100000, 1000000, 10000000};

struct Row {
    const char *name;
    uint8_t     f;
};
const Row kSource[] = {{"Set voltage", fV}, {"Current limit", fI}, {"At the limit", fAtl}, {"Over-voltage trip", fOvp}, {"Range", fRange}, {"Sense", fSense}, {"Discharge", fDis}};
const Row kLimits[] = {{"Over-voltage", fOvp}, {"Over-current", fI}, {"LDO power", fLdo}, {"24 V input", fVin}, {"Short guard", fGuard}, {"Last trip", fLast}};
const Row kIo[]     = {{"Trigger", fTrig}, {"Source", fSrc}, {"Edge", fEdge}, {"Before trigger", fPre}};
const Row kSystem[] = {{"Backlight", fBl}, {"Key lights", fKl}, {"Sound", fSnd}, {"Display average", fAvg}, {"Startup intro", fIntro}, {"Fan", fFan},
                       {"Units", fUnits}, {"Theme", fLook}, {"Key theme", fTheme}, {"Hide after step", fHide}, {"Network", fNet}, {"Firmware", fFw}};

const char *const kOnOff[]  = {"Off", "On"};
const char *const kRangeN[] = {"Auto", "LOW", "MID", "HIGH"};
const char *const kSenseN[] = {"Local", "Remote"};
const char *const kAvgN[]   = {"0.1 s", "0.2 s", "0.5 s", "1 s", "2 s"};
const uint8_t     kAvgOf[]  = {1, 2, 5, 10, 20};
const char *const kHideN[]  = {"Off", "0.1 s", "0.3 s", "1 s"};
const uint8_t     kHideV[]  = {0, 10, 30, 100};   /* x 10 ms */
const char *const kFanN[]   = {"Auto", "30 %", "60 %", "100 %"};
const uint8_t     kFanV[]   = {255, 30, 60, 100};
const char *const kUnitN[]  = {"C, J", "mAh, Wh"};
const char *const kLookN[]  = {"Lab", "Focused", "Safe"};
const char *const kThemeN[] = {"Brand", "Glow", "Off", "Lab", "Pulse", "Ocean", "Rainbow", "Scanner", "Ember", "Aurora", "Sunset", "Ice"};
const char *const kSrcN[]   = {"D0", "D1", "D2", "D3", "D4", "D5", "D6", "D7"};
const char *const kEdgeN[]  = {"Rise", "Fall"};
const char *const kStepN[]  = {"Hold", "Ramp to"};
const char *const kAtlN[]   = {"Hold current", "Fold back", "Turn off"};
constexpr uint8_t kLmsN     = 37u;   /* 1 to 9, 10 to 90, 100 to 900 ms, 1 to 10 s */

struct Opt {
    const char *const *name;
    uint8_t            n;       /* 0: a percentage */
};
#define OPT(a) {a, (uint8_t)(sizeof(a) / sizeof(a[0]))}
const Opt kOpt[] = {OPT(kRangeN), OPT(kSenseN), OPT(kOnOff), OPT(kOnOff), {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, OPT(kAvgN), OPT(kOnOff),
                    OPT(kFanN), OPT(kUnitN), OPT(kLookN), OPT(kThemeN), OPT(kSrcN), OPT(kEdgeN), {nullptr, 0}, OPT(kStepN), OPT(kHideN),
                    OPT(kAtlN), {nullptr, kLmsN}};
#undef OPT
static_assert(sizeof(kOpt) / sizeof(kOpt[0]) == fTrig - fRange, "one entry per choice field");

/* ---- state ---- */

enum Page : uint8_t { pHome = 0, pGraph, pStats, pLog, pSource, pSweep, pLimits, pIo, pSystem };
const char *const kPageN[] = {"home", "graph", "stats", "log", "source", "sweep", "limits", "io", "system"};

enum class Ed : uint8_t { None, Step, Type, Pct, Opt };
struct Edit {
    Ed      k;
    uint8_t f;
    int32_t val, old;
    int8_t  exp;
    bool    ma;           /* typed in mA */
    char    txt[8];
    uint8_t n;
};

enum Ev : uint8_t { evStarted = 0, evOn, evOff, evClear, evZero, evTotals, evSweep, evSweepDone, evReset, evArmed, evDisarmed, evTrig, evFault };
struct Entry {
    uint32_t t;
    uint8_t  ev, code;
};

SharedUi *s_ui;
void (*s_fence)();
Str<16> s_ver;

State    s_st;             /* the last snapshot */
bool     s_have;           /* there was one */
Set      s_set;            /* the settings as shown: ours until V5F has taken every command */
bool     s_inp = true;
uint8_t  s_page = pHome, s_setup = pSource, s_fld = fV;
Edit     s_ed;
uint8_t  s_sel[9], s_top[9];
uint8_t  s_tr, s_win, s_cur, s_ca = 15, s_cb = 40;   /* trace 0 all, 1 I, 2 V, 3 P; cursor 0 off, 1 A, 2 B; places in 1/50 */
bool     s_lin;
uint8_t  s_show, s_time = 1;                         /* statistics: PanelData::Q, 0..3 */
bool     s_logF;
Step     s_step[kSteps] = {{0, 0, 3300, 2000}, {1, 0, 4200, 5000}, {0, 0, 4200, 3000}, {1, 0, 0, 4000}};
uint8_t  s_steps = 4;
Entry    s_log[CFG_UI_LOG_N];
uint32_t s_logN;
Text     s_msg;
uint32_t s_msgMs, s_sureMs;
Text     s_last;                                     /* the last trip */
PanelData::Sum  s_avg;
struct Shown {
    PanelData::Stat v, i, p;
} s_disp;
bool     s_dispOk, s_dirty = true;
uint32_t s_msRd, s_quiet;                            /* the 1 ms steps: taken, and ms since the last */
bool     s_msNew;
uint32_t s_swAge, s_swTot;                           /* sweep: ms since the snapshot, all its steps */
int      s_swX;
static_assert(12u * 999000u <= 0xFFFFFFFFu / 270u, "sweepX in 32 bits");

bool on() { return (s_st.flags & kOn) != 0u; }
bool folded() { return (s_st.flags & kFolded) != 0u; }
bool sweeping() { return (s_st.flags & kSweeping) != 0u; }
bool focused() { return s_set.look == 1u; }
bool isSet() { return s_page >= pSource; }
bool isNum(uint8_t f) { return f < kNums; }
bool isPct(uint8_t f) { return f >= fRange && f < fTrig && kOpt[f - fRange].n == 0u; }

uint16_t hot() { return focused() ? kText : kAccent; }
uint16_t qc(uint8_t q)   /* PanelData::Q */
{
    static const uint16_t kQ[3][3] = {{kOk, kYellow, kAccent},
                                      {kText, kText, kText},
                                      {Gfx::rgb(0x56, 0xB4, 0xE9), Gfx::rgb(0xE6, 0x9F, 0x00), Gfx::rgb(0xCC, 0x79, 0xA7)}};
    return kQ[s_set.look < 3u ? s_set.look : 0u][q];
}

void say(const char *m)
{
    s_msg   = Text(m);
    s_msgMs = 1800u;
    s_dirty = true;
}

void event(uint8_t ev, uint8_t code = 0u)
{
    s_log[s_logN++ % CFG_UI_LOG_N] = {s_st.clockS, ev, code};
}

const char *faultName(uint8_t c)
{
    switch (c) {
    case FAULT_OVP: return "Over-voltage";
    case FAULT_ILIM_TRIP: return "Over-current";
    case FAULT_LIMIT_OFF: return "Off at the limit";
    case FAULT_SUPPLY_DROP: return "Input low";
    case FAULT_PD_LOST: return "USB-C power lost";
    case FAULT_PUMP: return "Gate supply lost";
    case FAULT_SELFTEST: return "Self-test failed";
    case FAULT_HSE_LOST: return "Clock lost";
    case FAULT_V5F_LOST: return "Main core lost";
    case FAULT_FONTS: return "SD card fonts";
    case FAULT_SPI2: return "ADC link";
    case FAULT_DISCHARGE: return "Discharge too long";
    case FAULT_ACQ: return "Acquisition";
    case FAULT_SENSE: return "Remote sense lost";
    case FAULT_RAILS: return "Internal supply";
    case FAULT_PANEL: return "Panel link lost";
    case FAULT_TRIG: return "Trigger missed";
    case FAULT_ETH: return "Network stopped";
    case FAULT_PANEL_UPD: return "Panel update";
    case FAULT_LOGIC: return "Logic samples lost";
    case FAULT_PD_REFUSED: return "USB-C needs 20 V 3 A";
    case FAULT_CAL: return "Calibration";
    case FAULT_SETTINGS: return "Settings not loaded";
    case FAULT_USB: return "USB";
    case FAULT_USB_LINK: return "USB link";
    case FAULT_DISTURBED: return "Disturbed reading";
    case FAULT_WATCHDOG: return "Watchdog, output off";
    default: return c < 32u ? "Start-up check" : "Fault";
    }
}

/* The k-th delay in ms, and the one nearest below x. */
uint32_t lmsOf(uint8_t k)
{
    static const uint16_t kDec[] = {1u, 10u, 100u, 1000u, 10000u};
    return (k % 9u + 1u) * (uint32_t)kDec[k / 9u];
}
uint8_t lmsAt(uint32_t x)
{
    uint8_t k = (uint8_t)(kLmsN - 1u);
    while (k != 0u && lmsOf(k) > x) {
        k--;
    }
    return k;
}

/* A command to V5F. Its ring holds 8; V5F takes them every CFG_UI_STEP_MS. */
bool send(uint8_t op, uint32_t arg)
{
    const uint32_t wr = s_ui->wr;
    if (wr - s_st.ack >= 8u) {
        say("Busy, try again");
        return false;
    }
    Cmd &c = s_ui->cmd[wr & 7u];
    c.op   = op;
    c.arg  = arg;
    s_fence();
    s_ui->wr = wr + 1u;
    return true;
}

int32_t get(uint8_t f)
{
    const Step &p = s_step[s_sel[pSweep]];
    switch (f) {
    case fV: return (int32_t)s_set.mv;
    case fI: return (int32_t)s_set.ua;
    case fOvp: return (int32_t)s_set.ovpMv;
    case fLdo: return (int32_t)s_set.ldoMw;
    case fSwv: return p.mv;
    case fSwt: return (int32_t)p.ms;
    case fSwk: return p.ramp;
    case fRange: return s_set.range;
    case fSense: return s_set.sense;
    case fDis: return s_set.discharge;
    case fGuard: return s_set.guard;
    case fBl: return s_set.backlight;
    case fKl: return s_set.keyLights;
    case fSnd: return s_set.volume;
    case fAvg: return s_set.average;
    case fIntro: return s_set.introOff != 0u ? 0 : 1;
    case fFan:
        for (uint8_t k = 0; k < sizeof(kFanV); k++) {
            if (kFanV[k] == s_set.fan) {
                return k;
            }
        }
        return -1;   /* set from the console */
    case fHide:
        for (uint8_t k = 0; k < sizeof(kHideV); k++) {
            if (kHideV[k] == s_set.hide) {
                return k;
            }
        }
        return -1;   /* another time, set by command */
    case fAtl: return s_set.atLimit;
    case fLms: return lmsAt(s_set.limitMs);
    case fUnits: return s_set.units;
    case fLook: return s_set.look;
    case fTheme: return s_set.keyTheme;
    case fSrc: return s_set.trigSrc;
    case fEdge: return s_set.trigFall;
    case fPre: return s_set.trigPre;
    default: return 0;
    }
}

bool armed() { return (s_st.flags & kArmed) != 0u; }

/* V5F reads them when it takes the command after this, and no sweep runs now */
void putSweep()
{
    for (uint8_t k = 0; k < s_steps; k++) {
        s_ui->sweep[k] = s_step[k];
    }
    s_ui->sweepN = s_steps;
}

void keepSweep()
{
    putSweep();
    (void)send(kKeepSweep, 0u);
}

void put(uint8_t f, int32_t x)
{
    const uint32_t a = (uint32_t)x;
    const uint8_t  b = (uint8_t)x;
    Step          &p = s_step[s_sel[pSweep]];
    switch (f) {
    case fV: if (send(kSetMv, a)) { s_set.mv = a; } break;
    case fI: if (send(kSetUa, a)) { s_set.ua = a; } break;
    case fOvp: if (send(kSetOvpMv, a)) { s_set.ovpMv = a; } break;
    case fLdo: if (send(kSetLdoMw, a)) { s_set.ldoMw = a; } break;
    case fSwv: p.mv = (uint16_t)x; keepSweep(); break;
    case fSwt: p.ms = a; keepSweep(); break;
    case fSwk: p.ramp = b; keepSweep(); break;
    case fRange: if (send(kRange, a)) { s_set.range = b; } break;
    case fSense: if (send(kSense, a)) { s_set.sense = b; } break;
    case fDis: if (send(kDischarge, a)) { s_set.discharge = b; } break;
    case fGuard: if (send(kGuard, a)) { s_set.guard = b; } break;
    case fBl: if (send(kBacklight, a)) { s_set.backlight = b; } break;
    case fKl: if (send(kKeyLights, a)) { s_set.keyLights = b; } break;
    case fSnd: if (send(kVolume, a)) { s_set.volume = b; } break;
    case fAvg: if (send(kAverage, a)) { s_set.average = b; s_avg.clear(); } break;
    case fIntro: if (send(kIntro, a)) { s_set.introOff = x != 0 ? 0u : 1u; } break;
    case fFan: if (x >= 0 && send(kFan, kFanV[b])) { s_set.fan = kFanV[b]; } break;
    case fHide: if (x >= 0 && send(kHide, kHideV[b])) { s_set.hide = kHideV[b]; } break;
    case fAtl: if (send(kAtLimit, a)) { s_set.atLimit = b; } break;
    case fLms: if (send(kLimitMs, lmsOf(b))) { s_set.limitMs = (uint16_t)lmsOf(b); } break;
    case fUnits: if (send(kUnits, a)) { s_set.units = b; } break;
    case fLook: if (send(kLook, a)) { s_set.look = b; } break;
    case fTheme: if (send(kKeyTheme, a)) { s_set.keyTheme = b; } break;
    case fSrc: if (send(kTrigSrc, a)) { s_set.trigSrc = b; } break;
    case fEdge: if (send(kTrigEdge, a)) { s_set.trigFall = b; } break;
    case fPre: if (send(kTrigPre, a)) { s_set.trigPre = b; } break;
    default: break;
    }
}

/* A number field as text. */
Val fmt(uint8_t f, int32_t x)
{
    Val            r;
    const uint32_t u = (uint32_t)x;
    r.u = "V";
    switch (f) {
    case fV: return PanelText::volt((uint64_t)u * 1000000u);
    case fI: return PanelText::amp(u);
    case fOvp: r.v.num((u + 5u) / 10u, 2u); break;
    case fLdo: r.v.num((u + 50u) / 100u, 1u); r.u = "W"; break;
    case fSwv: r.v.num(u, 3u); break;
    default: r.v.num((u + 50u) / 100u, 1u); r.u = "s"; break;
    }
    return r;
}

/* ---- lists ---- */

const Row *rows(uint8_t p, uint8_t &n)
{
    switch (p) {
    case pSource: n = sizeof(kSource) / sizeof(Row); return kSource;
    case pLimits: n = sizeof(kLimits) / sizeof(Row); return kLimits;
    case pIo: n = sizeof(kIo) / sizeof(Row); return kIo;
    case pSystem: n = sizeof(kSystem) / sizeof(Row); return kSystem;
    default: n = 0u; return nullptr;
    }
}

int clampI(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }

void moveSel(uint8_t p, int d, int n, int vis)
{
    const int s = clampI((int)s_sel[p] + d, 0, n - 1);
    int       t = s_top[p] < s ? s_top[p] : s;
    t           = t < s - vis + 1 ? s - vis + 1 : t;
    s_sel[p]    = (uint8_t)s;
    s_top[p]    = (uint8_t)clampI(t, 0, n > vis ? n - vis : 0);
}

bool isFault(const Entry &e) { return e.ev == evFault; }

int logCount()
{
    const uint32_t have = (s_logN < CFG_UI_LOG_N ? s_logN : CFG_UI_LOG_N);
    int            n    = 0;
    for (uint32_t k = 0; k < have; k++) {
        n += !s_logF || isFault(s_log[(s_logN - 1u - k) % CFG_UI_LOG_N]) ? 1 : 0;
    }
    return n;
}

/* The k-th newest entry shown. */
const Entry *logAt(int k)
{
    const uint32_t have = (s_logN < CFG_UI_LOG_N ? s_logN : CFG_UI_LOG_N);
    for (uint32_t j = 0; j < have; j++) {
        const Entry &e = s_log[(s_logN - 1u - j) % CFG_UI_LOG_N];
        if ((!s_logF || isFault(e)) && k-- == 0) {
            return &e;
        }
    }
    return nullptr;
}

/* ---- editing ---- */

uint8_t maxDigits(uint8_t f) { return f == fI ? 4u : 5u; }

uint8_t typedDigits()
{
    uint8_t n = 0u;
    for (uint8_t i = 0; i < s_ed.n; i++) {
        n = (uint8_t)(n + (s_ed.txt[i] != '.' ? 1u : 0u));
    }
    return n;
}

bool typedDot() { return s_ed.n != typedDigits(); }

/* The typed text in the field's own unit: every one is a thousandth of what is typed (V in mV, mA in uA). False: no number. */
bool typed(int32_t &x)
{
    if (typedDigits() == 0u) {
        x = 0;
        return false;
    }
    int32_t v = 0;
    int     dec = -1;
    for (uint8_t i = 0; i < s_ed.n; i++) {
        const char c = s_ed.txt[i];
        if (c == '.') {
            dec = 0;
        } else if (dec < 3) {
            v = v * 10 + (c - '0');
            dec += dec >= 0 ? 1 : 0;
        } else if (dec == 3) {   /* finer than the unit: round once */
            v += c >= '5' ? 1 : 0;
            dec = 4;
        }
    }
    for (int d = dec < 0 ? 0 : dec; d < 3; d++) {
        v *= 10;
    }
    x = v;
    return true;
}

PA_COLD void startNum(uint8_t f)
{
    s_ed     = Edit();
    s_ed.k   = Ed::Step;
    s_ed.f   = f;
    s_ed.val = s_ed.old = get(f);
    s_ed.exp = kNum[f].e0;
}

PA_COLD void startType()
{
    s_ed.k = Ed::Type;
    s_ed.n = 0u;
}

PA_COLD void typeKey(uint8_t id)
{
    if (id == kDot ? typedDot() || (s_ed.f == fI && s_ed.n >= 4u) || s_ed.n + 1u >= sizeof(s_ed.txt) : typedDigits() >= maxDigits(s_ed.f)) {
        return;
    }
    s_ed.txt[s_ed.n++] = id == kDot ? '.' : (char)('0' + id - kDigit0);
    s_ed.txt[s_ed.n]   = '\0';
}

PA_COLD void startOpt(uint8_t f)
{
    s_ed     = Edit();
    s_ed.k   = isPct(f) ? Ed::Pct : Ed::Opt;
    s_ed.f   = f;
    s_ed.val = s_ed.old = get(f);
}

PA_COLD void cancel()
{
    if (s_ed.k == Ed::Pct && s_ed.val != s_ed.old) {
        put(s_ed.f, s_ed.old);
    }
    s_ed.k = Ed::None;
}

PA_COLD void apply()
{
    int32_t       x = s_ed.val;
    const uint8_t f = s_ed.f;
    if (s_ed.k == Ed::Type) {
        if (!typed(x)) {
            cancel();
            return;
        }
        const Num &n = kNum[f];
        if (x > n.max || x < n.min) {
            Val v = fmt(f, x > n.max ? n.max : n.min);
            PanelText::strip(v.v);
            Text t(x > n.max ? "Highest is " : "Lowest is ");
            t.add(v.v.s).add(' ').add(v.u);
            s_ed.n      = 0u;
            s_ed.txt[0] = '\0';
            say(t.s);
            return;
        }
    }
    if (f == fRange && x != 0 && on() && (s_st.flags & kAmpOk) != 0u) {
        static const uint32_t kTop[] = {0u, 400000u, 40000000u, 0xFFFFFFFFu};   /* nA */
        if (s_st.r.i[2] > kTop[x]) {
            Text t("Too much current for ");
            t.add(kRangeN[x]);
            say(t.s);
            return;
        }
    }
    const uint32_t wr = s_ui->wr;
    if (s_ed.k != Ed::Pct) {
        put(f, x);   /* a percentage is on already */
    }
    s_ed.k = Ed::None;
    if ((f == fV || f == fI) && s_ui->wr != wr) {
        if (on()) {
            const Val v = fmt(f, x);
            Text      t(f == fV ? "Voltage " : "Current limit ");
            t.add(v.v.s).add(' ').add(v.u);
            say(t.s);
        } else {
            say(s_st.trip != 0u ? "Set" : "Set. Press OUTPUT to start");
        }
    }
    if (f == fAtl && x == 2) {
        startOpt(fLms);   /* Turn off: after how long */
    } else if (f == fSwk) {
        startNum(fSwv);
    } else if (f == fSwv) {
        startNum(fSwt);
    }
}

PA_COLD void turn(int d)
{
    if (s_ed.k == Ed::Type) {
        int32_t x;
        (void)typed(x);
        s_ed.k   = Ed::Step;
        s_ed.val = clampI(x, kNum[s_ed.f].min, kNum[s_ed.f].max);
        s_ed.exp = kNum[s_ed.f].e0;
    }
    if (s_ed.k == Ed::Step) {
        const Num &n = kNum[s_ed.f];
        s_ed.val     = clampI(s_ed.val + d * kPow[s_ed.exp + n.exp], n.min, n.max);
    } else if (s_ed.k == Ed::Pct) {
        const int32_t x = clampI(s_ed.val + d * 5, s_ed.f == fBl ? (int)CFG_UI_BL_MIN : 0, 100);
        if (x != s_ed.val) {
            s_ed.val = x;
            put(s_ed.f, x);
        }
    } else {
        const int n = kOpt[s_ed.f - fRange].n;
        if (s_ed.f == fLms) {   /* its ends do not meet */
            s_ed.val = clampI(s_ed.val + d, 0, n - 1);
            return;
        }
        s_ed.val    = ((s_ed.val < 0 ? 0 : s_ed.val) + d % n + n) % n;
    }
}

PA_COLD void nextDigit()
{
    const Num    &n   = kNum[s_ed.f];
    const Val     v   = fmt(s_ed.f, s_ed.val);
    int           dec = 0;
    for (uint8_t i = 0; i < v.v.n; i++) {
        if (v.v.s[i] == '.') {
            dec = v.v.n - 1 - i;
        }
    }
    const int low = -dec - (s_ed.f == fI ? 3 : 0);
    s_ed.exp--;
    if (s_ed.exp < (n.lo > low ? n.lo : low)) {
        s_ed.exp = n.hi;
        const int32_t top = s_ed.val > kPow[n.e0 + n.exp] ? s_ed.val : kPow[n.e0 + n.exp];
        while (s_ed.exp > n.lo && kPow[s_ed.exp + n.exp] > top) {
            s_ed.exp--;
        }
    }
}

PA_COLD void armKey() { (void)send(kTrigArm, armed() ? 0u : 1u); }

/* ENTER, the knob push or a digit on a Setup row. */
PA_COLD void openRow(int digit)
{
    uint8_t       n;
    const Row    *r = rows(s_page, n);
    const uint8_t f = r[s_sel[s_page]].f;
    if (f == fTrig) {
        if (digit < 0) {
            armKey();
        }
    } else if (f >= fTrig) {
        if (digit < 0) {
            say("Read only");
        }
    } else if (isNum(f)) {
        startNum(f);
        if (digit >= 0) {
            startType();
            typeKey((uint8_t)digit);
        }
    } else if (digit < 0) {
        startOpt(f);
    }
}

PA_COLD void sweepKey()
{
    if (sweeping()) {
        (void)send(kSweep, 0u);
        return;
    }
    if (s_st.trip != 0u) {
        say("Clear the trip first");
        return;
    }
    putSweep();
    (void)send(kSweep, 1u);
}

PA_COLD void press(uint8_t k)
{
    if (k != kSide1) {
        s_sureMs = 0u;
    }
    if (k == kOutput) {
        return;   /* V5F acts on it itself */
    }
    if (k <= kSoft5) {
        cancel();
        if (isSet()) {
            s_setup = s_page = (uint8_t)(pSource + k);
        } else {
            s_page = k == kSoft5 ? s_setup : k;
        }
        return;
    }
    const bool digit = k == kDot || (k >= kDigit0 && k <= kDigit9);
    if (s_ed.k != Ed::None) {
        if (k == kEnter) {
            apply();
        } else if (s_page == pHome && k >= kSide1 && k <= kSide3) {
            const uint8_t f = k == kSide1 ? fV : fI;
            if (k == kSide3) {
                cancel();
            } else if (f != s_ed.f) {
                const bool lost = s_ed.k == Ed::Type ? s_ed.n != 0u : s_ed.val != s_ed.old;
                s_fld = f;
                startNum(f);
                if (lost) {
                    say(f == fI ? "Voltage not changed" : "Current not changed");
                }
            }
        } else if (k == kSide1) {
            apply();
        } else if (k == kSide2) {
            cancel();
        } else if (k == kPush) {
            if (s_ed.k == Ed::Step) {
                nextDigit();
            } else {
                apply();
            }
        } else if (k == kSide3) {
            cancel();
            s_page = pHome;
        } else if (isNum(s_ed.f) && (digit || k == kDel)) {
            if (s_ed.k == Ed::Step) {
                startType();
                if (digit) {
                    typeKey(k);
                }
            } else if (digit) {
                typeKey(k);
            } else if (s_ed.n != 0u) {
                s_ed.txt[--s_ed.n] = '\0';
            }
        }
        return;
    }
    if (s_st.trip != 0u && (k == kEnter || (k == kSide1 && (s_page == pHome || s_page == pLimits)))) {
        (void)send(kClearTrip, 0u);
        return;
    }
    if (isSet() && k == kSide3) {
        s_page = pHome;
        return;
    }
    if (k == kEnter && (s_page == pGraph || s_page == pStats)) {
        PanelData::live();
        return;
    }
    switch (s_page) {
    case pHome:
        if (k == kPush) {
            startNum(s_fld);
        } else if (digit) {
            startNum(s_fld);
            startType();
            typeKey(k);
        } else if (k == kSide1 || k == kSide2) {
            s_fld = k == kSide1 ? fV : fI;
            startNum(s_fld);
        } else if (k == kSide3) {
            s_zDown = true;   /* released: quick. Held: full, see tick() */
            s_zMs   = 0u;
        }
        break;
    case pGraph:
        if (k == kSide1) {
            s_tr = (uint8_t)((s_tr + 1u) & 3u);
        } else if (k == kSide2) {
            if (s_tr == 2u) {
                say("Voltage is always linear");
            } else {
                s_lin = !s_lin;
            }
        } else if (k == kSide3) {
            s_cur = (uint8_t)((s_cur + 1u) % 3u);
        } else if (k == kPush && s_cur != 0u) {
            s_cur = (uint8_t)(3u - s_cur);
        }
        break;
    case pStats:
        if (k == kSide1) {
            s_show = (uint8_t)((s_show + 1u) % 3u);
        } else if (k == kSide2) {
            s_time = (uint8_t)((s_time + 1u) & 3u);
        } else if (k == kSide3 && send(kResetTotals, 0u)) {
            PanelData::reset();
            event(evTotals);
        }
        break;
    case pLog:
        if (k == kSide1) {
            s_logF = !s_logF;
        } else if (k == kSide2) {
            s_logN = 0u;
        }
        if (k >= kSide1 && k <= kSide3) {
            s_top[pLog] = 0u;
        }
        break;
    case pSweep: {
        const uint8_t i = s_sel[pSweep];
        if (k == kSide1) {
            sweepKey();
        } else if (k != kSide2 && k != kDel && k != kPush && k != kEnter) {
            break;
        } else if (sweeping()) {
            say("Stop the sweep first");
        } else if (k == kSide2) {
            if (s_steps >= kSteps) {
                say("12 steps at most");
                break;
            }
            memmove(&s_step[i + 2], &s_step[i + 1], sizeof(Step) * (size_t)(s_steps - i - 1));
            s_step[i + 1] = {0u, 0u, s_step[i].mv, 1000u};
            s_steps++;
            moveSel(pSweep, 1, s_steps, 4);
            keepSweep();
        } else if (k == kDel) {
            if (s_steps > 1u) {
                memmove(&s_step[i], &s_step[i + 1], sizeof(Step) * (size_t)(s_steps - i - 1));
                s_steps--;
                keepSweep();
            }
            moveSel(pSweep, 0, s_steps, 4);
        } else {
            startOpt(fSwk);
        }
        break;
    }
    default:
        if (k == kPush || k == kEnter) {
            openRow(-1);
        } else if (digit) {
            openRow(k);
        } else if (s_page == pIo && k == kSide1) {
            armKey();
        } else if (s_page == pIo && k == kSide2) {
            if (send(kInputs, s_inp ? 0u : 1u)) {
                s_inp = !s_inp;
            }
        } else if (s_page == pSystem && k == kSide1) {
            if (s_sureMs == 0u) {
                s_sureMs = 3000u;
            } else {
                s_sureMs = 0u;
                if (send(kResetAll, 0u)) {
                    say("Settings reset");
                    event(evReset);
                }
            }
        }
        break;
    }
}

PA_COLD void knob(int d)
{
    s_sureMs = 0u;
    if (s_ed.k != Ed::None) {
        turn(d);
        return;
    }
    uint8_t n;
    switch (s_page) {
    case pHome:
        startNum(s_fld);
        turn(d);
        break;
    case pGraph:
        if (s_cur != 0u) {
            uint8_t &c = s_cur == 1u ? s_ca : s_cb;
            c          = (uint8_t)clampI(c + d, 0, 50);
        } else {
            s_win = (uint8_t)clampI(s_win + d, 0, 2);
        }
        break;
    case pStats: s_show = (uint8_t)((s_show + d % 3 + 3) % 3); break;
    case pLog: s_top[pLog] = (uint8_t)clampI(s_top[pLog] + d, 0, logCount() > 6 ? logCount() - 6 : 0); break;
    case pSweep: moveSel(pSweep, d, s_steps, 4); break;
    default:
        (void)rows(s_page, n);
        moveSel(s_page, d, n, s_page == pIo ? 4 : 6);
        break;
    }
}

/* ---- the display list ---- */

enum Kind : uint8_t { iFill = 0, iBox, iText, iDisc, iCurve, iDash };
enum Size : uint8_t { z23 = 0, z32, z54, zLab };   /* zLab: 23 px with 1 px between letters */

struct Item {
    int16_t  x, y, w, h;
    uint16_t c, c2;       /* box: border, fill */
    uint16_t txt;         /* text: offset in s_pool; curve: lane */
    uint8_t  kind, size;
};

constexpr uint16_t kItems = 170u, kPool = 1400u;
Item     s_item[kItems];
char     s_pool[kPool];
uint16_t s_n, s_pn;
bool     s_lost;
struct Was {
    uint32_t hash;
    int16_t  x, y, w, h;
};
Was      s_was[kItems];
uint16_t s_wasN;

const Fonts::Font &font(uint8_t z) { return z == z54 ? Fonts::kXL : z == z32 ? Fonts::kValue : z == zLab ? Fonts::kLabel : Fonts::kText; }
int baseOf(uint8_t z) { return z == z54 ? 48 : z == z32 ? 29 : 20; }   /* CSS top of the text to its baseline: 0.9 em */
int width(const char *s, uint8_t z) { return Gfx::numW(s, font(z)); }

Item *item(uint8_t kind, int x, int y, int w, int h, uint16_t c)
{
    if (s_n >= kItems) {
        s_lost = true;
        return nullptr;
    }
    Item &i = s_item[s_n++];
    i       = {(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, c, 0u, 0u, kind, 0u};
    return &i;
}

void fill(int x, int y, int w, int h, uint16_t c) { (void)item(iFill, x, y, w, h, c); }

void card(int x, int y, int w, int h, uint16_t border = kRule, uint16_t inside = kSurface)
{
    if (Item *i = item(iBox, x, y, w, h, border)) {
        i->c2 = inside;
    }
}

void disc(int x, int y, int d, uint16_t c) { (void)item(iDisc, x, y, d, d, c); }

/* Text with its baseline at base. Returns the x after it. */
int textAt(int x, int base, const char *s, uint8_t z, uint16_t c)
{
    const uint16_t len = (uint16_t)strlen(s);
    if (len == 0u) {
        return x;
    }
    if (s_pn + len + 1u > kPool) {
        s_lost = true;
        return x;
    }
    const Fonts::Font &f = font(z);
    const int          w = width(s, z);
    Item              *i = item(iText, x, base - f.asc, w, f.h, c);
    if (i != nullptr) {
        memcpy(&s_pool[s_pn], s, (size_t)len + 1u);
        i->txt  = s_pn;
        i->size = z;
        s_pn    = (uint16_t)(s_pn + len + 1u);
    }
    return x + w;
}

/* t, tr of the mockup: y = the CSS top. */
int  put(int x, int y, const char *s, uint8_t z = z23, uint16_t c = kText) { return textAt(x, y + baseOf(z), s, z, c); }
void putR(int r, int y, const char *s, uint8_t z = z23, uint16_t c = kText) { (void)textAt(r - width(s, z), y + baseOf(z), s, z, c); }
void putMid(int x, int w, int y, const char *s, uint8_t z = z23, uint16_t c = kText) { (void)textAt(x + (w - width(s, z) + 1) / 2, y + baseOf(z), s, z, c); }

/* A value with its unit, one character of it perhaps under the knob. */
struct Rich {
    Str<16>     a;
    char        hot[2];        /* the digit the knob changes, orange with a bar */
    Str<16>     b;
    const char *u;             /* unit, gray; nullptr none */
    bool        caret, all;    /* a typing mark after a; the whole text is under the knob */
    Rich() : hot{0, 0}, u(nullptr), caret(false), all(false) {}
};

int richW(const Rich &r, uint8_t zu, bool space)
{
    int w = width(r.a.s, z32) + width(r.b.s, z32) + (r.hot[0] != '\0' ? width(r.hot, z32) : 0) + (r.caret ? width("_", z32) : 0);
    if (r.u != nullptr) {
        w += (space ? width(" ", zu) : 0) + width(r.u, zu);
    }
    return w;
}

/* 32 px, x = left edge. */
void rich(int x, int y, const Rich &r, uint8_t zu, uint16_t c)
{
    const int base = y + baseOf(z32);
    const int x0   = x;
    x              = textAt(x, base, r.a.s, z32, r.all ? hot() : c);
    if (r.all) {
        fill(x0, y + 35, x - x0, 3, kAccent);
    }
    if (r.hot[0] != '\0') {
        const int x1 = textAt(x, base, r.hot, z32, hot());
        fill(x, y + 35, x1 - x, 3, kAccent);
        x = textAt(x1, base, r.b.s, z32, c);
    }
    if (r.caret) {
        x = textAt(x, base, "_", z32, kAccent);
    }
    if (r.u != nullptr) {
        (void)textAt(x + width(" ", zu), base, r.u, zu, kMuted);
    }
}
void richR(int right, int y, const Rich &r, uint8_t zu, uint16_t c) { rich(right - richW(r, zu, true), y, r, zu, c); }

/* A number field: its value, or what is being entered. */
Rich number(uint8_t f, int32_t x, bool editing)
{
    Rich r;
    if (!editing) {
        const Val v = fmt(f, x);
        r.a         = Str<16>(v.v.s);
        r.u         = v.u;
        return r;
    }
    const Val v = fmt(f, s_ed.val);
    r.u         = v.u;
    if (s_ed.k == Ed::Type) {
        r.a     = Str<16>(s_ed.txt);
        r.caret = typedDigits() < maxDigits(f);
        return r;
    }
    Str<16>   a(v.v.s);
    int       dot = a.n;
    for (int i = 0; i < a.n; i++) {
        dot = a.s[i] == '.' ? i : dot;
    }
    const int k = s_ed.exp + (f == fI ? 3 : 0);
    int       j = k >= 0 ? dot - 1 - k : dot - k;
    while (j < 0) {   /* a digit left of the number: zeros up to it */
        Str<16> z("0");
        z.add(a.s);
        a = z;
        j++;
    }
    j        = j < a.n ? j : a.n - 1;
    r.hot[0] = a.s[j];
    r.b      = Str<16>(&a.s[j + 1]);
    a.s[j]   = '\0';
    r.a      = Str<16>(a.s);
    return r;
}
Rich field(uint8_t f) { return number(f, get(f), s_ed.k != Ed::None && s_ed.f == f); }

/* ---- pieces ---- */

void label(int x, int y, const char *s, int q = -1)
{
    const bool dot = q >= 0 && !focused();
    if (dot) {
        fill(x, y + 6, 11, 11, qc((uint8_t)q));
    }
    (void)put(x + (dot ? 18 : 0), y, s, zLab, kMuted);
}

/* Status pill, 25 px high. right: x is its right edge. Returns its width. */
int pill(int x, int y, const char *s, bool right, uint16_t border, uint16_t inside, uint16_t c, bool dot = false, uint16_t dc = 0u)
{
    const int w = 14 + (dot ? 15 : 0) + width(s, z23);
    x           = right ? x - w : x;
    card(x, y, w, 25, border, inside);
    if (dot) {
        disc(x + 7, y + 8, 9, dc);
    }
    (void)put(x + 7 + (dot ? 15 : 0), y + 1, s, z23, c);
    return w;
}

enum KeyLook : uint8_t { kPlain = 0, kFull, kFaint };
void side(uint8_t i, const char *a, const char *b = "", KeyLook l = kPlain, int q = -1)
{
    static const int16_t kY[3] = {2, 99, 196}, kH[3] = {93, 93, 91};
    const bool           f = l == kFull, foc = focused();
    const int            y = kY[i], h = kH[i];
    card(388, y, 90, h, f ? kAccent : kRule, f ? (foc ? kRaised : kAccent) : kSurface);
    if (f && foc) {
        fill(389, y + h - 3, 88, 2, kAccent);
    }
    const uint16_t c  = f && !foc ? kGround : l == kFaint ? kDim : kText;
    const int      ty = b[0] != '\0' ? y + (h - 51) / 2 : y + (h - 23) / 2;
    putMid(388, 90, ty, a, z23, c);
    if (b[0] != '\0') {
        putMid(388, 90, ty + 28, b, z23, f && !foc ? kGround : q >= 0 ? qc((uint8_t)q) : kMuted);
    }
}

void tabs()
{
    static const char *const kMain[] = {"HOME", "GRAPH", "STATS", "LOG", "SETUP"}, *const kSet[] = {"SOURCE", "SWEEP", "LIMITS", "I/O", "SYSTEM"};
    const uint8_t            sel     = isSet() ? (uint8_t)(s_page - pSource) : s_page;
    for (uint8_t i = 0; i < 5u; i++) {
        const int  x = 2 + i * 96;
        const bool s = i == sel;
        card(x, 290, 92, 28, kRule, s ? kRaised : kSurface);
        if (s) {
            fill(x + 1, 315, 90, 2, kAccent);
        }
        putMid(x, 92, 293, (isSet() ? kSet : kMain)[i], z23, s ? kText : kMuted);
    }
}

void bar()
{
    if (s_msgMs != 0u || s_ed.k != Ed::None) {
        card(4, 1, 380, 25, kAccent, kRaised);
        if (s_msgMs != 0u) {
            Text t = s_msg;
            while (t.n != 0u && width(t.s, z23) > 364) {   /* a reason from the main core may be long */
                t.s[--t.n] = '\0';
            }
            (void)put(12, 2, t.s);
            return;
        }
        const int x = put(12, 2, s_ed.k == Ed::Type ? "Then press " : isNum(s_ed.f) ? kNum[s_ed.f].type : "Turn the knob, then ");
        (void)put(x, 2, "ENTER", z23, hot());
        return;
    }
    if (s_st.trip != 0u) {
        card(4, 1, 380, 25, kDanger, kDanger);
        (void)put(12, 2, faultName(s_st.trip));
        putR(376, 2, "ENTER clears");
        return;
    }
    if (((s_st.faultsHi >> (FAULT_DISTURBED - 32u)) & 1u) != 0u) {   /* the output key's light still says on or off */
        card(4, 1, 380, 25, kDanger, kDanger);
        (void)put(12, 2, "Disturbed. Power off for 30 s.");
        return;
    }
    const bool foc = focused();
    int left = 4;   /* right edge of what stands at the left */
    if (on()) {
        const char *const word = (s_st.flags & (kRec | kZeroed)) == (kRec | kZeroed) ? "ON" : "OUTPUT ON";   /* room for both */
        const int w = foc ? pill(4, 1, word, false, kOk, kGround, kText, true, kOk) : pill(4, 1, word, false, kAccent, kAccent, kGround);
        static const char *const kMode[] = {"", "CV", "CC", "CP", "SHORT"};
        const uint8_t            m       = s_st.mode < 5u ? s_st.mode : 0u;
        if ((s_st.flags & kOver) != 0u && !folded()) {
            left += w + 6;
            left += pill(left, 1, "OVER RANGE", false, kDanger, kRedTint, kDanger);
        } else if (m != 0u) {
            const bool     red  = m == kShort || folded() || (foc && m != kCv);
            const uint16_t c    = red ? kDanger : m == kCv ? (foc ? kMuted : kOk) : kAccent;
            const uint16_t fillC = red ? kRedTint : m == kCv ? (foc ? kGrayTint : kOkTint) : kAccTint;
            left += w + 6;
            left += pill(left, 1, folded() ? "FOLDED" : kMode[m], false, c, fillC, c);
        } else {
            left += w;
        }
    } else {
        left += pill(4, 1, (s_st.flags & kStarting) != 0u ? "STARTING" : "OUTPUT OFF", false, kRule, kGround, kMuted);
    }
    /* From the right: the input voltage always (owner 12-26), red when the unit cannot work from it. Then REC, ZERO and the
       temperature, each only where it fits. */
    int  right = 384;
    Text t("IN ");
    const uint32_t cv = (s_st.vinMv + 5u) / 10u;
    const bool known = (s_st.flags & kVinOk) != 0u;
    if (known) {
        t.num(cv, 2u).add(" V");
    } else {
        t.add("--");
    }
    const bool bad = !known || s_st.vinMv < CFG_SUPPLY_LOW_MV || s_st.vinMv > CFG_SUPPLY_HIGH_MV;
    right -= pill(right, 1, t.s, true, bad ? kDanger : kRule, bad ? kRedTint : kGround, bad ? kDanger : kText) + 6;
    const auto fits = [&](const char *w, bool dot) { return right - (14 + (dot ? 15 : 0) + width(w, z23)) >= left + 6; };
    if ((s_st.flags & kRec) != 0u && fits("REC", true)) {
        right -= pill(right, 1, "REC", true, kRule, kGround, kText, true, kDanger) + 6;
    }
    if ((s_st.flags & kZeroed) != 0u && fits("ZERO", false)) {
        right -= pill(right, 1, "ZERO", true, kRule, kGround, kText) + 6;
    }
    if (s_st.tempDc > -500 && s_st.tempDc < 2000) {
        Text c;
        const int32_t d = s_st.tempDc;
        if (d < 0) {
            c.add('-');
        }
        c.num((uint32_t)((d < 0 ? -d : d) + 5) / 10u).add(" " U_DEG "C");
        if (fits(c.s, false)) {
            (void)pill(right, 1, c.s, true, kRule, kGround, kMuted);
        }
    }
}

const Val kNoValue = [] { Val v; v.v = Str<16>("--"); v.u = ""; return v; }();

/* 1 LOW, 2 MID, 3 HIGH: the range the figures come from */
uint8_t rangeOf() { return (s_set.range & 3u) != 0u ? s_set.range & 3u : s_st.rangeNow & 3u; }

Val  value(uint8_t q, int64_t nano, uint8_t digits = 4u)
{
    static const PanelText::Unit kU[] = {PanelText::kA, PanelText::kV, PanelText::kW};
    if (nano == PanelData::kNone) {
        return kNoValue;
    }
    if (q != PanelData::kV && digits >= 4u && (s_set.range & 3u) > 1u) {   /* a fixed range: every figure is from it. AUTO: a mean may be from all three */
        return PanelText::ranged(nano, s_set.range & 3u, kU[q]);
    }
    if (q == PanelData::kI) {
        return digits >= 4u ? PanelText::reading(nano) : PanelText::current(nano, digits);   /* beside a lane or a cursor: three figures */
    }
    return q == PanelData::kV && nano >= 999500000 ? PanelText::volt((uint64_t)nano) : PanelText::eng(nano, digits, kU[q]);
}
Val charge() { return s_set.units != 0u ? PanelText::eng(divSigned(s_st.nC, 3600u), 4u, PanelText::kAh) : PanelText::eng(s_st.nC, 4u, PanelText::kC); }
Val energy() { return s_set.units != 0u ? PanelText::eng(divSigned(s_st.nJ, 3600u), 4u, PanelText::kWh) : PanelText::eng(s_st.nJ, 4u, PanelText::kJ); }

Text runTime()
{
    const uint32_t s = s_st.totalMs / 1000u, m = s / 60u;
    Text           t;
    if (m < 60u) {
        t.two(m).add(':').two(s % 60u);
    } else {
        t.num(m / 60u).add(" h ").two(m % 60u);
    }
    return t;
}

void tile(int x, int y, int h, const char *n, int q, const Val &v, const char *note = "")
{
    card(x, y, 188, h);
    label(x + 9, y + 8, n, q);
    putR(x + 180, y + 8, note, z23, kMuted);
    Rich r;
    r.a = v.v;
    r.u = v.u;
    rich(x + 9, y + 41, r, z32, q >= 0 ? qc((uint8_t)q) : kText);
}


/* ---- Home ---- */

void readout(int y, const char *n, uint8_t q, const Val &v, const char *l2, uint8_t f)
{
    const bool sel = (s_ed.k != Ed::None ? s_ed.f : s_fld) == f;
    card(4, y, 380, 84, sel ? kAccent : kRule);
    label(13, y + 7, n, q);
    const int x = put(11, y + 30, v.v.s, z54, qc(q));
    if (x + 9 + width(v.u, z32) < 238) {
        (void)put(x + 9, y + 49, v.u, z32, kMuted);
    } else {   /* "999.999 mA": the small unit stays left of the line */
        (void)put(x + 4, y + 56, v.u, z23, kMuted);
    }
    fill(241, y + 9, 1, 66, kRule);
    label(252, y + 14, l2);
    rich(252, y + 42, field(f), z23, kText);
}

void home()
{
    const bool vOk = s_dispOk && (s_st.flags & kVoltOk) != 0u, iOk = s_dispOk && s_disp.i.mean != PanelData::kNone;
    Val        v = PanelText::volt((uint64_t)s_disp.v.mean), i = PanelText::ranged(iOk ? s_disp.i.mean : 0, rangeOf(), PanelText::kA);
    if (!vOk) {
        v.v = Str<16>("-.----");
    }
    if (!iOk) {
        i.v = Str<16>("-.--");
    }
    readout(28, "VOLTAGE", PanelData::kV, v, "SET", fV);
    readout(116, "CURRENT", PanelData::kI, i, s_set.atLimit == 1u ? "FOLD AT" : s_set.atLimit == 2u ? "OFF AT" : "LIMIT", fI);
    static const char *const kRn[] = {"AUTO", "LOW", "MID", "HIGH"};
    const uint8_t            set   = s_set.range & 3u;
    const uint16_t           c     = qc(PanelData::kI);
    if (focused()) {
        (void)pill(236, 120, kRn[set != 0u ? set : s_st.rangeNow & 3u], true, set != 0u ? kMuted : kRule, set != 0u ? kSurface : kRule, kText);
    } else {
        (void)pill(236, 120, kRn[set != 0u ? set : s_st.rangeNow & 3u], true, c, set != 0u ? kSurface : c, set != 0u ? c : kGround);
    }
    tile(4, 204, 82, "POWER", PanelData::kP, vOk && iOk ? PanelText::ranged(s_disp.p.mean, rangeOf(), PanelText::kW) : kNoValue);
    tile(196, 204, 82, "ENERGY", -1, energy(), runTime().s);
    const bool ed = s_ed.k != Ed::None;
    if (s_st.trip != 0u && !ed) {
        side(0, "CLEAR", "TRIP", kFull);
    } else {
        side(0, "SET V", "", ed && s_ed.f == fV ? kFull : kPlain);
    }
    side(1, "SET I", "", ed && s_ed.f == fI ? kFull : kPlain);
    side(2, ed ? "CANCEL" : "ZERO");
}

/* ---- curves: per column the rows a line covers, in 1/16 px ---- */

constexpr int kCols = 288;
struct Curve {
    int16_t  x0;                  /* first column */
    int16_t  n;
    uint16_t a[kCols], b[kCols];  /* top and bottom, b 0 = nothing here */
};
Curve s_curve[3];
Curve s_new;                                          /* the one being made */
struct Box { int16_t x0, y0, x1, y1; } s_box[3] = {{1, 0, 0, 0}, {1, 0, 0, 0}, {1, 0, 0, 0}};   /* what changed in each and is not marked, x1 < x0: nothing */

void curveBegin(int x0, int x1)
{
    Curve &c = s_new;
    c.x0     = (int16_t)x0;
    c.n      = (int16_t)(x1 - x0 + 1);
    memset(c.a, 0, sizeof(c.a));
    memset(c.b, 0, sizeof(c.b));
}

void cover(int x, int a, int b)
{
    Curve    &c = s_new;
    const int k = x - c.x0;
    if (k < 0 || k >= c.n) {
        return;
    }
    a = a < 1 ? 1 : a;
    if (c.b[k] == 0u) {
        c.a[k] = (uint16_t)a;
        c.b[k] = (uint16_t)b;
    } else {
        c.a[k] = (uint16_t)(a < c.a[k] ? a : c.a[k]);
        c.b[k] = (uint16_t)(b > c.b[k] ? b : c.b[k]);
    }
}

/* A line of thickness 2 * half, all in 1/16 px. */
void seg(int x0, int y0, int x1, int y1, int half)
{
    if (x0 == x1) {
        const int a = (y0 < y1 ? y0 : y1), b = y0 < y1 ? y1 : y0;
        for (int x = (x0 >> 4) - 1; x <= (x0 >> 4) + (half > 16 ? 1 : 0); x++) {
            cover(x, a, b);
        }
        return;
    }
    const int dx = x1 - x0, dy = y1 - y0;
    for (int x = x0, y = y0; x < x1;) {   /* to the end of this column */
        const int n = (x | 15) + 1 < x1 ? (x | 15) + 1 : x1, q = y0 + dy * (n - x0) / dx;
        cover(x >> 4, (y < q ? y : q) - half, (y < q ? q : y) + half);
        x = n;
        y = q;
    }
}

/* The new curve in place of lane l's, and the box of the columns that differ. */
void take(uint8_t l)
{
    Curve &c = s_curve[l], &n = s_new;
    int    x0 = 0, x1 = -1, y0 = INT16_MAX, y1 = 0;
    for (int k = 0; k < kCols; k++) {
        if (c.a[k] == n.a[k] && c.b[k] == n.b[k]) {
            continue;
        }
        x0 = x1 < 0 ? k : x0;
        x1 = k;
        const Curve *const kBoth[] = {&c, &n};
        for (const Curve *p : kBoth) {
            if (p->b[k] != 0u) {
                y0 = p->a[k] < y0 ? p->a[k] : y0;
                y1 = p->b[k] > y1 ? p->b[k] : y1;
            }
        }
    }
    c = n;
    if (x1 < 0) {
        return;
    }
    Box       &b = s_box[l];
    const Box  d = {(int16_t)(n.x0 + x0), (int16_t)(y0 >> 4), (int16_t)(n.x0 + x1), (int16_t)(y1 >> 4)};
    if (b.x1 < b.x0) {
        b = d;
    } else {   /* not marked yet: both */
        b = {d.x0 < b.x0 ? d.x0 : b.x0, d.y0 < b.y0 ? d.y0 : b.y0, d.x1 > b.x1 ? d.x1 : b.x1, d.y1 > b.y1 ? d.y1 : b.y1};
    }
}

void curve(uint8_t l, int y0, int y1, uint16_t c)
{
    if (Item *i = item(iCurve, s_curve[l].x0, y0 - 2, s_curve[l].n, y1 - y0 + 4, c)) {
        i->txt = l;
    }
}

/* ---- Graph ---- */

/* log2(1 + f / 32768) in 1/256 */
int32_t lgBow(uint32_t f)
{
    const uint32_t k = f * (32768u - f) / 32768u;      /* the bow over the straight line */
    return (int32_t)((f + k * 11u / 32u + 64u) / 128u);
}

/* log2(x) in 1/256, x >= 1 */
int32_t lg2(uint64_t x)
{
    int e = 0;
    while (x >= 0x10000u) {
        x >>= 1;
        e++;
    }
    uint32_t m = (uint32_t)x;
    while (m < 0x8000u) {
        m <<= 1;
        e--;
    }
    return (e + 15) * 256 + lgBow(m - 0x8000u);
}

/* 1, 2 or 5 times a power of ten, 2 % over the highest value, nano-units. Current: from CFG_UI_I_TOP_NA */
uint64_t niceTop(uint64_t mx, bool amp)
{
    if (amp && CFG_UI_I_TOP_NA * 50u >= mx * 51u) {
        return CFG_UI_I_TOP_NA;
    }
    uint64_t x = amp ? 100u : 1000u;
    for (uint8_t k = 0; k < 27u; k++) {
        if (x * 50u >= mx * 51u) {
            break;
        }
        x = k % 3u == 1u ? divSmall(x * 5u, 2u) : x * 2u;
    }
    return x;
}

struct Axis {
    uint8_t  q;
    bool     log;
    uint64_t top;        /* linear: the full scale */
    int      y0, y1;     /* px */
    uint8_t  sh;         /* linear: top >> sh is under 2^18 */
};

struct Lane {            /* as drawn last */
    Axis    a;
    int16_t x0, x1;
} s_lane[3];

constexpr int32_t kLogSpan = 5103;   /* six decades */
int32_t logLo(const Axis &a) { return a.q == PanelData::kP ? 3402 : 2551; }   /* 10 uW or 1 uA */

int yOf(const Axis &a, int64_t nano)   /* 1/16 px. The scales start at 0: under it is the bottom line */
{
    uint64_t  x = nano > 0 ? (uint64_t)nano : 0u;
    const int h = (a.y1 - a.y0) * 16;
    int       d;
    if (a.log) {
        d = (lg2(x != 0u ? x : 1u) - logLo(a)) * h / kLogSpan;
    } else {
        const uint32_t t = (uint32_t)(a.top >> a.sh);
        x >>= a.sh;
        d = (int)((x > t ? t : (uint32_t)x) * (uint32_t)h / t);
    }
    return a.y1 * 16 - clampI(d, 0, h);
}

/* The same for a packed value of the 1 ms steps: 32 bits only, 1200 of them in every frame. */
int yFine(const Axis &a, uint16_t x)
{
    const int e = (x >> PanelData::kFineBits) - 1, h = (a.y1 - a.y0) * 16;
    if (e < 0 || e > 30) {   /* small, or under 0 */
        return yOf(a, PanelData::wide(x));
    }
    const uint32_t m = (x & ((1u << PanelData::kFineBits) - 1u)) | (1u << PanelData::kFineBits);   /* the value is m << e */
    int            d;
    if (a.log) {
        d = ((e + PanelData::kFineBits) * 256 + lgBow((m << (15u - PanelData::kFineBits)) - 0x8000u) - logLo(a)) * h / kLogSpan;
    } else {
        const uint32_t t = (uint32_t)(a.top >> a.sh);
        const int      n = e - a.sh;
        const uint32_t v = n > 8 ? t : n >= 0 ? m << n : n > -16 ? m >> -n : 0u;
        d                = (int)((v > t ? t : v) * (uint32_t)h / t);
    }
    return a.y1 * 16 - clampI(d, 0, h);
}

/* The 10 s graph is drawn from the 1 ms steps while they come. */
bool steps() { return s_win == 0u && s_quiet < CFG_UI_STEP_OFF_MS; }

Axis axis(uint8_t q, int y0, int y1)
{
    Axis    a  = {q, q != PanelData::kV && !s_lin, 0u, y0, y1, 0u};
    int64_t mx = 0;
    if (steps()) {
        mx = PanelData::fineTop((PanelData::Q)q);
    } else {
        for (uint16_t k = 0; k < PanelData::have(s_win); k++) {
            const int64_t x = PanelData::nano(PanelData::at(s_win, k), (PanelData::Q)q, 2u);
            mx              = x > mx ? x : mx;
        }
    }
    a.top = niceTop((uint64_t)mx, q == PanelData::kI);
    while ((a.top >> a.sh) >= (1u << 18)) {
        a.sh++;
    }
    return a;
}

/* The 10 s window from the 1 ms steps: every point where its time puts it, to 1/16 px, so the line moves with every frame. */
void traceSteps(const Axis &a, int x0, int x1)
{
    int       lastX = -1, lastY = 0;
    const int w = (x1 - x0) * 16, h = PanelData::fineHave();
    for (int k = 0; k < h; k++) {
        const uint32_t ago = PanelData::fineAgo((uint16_t)k);
        uint16_t       lo, hi;
        if (ago > CFG_UI_FINE_N * CFG_UI_FINE_MS || !PanelData::fine((uint16_t)k, (PanelData::Q)a.q, lo, hi)) {
            lastX = -1;   /* too old, or a gap */
            continue;
        }
        const int x = x1 * 16 - (int)(ago * (uint32_t)w / (CFG_UI_FINE_N * CFG_UI_FINE_MS)), yl = yFine(a, lo), yh = hi == lo ? yl : yFine(a, hi);
        if (lastX >= 0) {
            seg(lastX, lastY, x, yl, 13);
        }
        seg(x, yl, x, yh - 8, 13);
        lastX = x;
        lastY = yl;
    }
}

/* The curve of one quantity: through the lowest value of every column, and up to the highest. */
void trace(uint8_t l, const Axis &a, int x0, int x1)
{
    s_lane[l] = {a, (int16_t)x0, (int16_t)x1};
    curveBegin(x0, x1);
    if (steps()) {
        traceSteps(a, x0, x1);
        take(l);
        return;
    }
    const int n = PanelData::points(s_win), h = PanelData::have(s_win), w = x1 - x0;
    int       px = -1, lastX = -1, lastY = 0;
    int64_t   lo = 0, hi = 0;
    for (int k = 0; k <= h; k++) {
        int x = -2;
        if (k < h && PanelData::nano(PanelData::at(s_win, (uint16_t)k), (PanelData::Q)a.q, 2u) != PanelData::kNone) {   /* no current: a gap */
            x = x0 + ((2 * (n - h + k) + 1) * w + n) / (2 * n);
        }
        if (x != px && px >= 0) {   /* the column before is complete */
            const int yl = yOf(a, lo), yh = yOf(a, hi);
            if (lastX >= 0) {
                seg(lastX * 16, lastY, px * 16, yl, 13);
            }
            seg(px * 16, yl, px * 16, yh - 8, 13);
            lastX = px;
            lastY = yl;
        }
        if (x == -2) {
            px = lastX = -1;
            continue;
        }
        const PanelData::Point &p = PanelData::at(s_win, (uint16_t)k);
        const int64_t           a1 = PanelData::nano(p, (PanelData::Q)a.q, 1u), a2 = PanelData::nano(p, (PanelData::Q)a.q, 2u);
        if (x != px) {
            px = x;
            lo = a1;
            hi = a2;
        } else {
            lo = a1 < lo ? a1 : lo;
            hi = a2 > hi ? a2 : hi;
        }
    }
    take(l);
}

int64_t windowMean(uint8_t q)
{
    const uint16_t h = PanelData::have(s_win);
    int64_t        s = 0;
    uint32_t       n = 0u;
    for (uint16_t k = 0; k < h; k++) {
        const int64_t x = PanelData::nano(PanelData::at(s_win, k), (PanelData::Q)q, 0u);
        s += x != PanelData::kNone ? x : 0;
        n += x != PanelData::kNone ? 1u : 0u;
    }
    return n != 0u ? PanelText::mean(s, n) : PanelData::kNone;
}

/* The highest value at a cursor; false: nothing was measured there. */
bool atCursor(uint8_t place, uint8_t q, int64_t &x)
{
    const int n = PanelData::points(s_win), h = PanelData::have(s_win), k = (place * (n - 1) + 25) / 50 - (n - h);
    if (k < 0 || k >= h) {
        return false;
    }
    x = PanelData::nano(PanelData::at(s_win, (uint16_t)k), (PanelData::Q)q, 2u);
    return x != PanelData::kNone;
}

Text join(const Val &v)
{
    Text t(v.v.s);
    return t.add(' ').add(v.u);
}

/* Beside the three lanes: three figures, volts with three places under 10 V. */
Text brief(uint8_t q, int64_t x)
{
    if (q == PanelData::kV && x >= 999500000) {
        Text t;
        if (x < 10000000000ll) {
            t.num(PanelText::roundDiv10((uint64_t)x, 6u), 3u);
        } else {
            t.num(PanelText::roundDiv10((uint64_t)x, 7u), 2u);
        }
        return t.add(" V");
    }
    return join(value(q, x, 3u));
}

Text apart()
{
    static const uint16_t kW[] = {10u, 60u, 600u};
    const uint32_t        d    = (uint32_t)(s_ca > s_cb ? s_ca - s_cb : s_cb - s_ca) * kW[s_win] * 2u;   /* 1/100 s */
    Text                  t;
    if (d < 1000u) {
        t.num(d, 2u).add(" s");
    } else if (d < 10000u) {
        t.num((d + 5u) / 10u, 1u).add(" s");
    } else {
        t.num((d + 300u) / 600u, 1u).add(" min");
    }
    return t;
}

const char *const kSpan[] = {"-10 s", "-60 s", "-10 min"}, *const kHalf[] = {"-5 s", "-30 s", "-5 min"};
/* The page shows "-1 min" for the 60 s window, as the mockup does. */
const char *spanName() { return s_win == 1u ? "-1 min" : kSpan[s_win]; }

void grid(int x0, int x1, int y0, int y1, uint8_t rowsN)
{
    for (uint8_t i = 0; i <= rowsN; i++) {
        fill(x0, y0 + i * (y1 - y0) / rowsN, x1 - x0, 1, kRule);
    }
    for (uint8_t i = 0; i <= 5u; i++) {
        fill(x0 + i * (x1 - x0) / 5, y0, 1, y1 - y0, kRule);
    }
}

void cursors(int x0, int x1, int y0, int y1)
{
    const int xa = x0 + s_ca * (x1 - x0) / 50, xb = x0 + s_cb * (x1 - x0) / 50;
    if (s_cur == 2u) {
        (void)item(iDash, xb - 1, y0, 2, y1 - y0, kAccent);
        fill(xa, y0, 1, y1 - y0, kText);
    } else {
        (void)item(iDash, xb, y0, 1, y1 - y0, kText);
        fill(xa - 1, y0, 2, y1 - y0, kAccent);
    }
}

const char *const kCurN[] = {"OFF", "A", "B"};

/* Where the trigger came, and the time line under the graph. */
void trigLine(int x0, int x1, int y0, int y1)
{
    const int k = PanelData::mark(s_win), n = PanelData::points(s_win);
    if (k >= 0) {
        fill(x0 + ((2 * k + 1) * (x1 - x0) + n) / (2 * n), y0, 1, y1 - y0, kAccent);
    }
}

void timeLine(int x0, int x1, const char *mid)
{
    const bool h = PanelData::held(s_win);
    (void)put(x0, 259, spanName(), z23, kMuted);
    putMid((x0 + x1) / 2 - 50, 100, 259, h ? "ENTER: live" : mid, z23, kMuted);
    putR(x1, 259, h ? "HELD" : "0 s", z23, h ? hot() : kMuted);
}

void graph3()
{
    constexpr int            X0 = 106, X1 = 376;
    static const char *const kNoData = "-";
    card(4, 28, 380, 258);
    for (uint8_t l = 0; l < 3u; l++) {
        const uint8_t q  = l;
        const int     y0 = 33 + l * 75, y1 = y0 + 68;
        const Axis    a = axis(q, y0, y1);
        grid(X0, X1, y0, y1, 2);
        trigLine(X0, X1, y0, y1);
        trace(l, a, X0, X1);
        curve(l, y0, y1, qc(q));
        int64_t x = 0;
        if (s_cur != 0u) {
            const uint8_t c0 = s_cur == 1u ? s_ca : s_cb, c1 = s_cur == 1u ? s_cb : s_ca;
            putR(X0 - 6, y0 + 5, atCursor(c0, q, x) ? brief(q, x).s : kNoData, z23, qc(q));
            putR(X0 - 6, y0 + 38, atCursor(c1, q, x) ? brief(q, x).s : kNoData, z23, kMuted);
        } else {
            putR(X0 - 6, y0 + 5, brief(q, windowMean(q)).s, z23, qc(q));
            Text sc;
            if (a.log) {
                sc.add(q == PanelData::kP ? "10 W" : "1 A");
            } else {
                static const PanelText::Unit kU[] = {PanelText::kA, PanelText::kV, PanelText::kW};
                Val                          v    = q == PanelData::kI ? PanelText::current((int64_t)a.top, 3u) : PanelText::eng((int64_t)a.top, 3u, kU[q]);
                PanelText::strip(v.v);
                sc = join(v);
            }
            putR(X0 - 6, y0 + 38, sc.s, z23, kMuted);
            putR(X0 - 6 - width(sc.s, z23), y0 + 38, "/ ", z23, kDim);
        }
    }
    if (s_cur != 0u) {
        cursors(X0, X1, 33, 251);
        const int x = put(13, 259, s_cur == 1u ? "A" : "B", z23, kAccent);
        (void)put(x, 259, s_cur == 1u ? " over B" : " over A", z23, kMuted);
        putR(376, 259, apart().add(" apart").s);
    } else {
        (void)put(13, 259, "Avg", z23, kMuted);
        timeLine(X0, X1, "");
    }
    side(0, "TRACE", "ALL");
    side(1, "SCALE", s_lin ? "LIN" : "LOG");
    side(2, "CURSOR", kCurN[s_cur], s_cur != 0u ? kFull : kPlain);
}

void graph1()
{
    constexpr int            X0 = 86, X1 = 372, Y0 = 68, Y1 = 242;
    const uint8_t            q  = (uint8_t)(s_tr - 1u);
    static const char *const kName[] = {"CURRENT", "VOLTAGE", "POWER"}, *const kLetter[] = {"I", "V", "P"};
    const uint16_t           c  = qc(q);
    const Axis               a  = axis(q, Y0, Y1);
    card(4, 28, 380, 258);
    label(13, 33, kName[q], q);
    if (s_cur != 0u) {
        putR(376, 33, spanName() + 1);
    } else {
        const Text t = join(value(q, windowMean(q)));
        putR(376, 33, t.s);
        putR(376 - width(t.s, z23), 33, "Avg ", z23, kMuted);
    }
    grid(X0, X1, Y0, Y1, 6);
    trace(0, a, X0, X1);
    curve(0, Y0, Y1, c);
    if (s_cur != 0u) {
        cursors(X0, X1, Y0, Y1);
    }
    for (uint8_t i = 0; i <= 6u; i = (uint8_t)(i + 2u)) {
        Text t;
        if (a.log) {
            static const char *const kI6[] = {"1 A", "10 mA", "100 " U_MICRO "A", "1 " U_MICRO "A"},
                              *const kP6[] = {"10 W", "100 mW", "1 mW", "10 " U_MICRO "W"};
            t.add((q == PanelData::kP ? kP6 : kI6)[i / 2u]);
        } else {
            static const PanelText::Unit kU[] = {PanelText::kA, PanelText::kV, PanelText::kW};
            const int64_t                at   = (int64_t)divSmall(a.top * (6u - i) + 3u, 6u);
            Val                          v    = q == PanelData::kI && a.top < 10000u ? PanelText::current(at, 3u) : PanelText::eng(at, 2u, kU[q]);
            PanelText::strip(v.v);
            if (width(v.v.s, z23) + width(v.u, z23) > 68) {   /* "667 mW": a narrow gap, or it leaves the screen */
                const int y = Y0 - 12 + i * (Y1 - Y0) / 6, r = X0 - 3;
                putR(r, y, v.u, z23, kMuted);
                putR(r - width(v.u, z23) - 3, y, v.v.s, z23, kMuted);
                continue;
            }
            t = join(v);
        }
        const int w = width(t.s, z23);   /* "100 mW" would begin a pixel too far left */
        (void)put(w > X0 - 7 ? 2 : X0 - 5 - w, Y0 - 12 + i * (Y1 - Y0) / 6, t.s, z23, kMuted);
    }
    if (s_cur != 0u) {
        const int      xa = X0 + s_ca * (X1 - X0) / 50, xb = X0 + s_cb * (X1 - X0) / 50, gap = xa > xb ? xa - xb : xb - xa;
        const uint16_t ca = s_cur == 1u ? kAccent : kText, cb = s_cur == 2u ? kAccent : kText;
        const auto     name = [](int x, const char *s, uint16_t cc) {
            if (x > 348) {
                putR(x - 5, 70, s, z23, cc);
            } else {
                (void)put(x + 5, 70, s, z23, cc);
            }
        };
        if (gap >= 22 || s_cur == 1u) {
            name(xa, "A", ca);
        }
        if (gap >= 22 || s_cur == 2u) {
            name(xb, "B", cb);
        }
        int64_t x = 0;
        int      p = put(13, 259, "A ", z23, s_cur == 1u ? kAccent : kMuted);
        (void)put(p, 259, atCursor(s_ca, q, x) ? join(value(q, x, 3u)).s : "-");
        p = put(140, 259, "B ", z23, s_cur == 2u ? kAccent : kMuted);
        (void)put(p, 259, atCursor(s_cb, q, x) ? join(value(q, x, 3u)).s : "-");
        putR(376, 259, apart().s);
    } else {
        timeLine(X0, X1, kHalf[s_win]);
    }
    side(0, "TRACE", kLetter[q], kPlain, q);
    side(1, "SCALE", a.log ? "LOG" : "LIN", q == PanelData::kV ? kFaint : kPlain);
    side(2, "CURSOR", kCurN[s_cur], s_cur != 0u ? kFull : kPlain);
}

/* ---- Stats, Log ---- */

void stats()
{
    static const char *const kLetter[] = {"I", "V", "P"}, *const kT[] = {"1 s", "10 s", "60 s", "RUN"};
    const uint8_t            q = s_show;
    const PanelData::Stat    s = PanelData::stat(s_time, (PanelData::Q)q);
    const bool               held = s_time < 3u && PanelData::held(s_time == 2u ? 1u : 0u);   /* where PanelData::stat takes it from */
    tile(4, 28, 84, "AVG", q, value(q, s.mean), held ? "HELD" : "");
    tile(196, 28, 84, "MIN", q, value(q, s.lo));
    tile(4, 116, 84, "MAX", q, value(q, s.hi));
    tile(196, 116, 84, "P-P", q, value(q, s.hi == PanelData::kNone ? s.hi : s.hi - s.lo));
    tile(4, 204, 82, "CHARGE", -1, charge());
    tile(196, 204, 82, "ENERGY", -1, energy(), runTime().s);
    side(0, "SHOW", kLetter[q], kPlain, q);
    side(1, "TIME", kT[s_time]);
    side(2, "RESET");
}

void scroll(int n, int vis, int top)
{
    if (n > vis) {
        fill(381, 28, 3, 256, kRule);
        fill(381, 28 + 256 * top / n, 3, 256 * vis / n, kMuted);
    }
}

void logs()
{
    card(4, 28, 374, 258);
    const int n = logCount(), top = clampI(s_top[pLog], 0, n > 6 ? n - 6 : 0);
    for (int i = 0; i < 6 && top + i < n; i++) {
        const Entry &e = *logAt(top + i);
        const int    y = 28 + i * 43;
        if (i != 0) {
            fill(5, y, 372, 1, kRule);
        }
        Text t;
        t.two(e.t / 3600u % 100u).add(':').two(e.t / 60u % 60u).add(':').two(e.t % 60u);
        (void)put(13, y + 10, t.s, z23, kMuted);
        static const char *const kEv[] = {"Started", "Output on", "Output off", "Trip cleared", "Current zeroed", "Totals reset", "Sweep started", "Sweep done", "Settings reset", "Trigger armed", "Trigger off"};
        const uint16_t           c     = e.ev == evFault ? kDanger : e.ev == evOn ? kOk : e.ev <= evOff || focused() ? kMuted : kBlue;
        disc(118, y + 17, 10, c);
        if (e.ev == evTrig) {
            t = Text("Triggered on ");
            (void)put(139, y + 10, t.add(kSrcN[e.code & 7u]).s);
        } else {
            (void)put(139, y + 10, e.ev == evFault ? faultName(e.code) : kEv[e.ev]);
        }
    }
    if (n == 0) {
        putMid(4, 374, 145, "No events", z23, kMuted);
    }
    scroll(n, 6, top);
    side(0, "FILTER", s_logF ? "FAULTS" : "ALL");
    side(1, "CLEAR");
    side(2, "TOP", "", top == 0 ? kFaint : kPlain);
}

/* ---- Setup ---- */

void setupRows(uint8_t p, int y0, int vis)
{
    uint8_t    n;
    const Row *L = rows(p, n);
    moveSel(p, 0, n, vis);
    const int top = s_top[p], w = n > vis ? 374 : 380;
    for (int i = 0; i < vis && top + i < n; i++) {
        const Row &r   = L[top + i];
        const int  y   = y0 + i * 43;
        const bool sel = top + i == s_sel[p], ed = s_ed.k != Ed::None && (s_ed.f == r.f || (r.f == fAtl && s_ed.f == fLms)), last = r.f == fLast;
        Rich       v, d;   /* d: the delay beside Turn off */
        uint16_t   c = kText;
        uint8_t code = 0u;   /* the limits carry a state pill */
        if (p == pLimits) {
            code = r.f == fOvp ? (uint8_t)FAULT_OVP : r.f == fI ? (uint8_t)(s_st.trip == FAULT_LIMIT_OFF ? FAULT_LIMIT_OFF : FAULT_ILIM_TRIP) : r.f == fVin ? (uint8_t)FAULT_SUPPLY_DROP
                 : r.f == fLdo ? 255u : 0u;
        }
        int right = code != 0u ? 298 : w - 6;
        if (isNum(r.f)) {
            v = field(r.f);
        } else if (r.f == fAtl) {
            const bool    ms = ed && s_ed.f == fLms;
            const int32_t x  = ed && !ms ? s_ed.val : s_set.atLimit;
            v.a   = Str<16>(kAtlN[x < 3 ? x : 0]);
            v.all = ed && !ms;
            if (x == 2) {   /* its delay beside it */
                const uint32_t t = lmsOf((uint8_t)(ms ? s_ed.val : get(fLms)));
                d.a.num(t < 1000u ? t : t / 1000u);
                d.u   = t < 1000u ? "ms" : "s";
                d.all = ms;
            }
        } else if (isPct(r.f)) {
            v.a.num((uint32_t)get(r.f));
            v.u   = "%";
            v.all = ed;
        } else if (r.f < fTrig) {
            const int32_t x = ed ? s_ed.val : get(r.f);
            const Opt    &o = kOpt[r.f - fRange];
            if (x >= 0 && x < o.n) {
                v.a = Str<16>(o.name[x]);
                c   = o.name == kOnOff ? (x != 0 ? hot() : kText) : strcmp(o.name[x], "Auto") == 0 ? hot() : kText;
            } else if (r.f == fFan) {
                v.a.num(s_set.fan).add(" %");
            } else {
                v.a = Str<16>("Custom");
            }
            v.all = ed;
        } else if (r.f == fTrig) {
            v.a = Str<16>(armed() ? "Armed" : PanelData::mark(0) >= 0 ? "Triggered" : "Off");
            c   = armed() ? hot() : kText;
        } else if (r.f == fVin) {
            if ((s_st.flags & kVinOk) != 0u) {
                v.a.num((s_st.vinMv + 50u) / 100u, 1u).add(" V");
            } else {
                v.a = Str<16>("-");
            }
        } else if (r.f == fNet) {
            if (s_st.ip != 0u) {
                v.a.num(s_st.ip >> 24).add('.').num((s_st.ip >> 16) & 255u).add('.').num((s_st.ip >> 8) & 255u).add('.').num(s_st.ip & 255u);
            } else {
                v.a = Str<16>("Off");
            }
        } else if (r.f == fFw) {
            v.a = s_ver;
        }
        card(4, y, w, 41, sel ? kAccent : kRule, sel ? kRaised : kSurface);
        (void)put(13, y + 9, r.name, z23, last && s_last.n != 0u && !focused() ? kDanger : sel ? kText : kMuted);
        if (last) {
            putR(right, y + 9, s_last.n != 0u ? s_last.s : "None");
        } else {
            if (d.u != nullptr) {
                richR(right, y + 5, d, z32, kText);
                right -= richW(d, z32, true) + 14;
            }
            richR(right, y + 5, v, z32, c);
        }
        if (code != 0u) {
            const bool     bad = s_st.trip == code;
            const uint16_t pc  = bad ? kDanger : focused() ? kMuted : kOk;
            card(308, y + 7, 68, 27, pc, sel ? kRaised : kSurface);
            putMid(308, 68, y + 9, bad ? "TRIP" : "OK", z23, pc);
        }
        if (isPct(r.f) && p == pSystem) {
            const int x = 7 * get(r.f) / 5;
            fill(136, y + 16, 140, 9, kRule);
            fill(136, y + 16, x, 9, focused() ? kMuted : kAccent);
            card(132 + x, y + 11, 8, 19, kText, kText);
        }
    }
    scroll(n, vis, top);
}

/* Setup's side keys: EDIT and CANCEL unless the page has its own. */
void setupKeys(const char *a = nullptr, const char *a2 = "", KeyLook al = kPlain, const char *b = nullptr, const char *b2 = "", KeyLook bl = kPlain)
{
    if (s_ed.k != Ed::None) {
        side(0, "APPLY", "ENTER", kFull);
        side(1, "CANCEL");
    } else {
        side(0, a != nullptr ? a : "EDIT", a2, a != nullptr ? al : kPlain);
        side(1, b != nullptr ? b : "CANCEL", b2, b != nullptr ? bl : kFaint);
    }
    side(2, "HOME");
}

/* Where the bar stands: the main core's time at its last snapshot and the clock since. */
int sweepX()
{
    const uint32_t t = s_st.sweepMs + s_swAge;
    return (int)((t < s_swTot ? t : s_swTot) * 270u / (s_swTot != 0u ? s_swTot : 1u));
}

void sweep()
{
    moveSel(pSweep, 0, s_steps, 4);
    const uint8_t sel = s_sel[pSweep], top = s_top[pSweep];
    const bool    run = sweeping();
    uint32_t      tot = 0u, hi = 1000u;
    int           now = -1;
    for (uint8_t i = 0; i < s_steps; i++) {
        if (run && s_st.sweepMs >= tot && s_st.sweepMs < tot + s_step[i].ms) {
            now = i;
        }
        tot += s_step[i].ms;
        hi = s_step[i].mv > hi ? s_step[i].mv : hi;
    }
    card(4, 28, 380, 172);
    for (uint8_t k = 0; k < 4u && top + k < s_steps; k++) {
        const uint8_t i = (uint8_t)(top + k);
        const int     y = 29 + k * 85 / 2;
        const bool    e = s_ed.k != Ed::None && i == sel;
        if (run ? i == now : i == sel) {
            fill(5, y, 370, 42, kRaised);
            fill(5, y, 3, 42, kAccent);
        }
        const bool ek = e && s_ed.f == fSwk;
        const int  x  = put(15, y + 10, kStepN[ek ? s_ed.val : s_step[i].ramp], z23, ek ? hot() : kText);
        if (ek) {
            fill(15, y + 36, x - 15, 3, kAccent);
        }
        richR(248, y + 6, number(fSwv, s_step[i].mv, e && s_ed.f == fSwv), z32, kText);
        richR(370, y + 6, number(fSwt, (int32_t)s_step[i].ms, e && s_ed.f == fSwt), z32, kText);
    }
    if (s_steps > 4u) {
        fill(379, 30, 3, 168, kRule);
        fill(379, 30 + 168 * top / s_steps, 3, 672 / s_steps, kMuted);
    }
    card(4, 204, 380, 82);
    Text t;
    putR(376, 209, t.num((tot + 50u) / 100u, 1u).add(" s").s, z23, kMuted);
    if (run) {
        Text r;
        putR(376, 250, r.num((s_st.sweepMs + 50u) / 100u, 1u).add(" s").s, z23, hot());
    }
    fill(14, 277, 270, 1, kRule);
    fill(14, 217, 270, 1, kRule);
    const uint32_t ds = tot / 100u != 0u ? tot / 100u : 1u;   /* steps are whole tenths of a second */
    const auto     yv = [hi](uint32_t mv) { return 277 * 16 - (int)(mv * 960u / hi); };
    curveBegin(12, 286);
    uint32_t at = 0u;
    int      x = 14, y = yv(s_step[0].mv);
    for (uint8_t i = 0; i < s_steps; i++) {
        const Step &p = s_step[i];
        at += p.ms / 100u;
        const int nx = 14 + (int)(at * 270u / ds), ny = yv(p.mv);
        if (p.ramp == 0u) {
            if (ny != y) {
                seg(x * 16, y, x * 16, ny, 20);
            }
            y = ny;
        }
        seg(x * 16, y, nx * 16, ny, 20);
        x = nx;
        y = ny;
    }
    take(0);
    curve(0, 208, 283, qc(PanelData::kV));
    s_swTot = tot;
    if (run) {
        s_swX = sweepX();
        fill(13 + s_swX, 208, 2, 74, kAccent);
    }
    setupKeys(run ? "STOP" : "RUN", "", kFull, "ADD", "", run ? kFaint : kPlain);
}

void inputs()
{
    for (uint8_t i = 0; i < 8u; i++) {
        const int  x    = 4 + i * 238 / 5;
        const bool h    = ((s_st.inputs >> i) & 1u) != 0u, lit = h && s_inp, foc = focused();
        card(x, 28, 45, 84, lit ? (foc ? kMuted : kOk) : kRule, lit ? (foc ? kRaised : kOkTint) : kSurface);
        putMid(x, 45, 37, kSrcN[i], z23, i == s_set.trigSrc ? hot() : kMuted);
        putMid(x, 45, 69, !s_inp ? "-" : h ? "H" : "L", z32, lit ? (foc ? kText : kOk) : kMuted);
    }
    setupRows(pIo, 115, 4);
    setupKeys(armed() ? "STOP" : "ARM", "", kFull, "INPUTS", s_inp ? "ON" : "OFF");
}

void build()
{
    s_n = s_pn = 0u;
    s_lost     = false;
    switch (s_page) {
    case pHome: home(); break;
    case pGraph:
        if (s_tr == 0u) {
            graph3();
        } else {
            graph1();
        }
        break;
    case pStats: stats(); break;
    case pLog: logs(); break;
    case pSource: setupRows(pSource, 28, 6); setupKeys(); break;
    case pSweep: sweep(); break;
    case pLimits:
        setupRows(pLimits, 28, 6);
        if (s_st.trip != 0u) {
            setupKeys("CLEAR", "TRIP", kFull);
        } else {
            setupKeys();
        }
        break;
    case pIo: inputs(); break;
    default:
        setupRows(pSystem, 28, 6);
        setupKeys(s_sureMs != 0u ? "SURE?" : "RESET", s_sureMs != 0u ? "" : "ALL", s_sureMs != 0u ? kFull : kPlain);
        break;
    }
    bar();
    tabs();
}

uint32_t mixIn(uint32_t h, const void *p, size_t n)
{
    const uint8_t *b = static_cast<const uint8_t *>(p);
    while (n-- != 0u) {
        h = (h ^ *b++) * 16777619u;
    }
    return h;
}

uint32_t hashOf(const Item &i)
{
    Item k = i;
    if (i.kind == iText) {
        k.txt = 0u;   /* where it sits in the pool does not show */
    }
    uint32_t h = mixIn(2166136261u, &k, sizeof(k));
    if (i.kind == iText) {
        h = mixIn(h, &s_pool[i.txt], strlen(&s_pool[i.txt]));
    }   /* a curve that moved marks its own box */
    return h;
}

/* A letter may reach a pixel or two past its step. */
void mark(int x, int y, int w, int h) { Frame::dirty({(int16_t)(x - 2), (int16_t)y, (int16_t)(w + 4), (int16_t)h}); }

void drawDisc(Gfx &g, const Item &i)
{
    int x = i.x, y = i.y, w = i.w, h = i.h;
    if (!g.cut(x, y, w, h)) {
        return;
    }
    const int r = i.w * 4, cx = i.x * 8 + r, cy = i.y * 8 + r;   /* 1/8 px, 4 x 4 points in a pixel */
    for (int py = y; py < y + h; py++) {
        for (int px = x; px < x + w; px++) {
            int n = 0;
            for (int k = 0; k < 16; k++) {
                const int dx = px * 8 + 1 + 2 * (k & 3) - cx, dy = py * 8 + 1 + 2 * (k >> 2) - cy;
                n += dx * dx + dy * dy <= r * r ? 1 : 0;
            }
            g.pixelA(px, py, i.c, (uint8_t)(n >= 16 ? 15 : n));
        }
    }
}

void drawCurve(Gfx &g, const Item &i)
{
    int x = i.x, y = i.y, w = i.w, h = i.h;
    if (!g.cut(x, y, w, h)) {
        return;
    }
    const Curve &c = s_curve[i.txt];
    for (int px = x; px < x + w; px++) {
        const int a = c.a[px - c.x0], b = c.b[px - c.x0];
        if (b <= a) {
            continue;
        }
        const int r0 = a >> 4, r1 = (b - 1) >> 4;
        if (r0 == r1) {
            g.pixelA(px, r0, i.c, (uint8_t)((b - a) * 15 / 16));
            continue;
        }
        g.pixelA(px, r0, i.c, (uint8_t)((16 - (a & 15)) * 15 / 16));
        g.pixelA(px, r1, i.c, (uint8_t)((b - r1 * 16) * 15 / 16));
        if (r1 > r0 + 1) {
            g.vline(px, r0 + 1, r1 - r0 - 1, i.c);
        }
    }
}

}  // namespace

PA_COLD void begin(SharedUi *ui, void (*fence)(), const char *version)
{
    s_ui    = ui;
    s_fence = fence;
    s_ver   = Str<16>(version);
    s_st    = State();
    s_have  = s_dispOk = s_lin = s_logF = false;
    s_inp   = true;
    s_page  = pHome;
    s_setup = pSource;
    s_fld   = fV;
    s_ed.k  = Ed::None;
    s_tr = s_win = s_cur = s_show = 0u;
    s_time  = 1u;
    s_logN  = s_msgMs = s_sureMs = 0u;
    s_last  = Text();
    memset(s_sel, 0, sizeof(s_sel));
    memset(s_top, 0, sizeof(s_top));
    s_set.mv = CFG_UI_DEF_MV;
    s_set.ua = CFG_UI_DEF_UA;
    s_set.trigSrc = CFG_UI_DEF_TRIG_SRC;
    s_set.trigPre = CFG_UI_DEF_TRIG_PRE;
    PanelData::reset();
    s_avg.clear();
    s_msRd  = ui->msWr;
    s_quiet = CFG_UI_STEP_OFF_MS;
    s_dirty = true;
}

void update(const State &st)
{
    const State was   = s_st;
    const bool  first = !s_have;
    s_st    = st;
    s_have  = true;
    s_swAge = 0u;
    if (first) {
        event(evStarted);
    }
    const uint64_t live = ((uint64_t)st.faultsHi << 32) | st.faultsLo, old = first ? 0u : ((uint64_t)was.faultsHi << 32) | was.faultsLo;
    if ((live & ~old) != 0u) {
        for (uint8_t c = 0; c < 64u; c++) {
            if (((live & ~old) >> c) & 1u) {
                event(evFault, c);
            }
        }
    }
    if (st.trip != 0u && (first || st.trip != was.trip)) {
        s_last = Text(faultName(st.trip));
        s_last.add(", ").two(st.clockS / 3600u % 100u).add(':').two(st.clockS / 60u % 60u);
    }
    if (st.trip == 0u && was.trip != 0u) {
        event(evClear);
    }
    if (((st.flags ^ was.flags) & kOn) != 0u && !(st.trip != 0u && !on())) {
        event(on() ? evOn : evOff);
    }
    if ((st.flags & ~was.flags & kSweeping) != 0u) {
        event(evSweep);
    }
    const uint32_t flip = first ? 0u : st.flags ^ was.flags;
    if ((flip & s_st.flags & kLeft) != 0u) {
        say("Range is HIGH now, over 0.25 A");
    }
    if ((flip & kHit) != 0u) {
        PanelData::live();
        PanelData::hold(st.set.trigPre);
        event(evTrig, st.set.trigSrc);
    } else if ((flip & kArmed) != 0u) {
        PanelData::live();
        event(armed() ? evArmed : evDisarmed);
    }
    if ((st.flags & kSweepIn) != 0u && (first || (was.flags & kSweepIn) == 0u) && s_ui->sweepN != 0u && s_ui->sweepN <= kSteps) {
        s_steps = (uint8_t)s_ui->sweepN;   /* the saved sweep */
        for (uint8_t k = 0; k < s_steps; k++) {
            s_step[k] = s_ui->sweep[k];
        }
    }
    if (st.noteSeq != (first ? 0u : was.noteSeq)) {
        char n[sizeof(st.note)];
        memcpy(n, st.note, sizeof(n));
        n[sizeof(n) - 1u] = '\0';
        say(n);
        if (strcmp(n, "Current zeroed") == 0 || strcmp(n, "Zeroing all ranges") == 0) {
            event(evZero);
        } else if (strcmp(n, "Sweep done") == 0) {
            event(evSweepDone);
        }
    }
    if (st.ack == s_ui->wr) {   /* V5F has taken everything: its values are the true ones, a refused one goes back */
        s_set = st.set;
        s_inp = (st.flags & kInputsOn) != 0u;
    }
    if (st.n != was.n || first) {
        if (st.n != 0u && (st.flags & kVoltOk) != 0u) {   /* without a current the voltage still counts */
            const bool amp = (st.flags & kAmpOk) != 0u;
            PanelData::add(st.r, amp);
            s_avg.add(st.r, amp);
            const bool full = s_avg.n >= kAvgOf[s_set.average < 5u ? s_set.average : 0u];
            if (full || !s_dispOk) {   /* after a start the first reading shows at once, not after the average time */
                s_disp   = {s_avg.stat(PanelData::kV), s_avg.stat(PanelData::kI), s_avg.stat(PanelData::kP)};
                s_dispOk = true;
            }
            if (full) {
                s_avg.clear();
            }
        }
    }
    s_dirty = true;
}

void key(uint8_t kind, uint8_t id, int8_t val)
{
    if (s_zDown && kind != kRepeat && (kind == kUp ? id == kSide3 : kind == kDown || kind == kTurn)) {
        s_zDown = false;
        if (kind == kUp) {
            (void)send(kZero, 0u);   /* V5F says what it did, or why not */
        }
    }
    if (kind == kTurn) {
        if (val != 0) {
            knob(val);
        }
    } else if (kind == kDown || (kind == kRepeat && id == kDel && s_ed.k == Ed::Type)) {
        press(id);
    } else {
        return;
    }
    s_dirty = true;
}

/* The 1 ms steps since the last pass. */
void takeSteps(uint32_t ms)
{
    const uint32_t wr = s_ui->msWr;
    s_quiet           = s_quiet + ms < 1000000u ? s_quiet + ms : s_quiet;
    if (wr == s_msRd) {
        return;
    }
    s_fence();
    if (wr - s_msRd > kMsRing - 4u) {   /* held too long: those are gone */
        PanelData::gap(wr - s_msRd - (kMsRing - 4u));
        s_msRd = wr - (kMsRing - 4u);
    } else if (s_quiet > CFG_UI_STEP_LOST_MS) {
        PanelData::gap(s_quiet);
    }
    for (; s_msRd != wr; s_msRd++) {
        PanelData::step(s_ui->ms[s_msRd % kMsRing]);
    }
    s_quiet = 0u;
    s_msNew = true;
}

void tick(uint32_t ms)
{
    takeSteps(ms);
    s_swAge += ms;
    s_zMs += ms;
    if (s_zDown && s_zMs >= kZeroHoldMs) {
        s_zDown = false;
        (void)send(kZero, 1u);
    }
    uint32_t *const kT[] = {&s_msgMs, &s_sureMs};
    for (uint32_t *t : kT) {
        if (*t != 0u) {
            *t = *t > ms ? *t - ms : 0u;
            s_dirty |= *t == 0u;
        }
    }
}

/* Between two readings: the graph's lines alone, or the sweep's bar. true: the whole list has to be made again. */
bool move()
{
    if (s_page == pSweep) {
        return sweeping() && sweepX() != s_swX;
    }
    if (s_page != pGraph || !steps() || !s_msNew) {
        return false;
    }
    const uint8_t n = s_tr == 0u ? 3u : 1u;
    for (uint8_t l = 0; l < n; l++) {
        const Lane was = s_lane[l];
        const Axis a   = axis(was.a.q, was.a.y0, was.a.y1);
        if (a.top != was.a.top) {
            return true;   /* its labels change too */
        }
        trace(l, a, was.x0, was.x1);
    }
    return false;
}

bool markCurves()
{
    bool any = false;
    for (Box &b : s_box) {
        if (b.x1 >= b.x0) {
            Frame::dirty({b.x0, b.y0, (int16_t)(b.x1 - b.x0 + 1), (int16_t)(b.y1 - b.y0 + 1)});
            any = true;
        }
        b.x1 = (int16_t)(b.x0 - 1);
    }
    return any;
}

bool refresh(bool all)
{
    s_dirty |= all;
    if (!s_dirty && !move()) {
        s_msNew = false;
        return markCurves();
    }
    s_dirty = s_msNew = false;
    build();
    bool changed = markCurves();
    /* What is new, then what is gone: s_was tells both. An item in both gets width 0. */
    static uint32_t hash[kItems];
    for (uint16_t i = 0; i < s_n; i++) {
        hash[i]    = hashOf(s_item[i]);
        uint16_t k = 0u;
        while (k < s_wasN && (s_was[k].hash != hash[i] || s_was[k].w == 0)) {
            k++;
        }
        if (k < s_wasN) {
            s_was[k].w = 0;   /* the same item in both */
        } else {
            changed = true;
            if (!all) {
                mark(s_item[i].x, s_item[i].y, s_item[i].w, s_item[i].h);
            }
        }
    }
    for (uint16_t k = 0; k < s_wasN; k++) {
        if (s_was[k].w != 0) {
            changed = true;
            if (!all) {
                mark(s_was[k].x, s_was[k].y, s_was[k].w, s_was[k].h);
            }
        }
    }
    for (uint16_t i = 0; i < s_n; i++) {
        s_was[i] = {hash[i], s_item[i].x, s_item[i].y, s_item[i].w, s_item[i].h};
    }
    s_wasN = s_n;
    return changed;
}

void scene(Gfx &g, const void *)
{
    g.clear(kGround);
    for (uint16_t k = 0; k < s_n; k++) {
        const Item &i = s_item[k];
        if (!g.visible(i.x - 2, i.y, i.w + 4, i.h)) {
            continue;
        }
        switch (i.kind) {
        case iFill: g.fill(i.x, i.y, i.w, i.h, i.c); break;
        case iBox: box(g, i.x, i.y, i.w, i.h, i.c, i.c2); break;
        case iText: (void)g.num(i.x, i.y, &s_pool[i.txt], font(i.size), i.c); break;
        case iDisc: drawDisc(g, i); break;
        case iCurve: drawCurve(g, i); break;
        default:
            for (int y = 0; y < i.h; y += 7) {
                g.fill(i.x, i.y + y, i.w, i.h - y < 4 ? i.h - y : 4, i.c);
            }
            break;
        }
    }
}

const char *page() { return kPageN[s_page]; }
bool        lost() { return s_lost; }

#if !defined(CH32H417)
/* Host test: a text off the screen, or out of the pane into the side keys. nullptr: none. */
const char *badText()
{
    for (uint16_t k = 0; k < s_n; k++) {
        const Item &i = s_item[k];
        const int   r = i.x + i.w;
        if (i.kind == iText && (i.x < 2 || r > 478 || (i.y < 280 && i.x < 384 && r > 383) || (i.y < 280 && i.x >= 388 && r > 477))) {
            return &s_pool[i.txt];
        }
    }
    return nullptr;
}
#endif

}  // namespace PanelScreen
