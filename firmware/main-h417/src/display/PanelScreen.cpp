#include "PanelScreen.h"

#include <stddef.h>
#include <string.h>

#include "Frame.h"
#include "PanelData.h"
#include "PanelText.h"
#include "Ui.h"
#include "div64.h"

#include "board_config.h"
#include "board_faults.h"
#include "net/NetCfg.h"
#include "pa_cold.h"

using namespace Ui;
using namespace UiShare;
using PanelText::Str;
using PanelText::Text;
using PanelText::Val;

namespace PanelScreen {

namespace {

/* ---- keys (DATA/PANEL_LINK.md, Mbox::KeyKind) ---- */

constexpr uint8_t kDown = 1u, kUp = 2u, kLong = 3u, kRepeat = 4u, kTurn = 5u;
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
    fV = 0, fI, fOvp, fLdo, fSwv, fSwt, fSoc,
    fOcp, fOcpDel, fDisT, fVmax, fImax, fLowLim, fMidLim, fPdly, fPwid, fBcap, fBres, fBcut, fBcells, kNums,         /* typed numbers */
    fRange = kNums, fSense, fDis, fGuard, fBl, fKl, fKr, fSnd, fAvg, fIntro, fFan, fUnits, fLook, fTheme, fSrc, fEdge, fPre, fSwk, fHide,
    fBchem,                      /* the battery's type, from the card's list */
    fAtl, fLms,                  /* at the limit, and the delay that goes with Turn off */
    fRel, fChg, fDisR,           /* output relay, charge first, discharge relay */
    fAzero, fTport, fDhcp, fLogic, fBspd, fBemp,
    fTrig, fBatt, fVin, fLast, fFw, fDisNow, fZero, fPulse, fBother, fRestart, fFactory,   /* these do something */
    fSwT, fUse, fUsbIp, fLink, fIp, fMask, fLanName, fScpi, fHislip, fSamples, fConsole, fSerial, fClock, fSupply,   /* read only */
    fGoMeas, fGoDisp, fGoPanel, fGoNet, fGoSys,  /* open a page under SYSTEM, in the order of Page */
    fNone = 0xFF,                /* an edit that is no field */
};

/* Values in milli-units (mV, mW, ms) or uA. e0: the knob's first digit, lo and hi: the digits it reaches, powers of ten of
 * the unit; exp: that unit in the value. */
struct Num {
    int32_t min, max;
    int8_t  e0, lo, hi, exp;
    const char *type;
};
PA_COLD_DATA const Num kNum[kNums] = {
    {0, 15000, -1, -3, 1, 3, "Type volts, then "},
    {1000, 3000000, -2, -4, 0, 6, "Type mA, then "},
    {1000, CFG_OVP_LIMIT_MAX_MV, 0, -2, 1, 3, "Type volts, then "},
    {CFG_LDO_P_MIN_MW, CFG_LDO_P_MAX_MW, 0, -1, 0, 3, "Type watts, then "},
    {0, 15000, -1, -3, 1, 3, "Type volts, then "},
    {100, 999000, 0, -1, 2, 3, "Type seconds, then "},
    {0, 100000, 0, -1, 1, 3, "Type percent, then "},
    {1000, CFG_ISET_MAX_MA * 1000, -2, -4, 0, 6, "Type mA, then "},           /* over-current trip */
    {0, CFG_OCP_DELAY_MAX_US, 0, 0, 2, 3, "Type ms, then "},                  /* trip delay, us */
    {CFG_DISCHARGE_MIN_MS, CFG_DISCHARGE_MAX_MS, 0, 0, 1, 3, "Type seconds, then "},
    {0, CFG_VOUT_MAX_MV, -1, -3, 1, 3, "Type volts, then "},                  /* voltage ceiling */
    {1, CFG_ISET_MAX_MA, -1, -3, 0, 3, "Type amps, then "},                   /* current ceiling, mA */
    {CFG_RLIM_LOW_MIN_UA * 1000, CFG_RLIM_LOW_MAX_UA * 1000, 1, 0, 1, 3, "Type \xC2\xB5" "A, then "},   /* LOW up to, nA */
    {CFG_RLIM_MID_MIN_MA * 1000, CFG_RLIM_MID_MAX_MA * 1000, 0, 0, 1, 3, "Type mA, then "},           /* MID up to, uA */
    {0, CFG_TRIG_PULSE_MAX_US * 1000, 1, 0, 4, 3, "Type \xC2\xB5" "s, then "},                        /* pulse delay, ns */
    {CFG_TRIG_WIDTH_MIN_US * 1000, CFG_TRIG_PULSE_MAX_US * 1000, 1, 0, 4, 3, "Type \xC2\xB5" "s, then "},
    {CFG_BATT_CAP_MIN_UAH, CFG_BATT_CAP_MAX_UAH, 2, -1, 6, 3, "Type mAh, then "},            /* capacity, uAh */
    {0, CFG_BATT_RES_MAX_MOHM * 1000, 1, -1, 4, 3, "Type m" U_OHM ", then "},                 /* resistance, uOhm */
    {0, CFG_BATT_MAX_UV / 1000, -1, -3, 1, 3, "Type volts, then "},                           /* cut-off, mV */
    {1000, 16000, 0, 0, 1, 3, "Type cells, then "},                                             /* cells in series */
};
const int32_t kPow[10] = {1, 10, 100, 1000, 10000, 100000, 1000000, 10000000, 100000000, 1000000000};   /* up to the capacity's coarsest digit, 1000 Ah */

/* Texts one after the other, each with its end: no table of pointers, which would take as much again. A digit after an end: a new
 * literal, or it belongs to the escape. */
template <unsigned N> constexpr uint8_t count(const char (&s)[N])
{
    uint8_t n = 0u;
    for (unsigned i = 0; i < N; i++) {
        n = (uint8_t)(n + (s[i] == '\0' ? 1u : 0u));
    }
    return n;
}
const char *nth(const char *s, int k)
{
    for (; k > 0; k--) {
        s += strlen(s) + 1u;
    }
    return s;
}

/* The rows of a setup page: names, and the field of each */
struct Rows {
    const char    *name;
    const uint8_t *f;
    uint8_t        n;
};
PA_COLD_DATA constexpr char    kSourceT[] = "Voltage\0Current limit\0At the limit\0Remote sense\0Output relay\0Charge first\0Discharge relay\0"
    "Auto discharge\0Discharge time\0Discharge now\0Range\0Over-voltage trip\0Battery";
PA_COLD_DATA const uint8_t kSourceF[] = {fV, fI, fAtl, fSense, fRel, fChg, fDisR, fDis, fDisT, fDisNow, fRange, fOvp, fBatt};
PA_COLD_DATA constexpr char    kBattRT[] = "Battery\0Cells in series\0Start charge\0Capacity\0Resistance\0Cut-off\0Drain speed\0When empty\0Fixed voltage";
PA_COLD_DATA const uint8_t kBattRF[] = {fBchem, fBcells, fSoc, fBcap, fBres, fBcut, fBspd, fBemp, fV};
PA_COLD_DATA constexpr char    kRunRT[] = "Set charge\0Other battery";   /* under the running one, side by side */
PA_COLD_DATA const uint8_t kRunRF[] = {fSoc, fBother};
PA_COLD_DATA constexpr char    kLimitsT[] = "Over-voltage trip\0Over-current trip\0Trip delay\0Short guard\0LDO power limit\0Voltage ceiling\0"
    "Current ceiling\0Current limit\0Input\0Last fault";
PA_COLD_DATA const uint8_t kLimitsF[] = {fOvp, fOcp, fOcpDel, fGuard, fLdo, fVmax, fImax, fI, fVin, fLast};
PA_COLD_DATA constexpr char    kIoT[] = "Trigger\0Line\0Edge\0Before trigger";
PA_COLD_DATA const uint8_t kIoF[] = {fTrig, fSrc, fEdge, fPre};
PA_COLD_DATA constexpr char    kSystemT[] = "Measurement\0Display\0Front panel\0Network\0System";
PA_COLD_DATA const uint8_t kSystemF[] = {fGoMeas, fGoDisp, fGoPanel, fGoNet, fGoSys};
PA_COLD_DATA constexpr char    kMeasT[] = "Range\0LOW up to\0MID up to\0Switch time\0Readings\0Hide current peak\0Zero\0Auto-zero at start";
PA_COLD_DATA const uint8_t kMeasF[] = {fRange, fLowLim, fMidLim, fSwT, fAvg, fHide, fZero, fAzero};
PA_COLD_DATA constexpr char    kDispT[] = "Theme\0Charge and energy";
PA_COLD_DATA const uint8_t kDispF[] = {fLook, fUnits};
PA_COLD_DATA constexpr char    kPanelT[] = "Brightness\0Keys pressed\0Keys at rest\0Sound\0Startup intro\0Fan\0Key theme\0Logic port\0Trigger port\0Pulse delay\0"
    "Pulse width\0Send pulse";
PA_COLD_DATA const uint8_t kPanelF[] = {fBl, fKl, fKr, fSnd, fIntro, fFan, fTheme, fLogic, fTport, fPdly, fPwid, fPulse};
PA_COLD_DATA constexpr char    kNetT[] = "Connected\0USB IP\0Ethernet IP\0Ethernet\0Address\0Mask\0Name\0SCPI\0HiSLIP\0Samples\0Console";
PA_COLD_DATA const uint8_t kNetF[] = {fUse, fUsbIp, fIp, fLink, fDhcp, fMask, fLanName, fScpi, fHislip, fSamples, fConsole};
PA_COLD_DATA constexpr char    kUnitT[] = "Serial\0Firmware\0Clock\0Input\0Restart unit\0Factory reset";
PA_COLD_DATA const uint8_t kUnitF[] = {fSerial, fFw, fClock, fSupply, fRestart, fFactory};
PA_COLD_DATA constexpr char kOnOff[] = "Off\0On";
PA_COLD_DATA constexpr char kRangeN[] = "Auto\0Low\0Mid\0High";
PA_COLD_DATA constexpr char kSenseN[] = "Off\0On";
PA_COLD_DATA constexpr char kAvgN[] = "10/s\0" "5/s\0" "1/s";      /* the app's, without 100/s: a reading is 100 ms */
const uint8_t     kAvgV[]   = {0, 1, 3};                   /* Set::average of each. 2 and 4: 2/s and 0.5/s, set before */
const uint8_t     kAvgOf[]  = {1, 2, 5, 10, 20};
PA_COLD_DATA constexpr char kHideN[] = "Off\0" "50 ms\0" "100 ms\0" "300 ms\0" "1 s";
const uint8_t     kHideV[]  = {0, 5, 10, 30, 100};   /* x 10 ms */
PA_COLD_DATA constexpr char kFanN[] = "Auto\0" "30 %\0" "60 %\0" "100 %";
const uint8_t     kFanV[]   = {255, 30, 60, 100};
PA_COLD_DATA constexpr char kUnitN[] = "C, J\0Ah, Wh";
PA_COLD_DATA constexpr char kLookN[] = "Lab\0Focused\0Safe";
PA_COLD_DATA constexpr char kThemeN[] = "Brand\0Glow\0Off\0Lab\0Pulse\0Ocean\0Rainbow\0Scanner\0Ember\0Aurora\0Sunset\0Ice";
PA_COLD_DATA constexpr char kSrcN[] = "D0\0D1\0D2\0D3\0D4\0D5\0D6\0D7";
PA_COLD_DATA constexpr char kEdgeN[] = "Rise\0Fall";
PA_COLD_DATA constexpr char kStepN[] = "Hold\0Ramp\0Add step\0Delete step";   /* the last two: for the knob, what ADD and DEL do */
PA_COLD_DATA constexpr char kAtlN[] = "Hold current\0Fold back\0Turn off";
PA_COLD_DATA constexpr char kRelN[] = "Auto\0Closed\0Open";
const uint8_t     kRelV[]   = {0, 2, 1};           /* UiShare::Set::relay of each */
PA_COLD_DATA constexpr char kDisN[] = "Closed\0Open";
PA_COLD_DATA constexpr char kTportN[] = "Off\0Out";      /* "In" has no use yet: shown when a command set it, not offered */
PA_COLD_DATA constexpr char kDhcpN[] = "DHCP\0Fixed";
PA_COLD_DATA constexpr char kSpeedN[] = "Real\0" "10x\0" "100x";
const uint8_t     kSpeedV[] = {1, 10, 100};
PA_COLD_DATA constexpr char kEmptyN[] = "Output off\0Hold";
constexpr uint8_t kLmsN     = 37u;   /* 1 to 9, 10 to 90, 100 to 900 ms, 1 to 10 s */

static_assert(count(kSourceT) == sizeof(kSourceF), "a name each");
static_assert(count(kBattRT) == sizeof(kBattRF), "a name each");
static_assert(count(kRunRT) == sizeof(kRunRF), "a name each");
static_assert(count(kLimitsT) == sizeof(kLimitsF), "a name each");
static_assert(count(kIoT) == sizeof(kIoF), "a name each");
static_assert(count(kSystemT) == sizeof(kSystemF), "a name each");
static_assert(count(kMeasT) == sizeof(kMeasF), "a name each");
static_assert(count(kDispT) == sizeof(kDispF), "a name each");
static_assert(count(kPanelT) == sizeof(kPanelF), "a name each");
static_assert(count(kNetT) == sizeof(kNetF), "a name each");
static_assert(count(kUnitT) == sizeof(kUnitF), "a name each");

struct Opt {
    const char *name;
    uint8_t     n;       /* 0: a percentage */
};
#define OPT(a) {a, count(a)}
PA_COLD_DATA const Opt kOpt[] = {OPT(kRangeN), OPT(kSenseN), OPT(kOnOff), OPT(kOnOff), {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, OPT(kAvgN), OPT(kOnOff),
                    OPT(kFanN), OPT(kUnitN), OPT(kLookN), OPT(kThemeN), OPT(kSrcN), OPT(kEdgeN), {nullptr, 0}, OPT(kStepN), OPT(kHideN),
                    {nullptr, 1u}, OPT(kAtlN), {nullptr, kLmsN}, OPT(kRelN), OPT(kOnOff), OPT(kDisN), OPT(kOnOff), OPT(kTportN), OPT(kDhcpN), OPT(kOnOff), OPT(kSpeedN), OPT(kEmptyN)};
#undef OPT
static_assert(sizeof(kOpt) / sizeof(kOpt[0]) == fTrig - fRange, "one entry per choice field");

/* ---- state ---- */

enum Page : uint8_t { pHome = 0, pGraph, pStats, pLog, pSource, pSweep, pLimits, pIo, pSystem, pBatt,   /* pBatt: under SOURCE, no tab of its own */
                      pMeas, pDisp, pPanel, pNet, pUnit, kPages };                                      /* these: under SYSTEM */
const char *const kPageN[] = {"home", "graph", "stats", "log", "source", "sweep", "limits", "io", "system", "battery",
                              "measurement", "display", "front panel", "network", "unit"};
static_assert(fGoSys - fGoMeas == pUnit - pMeas, "one link per page under SYSTEM");

enum class Ed : uint8_t { None, Step, Type, Pct, Opt, Ask, Span, Cur, List };   /* from Ask on: no field, f is fNone */
struct Edit {
    Ed      k;
    uint8_t f;            /* Ask: q instead */
    uint8_t q;
    int32_t val, old;
    int8_t  exp;
    bool    ma;           /* typed in mA */
    char    txt[9];       /* seven digits, the dot, the end */
    uint8_t n;
};

enum Ev : uint8_t { evStarted = 0, evOn, evOff, evClear, evZero, evTotals, evSweep, evSweepDone, evReset, evArmed, evDisarmed, evCharge, evEnergy, evTrig, evFault };
struct Entry {
    uint32_t t;
    uint8_t  ev, code;
};

SharedUi *s_ui;
void (*s_fence)();
Str<16> s_ver;
Str<20> s_serial;

State    s_st;             /* the last snapshot */
bool     s_have;           /* there was one */
Set      s_set;            /* the settings as shown: ours until V5F has taken every command */
bool     s_inp = true;
uint8_t  s_page = pHome, s_setup = pSource, s_fld = fV;
Edit     s_ed;
uint8_t  s_sel[kPages], s_top[kPages];
uint8_t  s_tr, s_win, s_cur;                          /* trace 0 all, 1 I, 2 V, 3 P; cursor 0 off, 1 A, 2 B */
uint32_t s_ca, s_cb;                                  /* the cursors: ms before the right edge, see curMs() */
bool     s_mean;                                      /* "Avg": the graph's numbers and lines are means. Else the newest reading, and every single one in the lines */
bool     s_lin;
bool     s_paused;                                    /* PAUSE: the graph's windows stand still */
bool     s_pauseFine;                                 /* the 1 ms steps came when it began */
uint32_t s_pauseMs;
int16_t  s_liveX, s_liveW;                            /* the Live word under the graph, for the knob's frame */

/* The knob: a white frame stands on one thing of the screen, push does what that thing does (see "the knob"). */
enum At : uint8_t { aBar = 0, aV, aI, aRow, aPlot, aLive, aList, aSide, aTab, aCharge, aEnergy,   /* these two: the counters' tiles, a push resets one */
                    aAvg };                          /* Now or Avg under the graph */
struct Foc {
    uint8_t a, i;                                    /* i: which side key or tab, else 0 */
    bool operator==(const Foc &o) const { return a == o.a && i == o.i; }
};
enum Quest : uint8_t { qOut = 0, qRun, qReset, qTotals, qLog, qZero, qBatt, qDis, qReboot, qFactory };
Foc      s_foc = {aV, 0u};
Foc      s_back;                                    /* aSide: the key on Home a change began from */
bool     s_knob = true;                              /* used last: the knob, not a key. The hints name that one */
bool     s_moved;                                    /* the knob has put the frame where it is: ENTER does what it stands on */
bool     s_hid;                                      /* the frame is away: the first touch of the knob shows it where it was, and does nothing else */
bool     s_told;                                     /* the first turn has said how it works */
bool     s_pDown, s_pLong, s_off;                    /* pushed; long enough for back; the output has to go off */
bool     s_tripDue;                                  /* a new trip: the frame goes to it once the knob is still */
uint8_t  s_pRep;                                     /* repeats of this push */
uint32_t s_pMs, s_idleMs;                            /* since its last event; since any key or turn */
int8_t   s_next[kNums];                              /* the finer digit a number opens with while s_nextMs runs */
uint32_t s_nextMs;
uint32_t s_tMs, s_tMean;                             /* since the last detent; mean time between them */
int8_t   s_tDir;
uint8_t  s_gear;
int16_t  s_barW;                                     /* the first pill of the status bar */
uint8_t  s_show, s_time = PanelData::kRun;           /* statistics: PanelData::Q, a window or the run */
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
bool isSub() { return s_page > pBatt; }
/* A setup page's rows: the first one's top and how many are shown. A page under SYSTEM has its name over them. */
bool s_bOther;   /* the battery page picks another one while one runs */
bool battRun() { return s_st.batt != kBattOff && !s_bOther; }
PA_COLD_SEC int rowY(uint8_t p) { return p == pIo ? 115 : p > pBatt ? 54 : p != pBatt ? 28 : battRun() ? 245 : 157; }
PA_COLD_SEC int rowVis(uint8_t p) { return p == pIo || p == pSweep ? 4 : p > pBatt ? 5 : p != pBatt ? 6 : battRun() ? 2 : 3; }
bool isNum(uint8_t f) { return f < kNums; }
bool isAmp(uint8_t f) { return f == fI || f == fOcp; }   /* typed in mA, kept in uA */
PA_COLD_SEC bool isPct(uint8_t f) { return f >= fRange && f < fTrig && kOpt[f - fRange].n == 0u; }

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

PA_COLD_SEC const char *faultName(uint8_t c)   /* a trip, a log row: 10 a second at most */
{
    switch (c) {
    case FAULT_OVP: return "Over-voltage";
    case FAULT_ILIM_TRIP: return "Over-current";
    case FAULT_LIMIT_OFF: return "Off at the limit";
    case FAULT_SUPPLY_DROP: return "Supply drop";
    case FAULT_PD_LOST: return "USB-C power lost";
    case FAULT_PUMP: return "Charge pump";
    case FAULT_SELFTEST: return "Self-test";
    case FAULT_HSE_LOST: return "Clock lost";
    case FAULT_V5F_LOST: return "Main core lost";
    case FAULT_V3F_LOST: return "Display core lost";
    case FAULT_FONTS: return "Fonts";
    case FAULT_SPI2: return "ADC link";
    case FAULT_DISCHARGE: return "Discharge timeout";
    case FAULT_ACQ: return "Sampling";
    case FAULT_SENSE: return "Sense";
    case FAULT_RAILS: return "Supply rails";
    case FAULT_PANEL: return "Front panel";
    case FAULT_TRIG: return "Trigger port";
    case FAULT_ETH: return "Ethernet";
    case FAULT_PANEL_UPD: return "Front panel update";
    case FAULT_LOGIC: return "Logic port";
    case FAULT_PD_REFUSED: return "USB-C power refused";
    case FAULT_CAL: return "Calibration";
    case FAULT_SETTINGS: return "Settings";
    case FAULT_USB: return "USB";
    case FAULT_USB_LINK: return "USB link";
    case FAULT_DISTURBED: return "Disturbed reading";
    case FAULT_WATCHDOG: return "Watchdog";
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

#include "PanelBattModel.inc"

/* The settings that are one field of Set and one command. How: what is sent and kept of the value shown x. */
enum How : uint8_t { hSame = 0, hMilli, hAmp, hLow, hMid, hMax, hList };   /* hList and on: a place in the list of kLists */
struct Plain {
    uint8_t f, op, at, size, how;
};
struct List {
    const uint8_t *v;
    uint8_t        n;
};
#define LIST(a) {a, (uint8_t)sizeof(a)}
PA_COLD_DATA const List kLists[] = {LIST(kAvgV), LIST(kFanV), LIST(kHideV), LIST(kRelV), LIST(kSpeedV)};
#undef LIST
#define SET(f, op, m, how) {f, op, (uint8_t)offsetof(Set, m), (uint8_t)sizeof(Set::m), (uint8_t)(how)}
PA_COLD_DATA const Plain kPlain_[] = {
    SET(fV, kSetMv, mv, hSame), SET(fI, kSetUa, ua, hSame), SET(fOvp, kSetOvpMv, ovpMv, hSame), SET(fLdo, kSetLdoMw, ldoMw, hSame),
    SET(fRange, kRange, range, hSame), SET(fSense, kSense, sense, hSame), SET(fDis, kDischarge, discharge, hSame),
    SET(fGuard, kGuard, guard, hSame), SET(fBl, kBacklight, backlight, hSame), SET(fKl, kKeyLights, keyLights, hSame), SET(fKr, kKeyRest, keyRest, hSame),
    SET(fSnd, kVolume, volume, hSame), SET(fAtl, kAtLimit, atLimit, hSame), SET(fUnits, kUnits, units, hSame), SET(fLook, kLook, look, hSame),
    SET(fTheme, kKeyTheme, keyTheme, hSame), SET(fSrc, kTrigSrc, trigSrc, hSame), SET(fEdge, kTrigEdge, trigFall, hSame),
    SET(fPre, kTrigPre, trigPre, hSame), SET(fOcp, kOverCurr, overMa, hAmp), SET(fOcpDel, kOverDelay, overUs, hSame),
    SET(fDisT, kDisTime, disMs, hMilli), SET(fVmax, kMaxMv, maxMv, hMilli), SET(fImax, kMaxMa, maxUa, hMax),
    SET(fChg, kChargeFirst, chargeFirst, hSame), SET(fLowLim, kRangeLow, lowUa, hLow), SET(fMidLim, kRangeMid, midMa, hMid),
    SET(fPdly, kPulseDelay, pulseDelayUs, hLow), SET(fPwid, kPulseWidth, pulseWidthUs, hLow), SET(fAzero, kStartZero, startZero, hSame),
    SET(fBemp, kBattHold, battEmpty, hSame), SET(fAvg, kAverage, average, hList), SET(fFan, kFan, fan, hList + 1),
    SET(fHide, kHide, hide, hList + 2), SET(fRel, kRelay, relay, hList + 3), SET(fBspd, kBattSpeed, battSpeed, hList + 4)};
#undef SET
static_assert(sizeof(Set) < 256u, "Plain::at");

PA_COLD_SEC const Plain *plain(uint8_t f)
{
    for (const Plain &p : kPlain_) {
        if (p.f == f) {
            return &p;
        }
    }
    return nullptr;
}

PA_COLD_SEC int32_t get(uint8_t f)   /* -1: a value of no list, set by command */
{
    if (const Plain *p = plain(f)) {
        uint32_t x = 0u;
        memcpy(&x, reinterpret_cast<const uint8_t *>(&s_set) + p->at, p->size);
        if (p->how >= hList) {
            const List &l = kLists[p->how - hList];
            uint8_t     k = 0u;
            while (k < l.n && l.v[k] != x) {
                k++;
            }
            return k < l.n ? k : -1;
        }
        return (int32_t)(p->how == hMax ? x / 1000u : p->how == hSame || p->how == hMilli ? x : x * 1000u);
    }
    const Step &p = s_step[s_sel[pSweep]];
    switch (f) {
    case fSwv: return p.mv;
    case fSwt: return (int32_t)p.ms;
    case fSwk: return p.ramp;
    case fIntro: return s_set.introOff != 0u ? 0 : 1;
    case fSoc:
    case fBcells:
    case fBcap:
    case fBres:
    case fBcut:
    case fBchem: return battGet(f);
    case fLms: return lmsAt(s_set.limitMs);
    case fDisR: return s_set.disRelay != 0u ? 0 : 1;
    case fTport: return s_set.trigPort == 0u ? 0 : s_set.trigPort == 2u ? 1 : -1;
    case fDhcp: return s_set.dhcp != 0u ? 0 : 1;
    case fLogic: return s_inp ? 1 : 0;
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

PA_COLD_SEC void keepSweep()
{
    putSweep();
    (void)send(kKeepSweep, 0u);
}

PA_COLD void put(uint8_t f, int32_t x)   /* keys and the knob only */
{
    const uint32_t a = (uint32_t)x;
    const uint8_t  b = (uint8_t)x;
    if (const Plain *p = plain(f)) {
        const uint32_t round = (a + 500u) / 1000u;
        uint32_t       out = a, kept = a;
        switch (p->how) {
        case hSame: break;
        case hMilli: out = a * 1000u; break;
        case hAmp: kept = a / 1000u; break;
        case hLow: out = kept = round; break;
        case hMid: kept = round; break;
        case hMax: out = kept = a * 1000u; break;
        default:
            if (x < 0 || (f == fAvg && x == get(f))) {
                return;
            }
            out = kept = kLists[p->how - hList].v[b];
            break;
        }
        if (send(p->op, out)) {
            memcpy(reinterpret_cast<uint8_t *>(&s_set) + p->at, &kept, p->size);
            if (f == fAvg) {
                s_avg.clear();
            }
        }
        return;
    }
    if (f == fSwv || f == fSwt || f == fSwk) {
        Step &p = s_step[s_sel[pSweep]];
        if (f == fSwv) {
            p.mv = (uint16_t)x;
        } else if (f == fSwt) {
            p.ms = a;
        } else {
            p.ramp = b;
        }
        keepSweep();
        return;
    }
    if (f == fSoc || f == fBchem || isBattNum(f)) {
        battPut(f, x);
        return;
    }
    if (f == fLms) {
        if (send(kLimitMs, lmsOf(b))) {
            s_set.limitMs = (uint16_t)lmsOf(b);
        }
        return;
    }
    if (f == fIntro) {
        if (send(kIntro, a)) {
            s_set.introOff = x != 0 ? 0u : 1u;
        }
        return;
    }
    if (x < 0 || x == get(f)) {
        return;   /* these are sent on a change only */
    }
    const uint8_t first = x == 0 ? 1u : 0u;
    switch (f) {
    case fDisR: if (send(kDisRelay, first)) { s_set.disRelay = first; } break;
    case fTport: if (send(kTrigPort, x != 0 ? 2u : 0u)) { s_set.trigPort = x != 0 ? 2u : 0u; } break;
    case fDhcp: if (send(kDhcp, first)) { s_set.dhcp = first; } break;
    case fLogic: if (send(kInputs, a)) { s_inp = x != 0; } break;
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
    case fI:
    case fOcp: return PanelText::amp(u);
    case fOcpDel:
    case fDisT: r.v.num(u, 3u); PanelText::strip(r.v); r.u = f == fDisT ? "s" : "ms"; break;   /* 0.4 ms stood there as 0 */
    case fVmax: r.v.num(u, 3u); break;
    case fImax: r.v.num(u, 3u); r.u = "A"; break;
    case fLowLim: r.v.num((u + 500u) / 1000u); r.u = "\xC2\xB5" "A"; break;
    case fMidLim: r.v.num((u + 500u) / 1000u); r.u = "mA"; break;
    case fPdly:
    case fPwid: r.v.num((u + 500u) / 1000u); r.u = "\xC2\xB5" "s"; break;
    case fBcap: r.v.num(u, 3u); r.u = "mAh"; PanelText::strip(r.v); break;
    case fBcells: r.v.num(u / 1000u); r.u = ""; break;
    case fBres: r.v.num((u + 50u) / 100u, 1u); r.u = "m" U_OHM; PanelText::strip(r.v); break;
    case fBcut: r.v.num((u + 5u) / 10u, 2u); break;
    case fOvp: r.v.num((u + 5u) / 10u, 2u); break;
    case fLdo: r.v.num((u + 50u) / 100u, 1u); r.u = "W"; break;
    case fSwv: r.v.num(u, 3u); break;
    case fSoc: r.v.num((u + 50u) / 100u, 1u); r.u = "%"; break;
    default: r.v.num((u + 50u) / 100u, 1u); r.u = "s"; break;
    }
    return r;
}

/* ---- lists ---- */

PA_COLD_SEC const Rows *pageRows(uint8_t p)   /* nullptr: a page without */
{
#define ROWS(a) {a##T, a##F, (uint8_t)sizeof(a##F)}
    static PA_COLD_DATA const Rows kRows[] = {ROWS(kSource), {nullptr, nullptr, 0}, ROWS(kLimits), ROWS(kIo), ROWS(kSystem), ROWS(kBattR),   /* from pSource on */
                                              ROWS(kMeas), ROWS(kDisp), ROWS(kPanel), ROWS(kNet), ROWS(kUnit)};
#undef ROWS
    static_assert(sizeof(kRows) / sizeof(kRows[0]) == kPages - pSource, "one a page");
    static PA_COLD_DATA const Rows kRun = {kRunRT, kRunRF, (uint8_t)sizeof(kRunRF)};
    if (p == pBatt && battRun()) {
        return &kRun;
    }
    return p >= pSource && kRows[p - pSource].n != 0u ? &kRows[p - pSource] : nullptr;
}

PA_COLD_SEC const uint8_t *rows(uint8_t p, uint8_t &n)   /* the fields, a row each */
{
    const Rows *const r = pageRows(p);
    n                   = r != nullptr ? r->n : 0u;
    return r != nullptr ? r->f : nullptr;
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

uint8_t maxDigits(uint8_t f) { return isAmp(f) ? 4u : f == fBcap ? 7u : f == fBres ? 6u : 5u; }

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
PA_COLD_SEC bool typed(int32_t &x)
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
        v = v > INT32_MAX / 10 ? INT32_MAX : v * 10;   /* more than any field takes */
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
    s_msgMs  = 0u;   /* the hint of the edit shows at once */
}

/* The knob stands on the number shown: V and I on Home, a row in Setup. */
PA_COLD void openNum(uint8_t f);

PA_COLD void startType()
{
    s_ed.k = Ed::Type;
    s_ed.n = 0u;
}

PA_COLD void typeKey(uint8_t id)
{
    if (id == kDot ? typedDot() || (isAmp(s_ed.f) && s_ed.n >= 4u) || s_ed.n + 1u >= sizeof(s_ed.txt) : typedDigits() >= maxDigits(s_ed.f)) {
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
    s_msgMs  = 0u;
}

/* What a turn moves at once goes back. */
PA_COLD void cancel()
{
    if (s_ed.k == Ed::Pct && s_ed.val != s_ed.old) {
        put(s_ed.f, s_ed.old);
    } else if (s_ed.k == Ed::Span) {
        s_win = (uint8_t)s_ed.old;
    } else if (s_ed.k == Ed::Cur) {
        (s_cur == 1u ? s_ca : s_cb) = (uint32_t)s_ed.old;
    }
    s_ed.k = Ed::None;
}

PA_COLD void addStep()
{
    const uint8_t i = s_sel[pSweep];
    if (s_steps >= kSteps) {
        say("12 steps at most");
        return;
    }
    memmove(&s_step[i + 2], &s_step[i + 1], sizeof(Step) * (size_t)(s_steps - i - 1));
    s_step[i + 1] = {0u, 0u, s_step[i].mv, 1000u};
    s_steps++;
    moveSel(pSweep, 1, s_steps, 4);
    keepSweep();
}

PA_COLD void delStep()
{
    const uint8_t i = s_sel[pSweep];
    if (s_steps > 1u) {
        memmove(&s_step[i], &s_step[i + 1], sizeof(Step) * (size_t)(s_steps - i - 1));
        s_steps--;
        keepSweep();
    } else if (s_knob) {
        say("Keep one step");
    }
    moveSel(pSweep, 0, s_steps, 4);
}

PA_COLD void setNext(uint8_t f);

PA_COLD void apply()
{
    int32_t       x = s_ed.val;
    const uint8_t f = s_ed.f;
    if (s_ed.k == Ed::Type) {
        if (!typed(x)) {
            cancel();
            return;
        }
        const Num    &n = kNum[f];
        const int32_t top = numMax(f);
        if (f == fBcells && (x % 1000 != 0 || x > top)) {
            s_ed.n      = 0u;
            s_ed.txt[0] = '\0';
            say(x % 1000 != 0 ? "Whole cells only" : x > 16000 ? "Highest is 16" : "Pack is over 15 V.");
            return;
        }
        if (x > top || x < n.min) {
            Val v = fmt(f, x > top ? top : n.min);
            PanelText::strip(v.v);
            Text t(x > top ? "Highest is " : "Lowest is ");
            t.add(v.v.s).add(' ').add(v.u);
            s_ed.n      = 0u;
            s_ed.txt[0] = '\0';
            say(t.s);
            return;
        }
    }
    if (f == fRange && x != 0 && on() && (s_st.flags & kAmpOk) != 0u) {
        const int64_t top = x == 1 ? (int64_t)s_set.lowUa * 1000 : x == 2 ? (int64_t)s_set.midMa * 1000000 : INT64_MAX;   /* LOW and MID up to */
        if (s_st.r.i[2] > top) {
            Text t("Too much current for ");
            t.add(nth(kRangeN, x));
            say(t.s);
            return;
        }
    }
    if (f == fSwk && x > 1) {
        s_ed.k = Ed::None;
        if (x == 2) {
            addStep();
        } else {
            delStep();
        }
        return;
    }
    const uint32_t wr = s_ui->wr;
    if (s_ed.k != Ed::Pct) {
        put(f, x);   /* a percentage is on already */
    }
    if (s_knob && s_ed.k == Ed::Step) {
        setNext(f);
    }
    s_ed.k = Ed::None;
    if (s_knob && isNum(f) && f != fSwv && f != fSwt) {   /* the sweep goes on to its next number */
        if (s_ui->wr != wr) {
            Val  v = fmt(f, kPow[s_next[f] + kNum[f].exp]);
            Text t("Set. Push again for ");
            PanelText::strip(v.v);
            say(s_nextMs != 0u ? t.add(v.v.s).add(' ').add(v.u).s : "Set");
        }
    } else if ((f == fV || f == fI) && s_ui->wr != wr) {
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
        openNum(fSwv);
    } else if (f == fSwv) {
        openNum(fSwt);
    }
}

/* How many steps d detents count: 1 each, more only once the turning is fast, and then one more a detent at most. */
PA_COLD int gear(int d)
{
    const int8_t   dir = d < 0 ? -1 : 1;
    const uint32_t ms  = s_tMs;
    s_tMs              = 0u;
    if (dir != s_tDir || ms > CFG_UI_KNOB_REST_MS) {
        s_tDir  = dir;
        s_tMean = CFG_UI_KNOB_REST_MS;
        s_gear  = 1u;
        return d;
    }
    s_tMean             = (s_tMean * 3u + ms / (uint32_t)(d * dir)) / 4u;
    const uint32_t more = s_tMean < CFG_UI_KNOB_SLOW_MS ? (CFG_UI_KNOB_SLOW_MS - s_tMean) / CFG_UI_KNOB_GEAR_MS : 0u;
    const uint32_t want = more + 1u < CFG_UI_KNOB_GEAR_MAX ? more + 1u : CFG_UI_KNOB_GEAR_MAX;
    s_gear              = (uint8_t)(want > s_gear ? s_gear + 1u : want);
    return d * s_gear;
}

bool     steps();
uint32_t curMs(uint8_t c);
PA_COLD void turn(int d)
{
    if (s_ed.k >= Ed::Ask) {
        if (s_ed.k == Ed::Ask) {
            s_ed.val = clampI(s_ed.val + d, 0, 1);
        } else if (s_ed.k == Ed::Span) {
            s_win = (uint8_t)clampI(s_win + d, 0, PanelData::kWindows - 1);
        } else if (s_ed.k == Ed::Cur) {   /* a detent is one point of the graph */
            const uint32_t each = PanelData::pointMs(s_win, steps());
            (s_cur == 1u ? s_ca : s_cb) = (uint32_t)clampI((int)(curMs(s_cur) / each) - gear(d), 0, (int)(PanelData::spanMs(s_win) / each) - 1) * each;
        } else {
            s_top[pLog] = (uint8_t)clampI(s_top[pLog] + gear(d), 0, logCount() > 6 ? logCount() - 6 : 0);
        }
        return;
    }
    if (s_ed.k == Ed::Type) {
        int32_t x;
        (void)typed(x);
        s_ed.k   = Ed::Step;
        s_ed.val = clampI(x, kNum[s_ed.f].min, numMax(s_ed.f));
        s_ed.exp = kNum[s_ed.f].e0;
    }
    if (s_ed.k == Ed::Step) {
        const Num    &n = kNum[s_ed.f];
        const int32_t p = kPow[s_ed.exp + n.exp], off = s_ed.val % p;
        d               = gear(d);
        const int32_t top = numMax(s_ed.f);
        if (off != 0 && (s_ed.val == n.min || s_ed.val == top)) {   /* from an end of the range to the round values */
            s_ed.val += (d > 0 ? p : 0) - off;
            d -= d > 0 ? 1 : -1;
        }
        const int64_t x = s_ed.val + (int64_t)d * p;   /* ten steps of 1000 Ah are over 32 bits */
        s_ed.val        = x < n.min ? n.min : x > top ? top : (int32_t)x;
    } else if (s_ed.k == Ed::Pct) {
        const int     by = s_ed.f == fKr && s_ed.val + (d > 0) <= 10 ? 1 : 5;   /* dim light: the eye sees 1 % */
        const int32_t x  = clampI(s_ed.val + d * by, s_ed.f == fBl ? (int)CFG_UI_BL_MIN : 0, 100);
        if (x != s_ed.val) {
            s_ed.val = x;
            put(s_ed.f, x);
        }
    } else {
        const int n = s_ed.f == fBchem ? (int)s_btN : kOpt[s_ed.f - fRange].n;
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
    const int low = -dec - (isAmp(s_ed.f) ? 3 : 0);
    s_ed.exp--;
    if (s_ed.exp < (n.lo > low ? n.lo : low)) {
        s_ed.exp = n.hi;
        const int32_t top = s_ed.val > kPow[n.e0 + n.exp] ? s_ed.val : kPow[n.e0 + n.exp];
        while (s_ed.exp > n.lo && kPow[s_ed.exp + n.exp] > top) {
            s_ed.exp--;
        }
    }
}

PA_COLD void openNum(uint8_t f)
{
    startNum(f);
    if (s_nextMs != 0u) {
        s_ed.exp = s_next[f];
    }
}

/* f was set with the knob: pushed again within CFG_UI_KNOB_FINER_MS it opens one digit finer, after the finest at the
 * coarsest. The step of a sweep keeps one for each of its two numbers. */
PA_COLD void setNext(uint8_t f)
{
    if (s_nextMs == 0u) {
        for (uint8_t k = 0; k < kNums; k++) {
            s_next[k] = kNum[k].e0;
        }
    }
    nextDigit();
    s_next[f] = s_ed.exp;
    s_nextMs  = CFG_UI_KNOB_FINER_MS;
}

PA_COLD void armKey() { (void)send(kTrigArm, armed() ? 0u : 1u); }

/* ENTER, the knob push or a digit on a Setup row. */
PA_COLD void go(uint8_t p);
PA_COLD void ask(uint8_t q);
PA_COLD void openRow(int digit)
{
    uint8_t       n;
    const uint8_t f = rows(s_page, n)[s_sel[s_page]];
    if (f == fTrig) {
        if (digit < 0) {
            armKey();
        }
    } else if (digit < 0 && (f == fBatt || (f == fV && s_st.batt != kBattOff && s_page != pBatt))) {
        go(pBatt);   /* the battery sets the voltage: its page has the way out */
    } else if (f == fBother) {
        if (digit < 0) {
            s_bOther = true;   /* s_bd is the running one already (battSync) */
            s_btWant = true;
            battView();
            s_foc = {aRow, 0u};
        }
    } else if (s_page == pBatt && !battRun() && (f == fBchem || f == fSoc || isBattNum(f)) && (f == fBchem ? s_btN == 0u : !battHave())) {
        sayNoBatt();
    } else if (f == fBcells && battGet(fBchem) < 0) {
        say("Imported curve");
    } else if (f == fBchem) {
        startOpt(f);
        if (digit > (int)kDigit0 && digit - kDigit0 <= (int)s_btN) {   /* 1 to 9: that one at once */
            s_ed.val = digit - kDigit0 - 1;
            apply();
        }
    } else if (f == fDisNow) {
        if (digit < 0 && on()) {
            say("Turn the output off first");
        } else if (digit < 0) {
            ask(qDis);
        }
    } else if (f >= fGoMeas) {
        if (digit < 0) {
            go((uint8_t)(pMeas + (f - fGoMeas)));
        }
    } else if (f == fZero) {
        if (digit >= 0) {
        } else if ((s_st.flags & kZeroed) != 0u) {
            (void)send(kZero, 0u);
        } else {
            ask(qZero);
        }
    } else if (f == fPulse) {
        if (digit < 0 && s_set.trigPort != 2u) {
            say("Set the trigger port to Out");
        } else if (digit < 0) {
            (void)send(kSendPulse, 0u);
        }
    } else if (f == fRestart || f == fFactory) {
        if (digit < 0) {
            ask(f == fRestart ? qReboot : qFactory);
        }
    } else if (f >= fTrig) {
        if (digit < 0) {
            say("Read only");
        }
    } else if (isNum(f)) {
        openNum(f);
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
        say("Clear the fault first");
        return;
    }
    putSweep();
    (void)send(kSweep, 1u);
}

PA_COLD void resetAll()
{
    if (send(kResetAll, 0u)) {
        say("Settings reset");
        event(evReset);
    }
}

PA_COLD void resetTotals()
{
    if (send(kResetTotals, 0u)) {
        PanelData::reset();
        s_paused = false;
        s_cur    = 0u;
        event(evTotals);
    }
}

/* One counter, by the push on its tile. The energy's time starts again with it. */
PA_COLD void resetOne(bool energy)
{
    if (send(kResetTotals, energy ? 2u : 1u)) {
        event(energy ? evEnergy : evCharge);
    }
}

/* Battery mode: START or STOP, PAUSE or RESUME. */
PA_COLD void ask(uint8_t q);
PA_COLD void battKey(bool pause)
{
    if (pause && s_bOther) {   /* CANCEL: back to the running one */
        s_bOther = false;
        battView();
    } else if (pause) {
        (void)send(kBatt, s_st.batt == kBattPaused ? 1u : 2u);
    } else if (battRun()) {
        (void)send(kBatt, 0u);
    } else if (!battHave()) {
        sayNoBatt();
    } else if (s_bd.soc == 0u) {
        say("Charge is 0 %.");
    } else {
        ask(qBatt);
    }
}
bool canPause() { return s_st.batt != kBattOff && s_st.batt != kBattEmpty && !s_bOther; }

/* ---- the knob (SMU/notes/encoder-2026-12-27/DESIGN.md) ----
 * One rule: turn moves the frame, push opens or does what is in it, turn changes, push sets, a long push goes back.
 * The frame stops at both ends: first the output, last SETUP or SYSTEM. */

const char *which();
constexpr uint8_t kStops = 28u;   /* bar, 12 rows, 3 side keys, 4 tabs, and some to spare */

PA_COLD_SEC bool heldNow()
{
    if (s_page != pGraph && s_cur == 0u && s_time >= PanelData::kWindows) {
        return false;   /* statistics of the whole run never stand still */
    }
    return PanelData::held(s_page == pGraph || s_cur != 0u ? s_win : s_time);
}

/* The app's Pause and Live. Cursors stand on the picture, so they pause it; Live takes them off. */
PA_COLD void pauseNow()
{
    if (!PanelData::held(s_win)) {
        PanelData::pause();
        s_pauseFine = s_quiet < CFG_UI_STEP_OFF_MS;
        s_paused  = true;
        s_pauseMs = 0u;
    }
}
PA_COLD_SEC void goLive()
{
    if (s_ed.k == Ed::Cur) {
        s_ed.k = Ed::None;
    }
    if (s_paused) {
        PanelData::resume(s_pauseMs);
        s_paused = false;
    } else {
        PanelData::live();
    }
    s_cur = 0u;
}

/* Everything the frame can stand on, in reading order. Nothing in it is without a use. */
PA_COLD_SEC uint8_t stops(Foc (&o)[kStops])
{
    uint8_t    n    = 0u, rowsN = 0u;
    const auto add  = [&](uint8_t a, uint8_t i = 0u) { o[n++] = {a, i}; };
    const bool trip = s_st.trip != 0u;
    bool       s0 = true, s1 = true, s2 = true;
    add(aBar);
    switch (s_page) {
    case pHome:
        add(aV);
        add(aI);
        add(aEnergy);
        break;   /* SET V and SET I too, though the two above do the same (owner 12-27) */
    case pGraph:
        add(aPlot);
        if (s_cur == 0u) {
            add(aLive);   /* Live or Paused under the graph, and Now or Avg; with cursors their figures stand there */
            add(aAvg);
        }
        s1 = s_tr != 2u;
        break;
    case pStats:
        if (heldNow()) {
            add(aLive);
        }
        if (s_cur == 0u && s_time >= PanelData::kWindows) {   /* the counters themselves, not a window's share */
            add(aCharge);
            add(aEnergy);
        }
        break;
    case pLog:
        if (logCount() > 6) {
            add(aList);
        }
        s1 = s_logN != 0u;
        s2 = s_top[pLog] != 0u;
        break;
    case pSweep: rowsN = s_steps; s1 = !sweeping(); break;
    default:
        (void)rows(s_page, rowsN);
        s0 = s_page == pIo || s_page == pSystem || s_page == pBatt || (s_page == pLimits && trip);   /* EDIT is the row itself */
        s1 = s_page == pIo || (s_page == pBatt && (canPause() || s_bOther));
        break;
    }
    for (uint8_t i = 0; i < rowsN; i++) {
        add(aRow, i);
    }
    const bool s[] = {s0, s1, s2};
    for (uint8_t i = 0; i < 3u; i++) {
        if (s[i]) {
            add(aSide, i);
        }
    }
    for (uint8_t i = 0; i < 5u; i++) {
        add(aTab, i);   /* the page's own too: the frame stays on it after the push (owner 12-27) */
    }
    return n;
}

/* Where the frame begins on a page. */
PA_COLD_SEC void land()
{
    s_foc = s_page == pHome ? Foc{s_fld == fI ? aI : aV, 0u} : s_page == pGraph ? Foc{aPlot, 0u} : s_page == pLog && logCount() > 6 ? Foc{aList, 0u} : isSet() ? Foc{aRow, s_sel[s_page]} : Foc{aSide, 0u};
    s_nextMs = 0u;
}

PA_COLD void go(uint8_t p)
{
    cancel();
    s_back = {aBar, 0u};
    if (p == pBatt || s_page == pBatt) {
        s_bOther = false;
        s_btWant = p == pBatt;   /* the card is read when the page opens */
        battView();
    }
    if (p >= pSource) {
        s_setup = p == pBatt ? (uint8_t)pSource : p > pBatt ? (uint8_t)pSystem : p;
    }
    s_page = p;
    land();
}

/* Before every drawing: what the frame stood on may be gone (a trip cleared, a step deleted, the window live again). */
PA_COLD_SEC void keepFrame()
{
    if (s_back.a == aSide && s_ed.k == Ed::None) {   /* the change is over: back on the key it began from */
        if (s_foc.a == aV || s_foc.a == aI) {
            s_foc = s_back;
        }
        s_back = {aBar, 0u};
    }
    if (s_foc.a == aRow) {
        s_foc.i = s_sel[s_page];
    }
    Foc           o[kStops];
    const uint8_t n = stops(o);
    for (uint8_t k = 0; k < n; k++) {
        if (o[k] == s_foc) {
            return;
        }
    }
    land();
}

PA_COLD void moveFrame(int d)
{
    keepFrame();
    Foc           o[kStops];
    const uint8_t n = stops(o);
    int           k = 0;
    while (k < n - 1 && !(o[k] == s_foc)) {
        k++;
    }
    s_foc    = o[clampI(k + d, 0, n - 1)];
    s_nextMs = 0u;
    if (s_foc.a == aV || s_foc.a == aI) {
        s_fld = s_foc.a == aV ? fV : fI;
    } else if (s_foc.a == aRow) {
        uint8_t rowsN = s_steps;
        if (s_page != pSweep) {
            (void)rows(s_page, rowsN);
        }
        moveSel(s_page, s_foc.i - s_sel[s_page], rowsN, rowVis(s_page));
    }
}

PA_COLD void startView(Ed k, int32_t old)
{
    s_ed     = Edit();
    s_ed.k   = k;
    s_ed.f   = fNone;
    s_ed.old = old;
    s_msgMs  = 0u;
}

PA_COLD void ask(uint8_t q)
{
    startView(Ed::Ask, 0);
    s_ed.q = q;
}

PA_COLD void answer()
{
    const uint8_t q   = s_ed.q;
    const bool    yes = s_ed.val != 0;
    s_ed.k            = Ed::None;
    if (q == qZero) {
        (void)send(kZero, yes ? 1u : 0u);   /* Quick, Full */
    } else if (yes) {
        switch (q) {
        case qOut: (void)send(kOut, 1u); break;
        case qRun: sweepKey(); break;
        case qBatt: s_bSend = 2u; battFlush(); break;
        case qDis: (void)send(kDisRelay, 1u); break;
        case qReboot: (void)send(kReboot, 0u); break;
        case qFactory: (void)send(kFactory, 0u); break;
        case qReset: resetAll(); break;
        case qTotals: resetTotals(); break;
        default: s_logN = 0u; s_top[pLog] = 0u; break;
        }
    }
}

/* ENTER and the push while something is edited. */
PA_COLD void accept()
{
    if (s_ed.k == Ed::Ask) {
        answer();
    } else if (s_ed.k > Ed::Ask) {
        s_ed.k = Ed::None;   /* it moved at once */
    } else {
        apply();
    }
}

PA_COLD void press(uint8_t k);

/* A side key by the knob. What cannot be taken back, or switches the output on, asks first. */
PA_COLD void sidePush(uint8_t i)
{
    if (s_page == pHome && i == 2u) {
        if ((s_st.flags & kZeroed) != 0u) {
            (void)send(kZero, 0u);   /* takes it off */
        } else {
            ask(qZero);
        }
    } else if (s_page == pStats && i == 2u) {
        ask(qTotals);
    } else if (s_page == pLog && i == 1u) {
        ask(qLog);
    } else if (s_page == pSystem && i == 0u) {
        ask(qReset);
    } else if (s_page == pSweep && i == 0u && !sweeping() && s_st.trip == 0u) {
        ask(qRun);
    } else {
        press((uint8_t)(kSide1 + i));
    }
}

/* The push, and ENTER, with nothing being edited. */
PA_COLD void openFrame()
{
    keepFrame();
    switch (s_foc.a) {
    case aBar:
        if (s_st.trip != 0u) {
            (void)send(kClearTrip, 0u);
        } else if ((s_st.flags & (kOn | kStarting)) != 0u) {
            s_off = !send(kOut, 0u);
        } else {
            ask(qOut);
        }
        break;
    case aV:
    case aI:
        if (s_fld == fV && s_st.batt != kBattOff) {
            go(pBatt);
        } else {
            openNum(s_fld);
        }
        break;
    case aRow:
        if (s_page != pSweep) {
            openRow(-1);
        } else if (sweeping()) {
            say("Stop the sequence first");
        } else {
            startOpt(fSwk);
        }
        break;
    case aPlot: startView(Ed::Span, s_win); break;
    case aLive:
        if (heldNow()) {
            goLive();
        } else {
            pauseNow();
        }
        break;
    case aAvg: s_mean = !s_mean; break;
    case aList: startView(Ed::List, 0); break;
    case aCharge:
    case aEnergy: resetOne(s_foc.a == aEnergy); break;
    case aSide:
        if (s_page == pHome && s_foc.i < 2u && (s_foc.i == 1u || s_st.trip == 0u)) {   /* SET V, SET I: as the fields themselves, and back */
            const Foc was = s_foc;
            s_fld         = was.i == 0u ? fV : fI;
            s_foc         = {(uint8_t)(was.i == 0u ? aV : aI), 0u};
            openFrame();
            if (s_page == pHome && s_ed.k != Ed::None) {
                s_back = was;
            }
        } else {
            sidePush(s_foc.i);
        }
        break;
    default: {   /* a page of the bottom row: the frame stays there, so the next turn goes on along the row */
        const uint8_t p = isSet() ? (uint8_t)(pSource + s_foc.i) : s_foc.i == 4u ? s_setup : s_foc.i;
        if (p == s_page) {
            land();   /* pushed again: into the page */
        } else {
            go(p);
            s_foc = {aTab, (uint8_t)(isSet() ? p - pSource : p)};
        }
        break;
    }
    }
}

/* A long push: out of an edit unchanged, else Home. */
PA_COLD void back()
{
    if (s_ed.k != Ed::None) {
        cancel();
        say("Not changed");
    } else if (s_page == pBatt && s_bOther) {
        battKey(true);
    } else if (s_page != pHome) {
        go(isSub() ? (uint8_t)pSystem : (uint8_t)pHome);   /* one step back: the frame is on the row that opened it */
    } else {
        s_fld = fV;
        land();
    }
}

/* The push acts when it is let go, so a long one is never a short one first. Turning while it is down does nothing: a
 * finger that presses often turns a detent too. */
PA_COLD void pushKey(uint8_t kind)
{
    s_pMs = 0u;
    if (kind == kDown) {
        s_pDown = true;
        s_pLong = false;
        s_pRep  = 0u;
        return;
    }
    if (!s_pDown) {
        return;
    }
    if (kind == kLong) {
        s_pLong = true;
        back();
    } else if (kind == kRepeat) {
        s_pRep++;
        if ((s_st.flags & (kOn | kStarting)) == 0u) {
            return;
        }
        if (s_pRep == CFG_UI_HOLD_WARN_REP) {
            say("Keep holding: output off");
        } else if (s_pRep == CFG_UI_HOLD_OFF_REP) {
            cancel();
            s_off = !send(kOut, 0u);
        }
    } else {
        s_pDown = false;
        if (s_pLong) {
            return;
        }
        if (s_ed.k != Ed::None) {
            accept();
        } else {
            openFrame();
        }
    }
}

PA_COLD void press(uint8_t k)
{
    if (k != kSide1) {
        s_sureMs = 0u;
    }
    if (k == kOutput) {
        return;   /* V5F acts on it itself */
    }
    if (s_ed.k > Ed::Ask && k == kEnter && (s_st.trip != 0u || (heldNow() && !s_paused))) {
        s_ed.k = Ed::None;   /* these come first, also with a cursor under the knob */
    }
    if (s_ed.k >= Ed::Ask && k != kEnter) {   /* a question or a view moved by the knob: its own keys, else it is over */
        const bool ask = s_ed.k == Ed::Ask, yes = ask && isSet() && k == kSide1;
        if (yes) {
            answer();
            return;
        }
        if (ask) {
            cancel();
        }
        s_ed.k = Ed::None;
        if (ask && (k == kDel || (k == kSide3 && s_page == pHome) || (k == kSide2 && isSet()))) {
            return;
        }
    }
    if (k <= kSoft5) {
        go(isSet() ? (uint8_t)(pSource + k) : k == kSoft5 ? s_setup : k);
        return;
    }
    const bool digit = k == kDot || (k >= kDigit0 && k <= kDigit9);
    if (s_ed.k != Ed::None) {
        if (k == kEnter) {
            accept();
        } else if (s_page == pHome && k >= kSide1 && k <= kSide3) {
            const uint8_t f = k == kSide1 ? fV : fI;
            if (k == kSide3) {
                cancel();
            } else if (f != s_ed.f) {
                const bool lost = s_ed.k == Ed::Type ? s_ed.n != 0u : s_ed.val != s_ed.old;
                s_fld = f;
                startNum(f);
                land();
                if (lost) {
                    say(f == fI ? "Voltage not changed" : "Current not changed");
                }
            }
        } else if (k == kSide1) {
            apply();
        } else if (k == kSide2) {
            cancel();
        } else if (k == kSide3) {
            go(pHome);
        } else if (s_ed.f == fBchem && k > kDigit0 && k <= kDigit9) {
            if (k - kDigit0 <= (int)s_btN) {
                s_ed.val = k - kDigit0 - 1;
                apply();
            }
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
        go(pHome);
        return;
    }
    if (k == kEnter) {
        if (heldNow()) {
            goLive();
        } else if (s_moved) {
            openFrame();   /* the same as the push */
        } else if (isSet()) {
            s_foc = {aRow, s_sel[s_page]};
            openFrame();
        } else if (s_page == pGraph) {
            pauseNow();
        }
        return;
    }
    if (!isSet() && s_page != pHome && k >= kSide1 && k <= kSide3) {
        s_foc = {aSide, (uint8_t)(k - kSide1)};   /* the knob goes on from the key */
    }
    switch (s_page) {
    case pHome:
        if (digit) {
            startNum(s_fld);
            startType();
            typeKey(k);
            land();
        } else if (k == kSide1 || k == kSide2) {
            s_fld = k == kSide1 ? fV : fI;
            startNum(s_fld);
            land();
        } else if (k == kSide3) {
            s_zDown = true;   /* released: quick. Held: full, see tick() */
            s_zMs   = 0u;
        }
        break;
    case pGraph:
        if (k == kDot) {
            if (heldNow()) {
                goLive();
            } else {
                pauseNow();
            }
        } else if (k == kSide1) {
            s_tr = (uint8_t)((s_tr + 1u) & 3u);
        } else if (k == kSide2) {
            if (s_tr == 2u) {
                say("Voltage is always linear");
            } else {
                s_lin = !s_lin;
            }
        } else if (k == kSide3) {
            s_cur = (uint8_t)((s_cur + 1u) % 3u);
            if (s_cur != 0u) {
                pauseNow();
                startView(Ed::Cur, (int32_t)(s_cur == 1u ? s_ca : s_cb));   /* the knob moves it */
            }
        }
        break;
    case pStats:
        if (k == kSide1) {
            s_show = (uint8_t)((s_show + 1u) % 3u);
        } else if (k == kSide2 && s_cur != 0u) {
            s_cur = 0u;   /* the app's Clear selection */
        } else if (k == kSide2) {
            s_time = (uint8_t)((s_time + 1u) % (PanelData::kWindows + 1u));
        } else if (k == kSide3) {
            resetTotals();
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
    case pSweep:
        if (k == kSide1) {
            sweepKey();
        } else if (k != kSide2 && k != kDel) {
            break;
        } else if (sweeping()) {
            say("Stop the sequence first");
        } else if (k == kSide2) {
            addStep();
        } else {
            delStep();
        }
        break;
    default:
        if (digit && s_page == pBatt && battRun()) {
            s_sel[pBatt] = 0u;   /* a number is the charge */
        }
        if (digit) {
            openRow(k);
            s_foc = {aRow, s_sel[s_page]};
        } else if (k == kSide1 && (s_page == pSource || s_page == pLimits || isSub())) {
            openRow(-1);   /* EDIT: without a trip, that is above */
            s_foc = {aRow, s_sel[s_page]};
        } else if (s_page == pBatt && (k == kSide1 || (k == kSide2 && (canPause() || s_bOther)))) {
            battKey(k == kSide2);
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
                resetAll();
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
    moveFrame(d);
    if (!s_told) {
        s_told = true;
        say("Turn: move  Push: open  Hold: back");
    }
}

/* ---- the display list ---- */

enum Kind : uint8_t { iFill = 0, iBox, iText, iDisc, iCurve, iDash, iMini };
enum Size : uint8_t { z23 = 0, z32, z54, zLab, z19, z17 };   /* zLab: 23 px with 1 px between letters */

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
union {
    uint32_t hash[kItems];   /* refresh(), after the list is made */
    alignas(4) uint16_t mean[288];   /* trace(), a column each: 0 none */
} s_tmp;
uint16_t s_wasN;

const Fonts::Font &font(uint8_t z) { return z == z54 ? Fonts::kXL : z == z32 ? Fonts::kValue : z == zLab ? Fonts::kLabel : z == z19 ? Fonts::kSmall : z == z17 ? Fonts::kTiny : Fonts::kText; }
int baseOf(uint8_t z) { return z == z54 ? 48 : z == z32 ? 29 : z == z19 ? 17 : z == z17 ? 15 : 20; }   /* CSS top of the text to its baseline: 0.9 em */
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
    bool        next;          /* hot is only the digit the next push takes: gray bar */
    Rich() : hot{0, 0}, u(nullptr), caret(false), all(false), next(false) {}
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
        const int x1 = textAt(x, base, r.hot, z32, r.next ? c : hot());
        fill(x, y + 35, x1 - x, 3, r.next ? kMuted : kAccent);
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
Rich number(uint8_t f, int32_t x, bool editing, bool next = false)
{
    Rich      r;
    const Val v = fmt(f, editing ? s_ed.val : x);
    r.u         = v.u;
    r.next      = next && !editing;
    if (!editing && !next) {
        r.a = Str<16>(v.v.s);
        return r;
    }
    if (editing && s_ed.k == Ed::Type) {
        r.a     = Str<16>(s_ed.txt);
        r.caret = typedDigits() < maxDigits(f);
        return r;
    }
    Str<16>   a(v.v.s);
    int       dot = a.n;
    for (int i = 0; i < a.n; i++) {
        dot = a.s[i] == '.' ? i : dot;
    }
    const int k = (editing ? s_ed.exp : s_next[f]) + (isAmp(f) ? 3 : 0);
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
/* Set with the knob just now, the frame still on it: the digit the next push takes is marked. */
PA_COLD_SEC bool nextOn(uint8_t f)
{
    uint8_t n;
    return s_next[f] != kNum[f].e0 && s_ed.k == Ed::None && (s_page == pHome ? f == s_fld : s_foc.a == aRow && rows(s_page, n)[s_sel[s_page]] == f);
}
Rich field(uint8_t f) { return number(f, get(f), s_ed.k != Ed::None && s_ed.f == f, s_nextMs != 0u && nextOn(f)); }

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
void side(uint8_t i, const char *a, const char *b = "", KeyLook l = kPlain, int q = -1, const char *third = "")
{
    static const int16_t kY[3] = {2, 99, 196}, kH[3] = {93, 93, 91};
    const bool           f = l == kFull, foc = focused();
    const int            y = kY[i], h = kH[i];
    card(388, y, 90, h, f ? kAccent : kRule, f ? (foc ? kRaised : kAccent) : kSurface);
    if (f && foc) {
        fill(389, y + h - 3, 88, 2, kAccent);
    }
    const uint16_t c  = f && !foc ? kGround : l == kFaint ? kDim : kText;
    const int      ty = third[0] != '\0' ? y + 6 : b[0] != '\0' ? y + (h - 51) / 2 : y + (h - 23) / 2;
    if (third[0] != '\0') {
        putMid(388, 90, ty + 53, third, z23, f && !foc ? kGround : kText);
    }
    putMid(388, 90, ty, a, z23, c);
    if (b[0] != '\0') {
        putMid(388, 90, ty + 28, b, z23, f && !foc ? kGround : q >= 0 ? qc((uint8_t)q) : kMuted);
    }
}

void tabs()
{
    static const char *const kMain[] = {"HOME", "GRAPH", "STATS", "LOG", "SETUP"}, *const kSet[] = {"OUTPUT", "SEQ", "LIMITS", "I/O", "SYSTEM"};
    const uint8_t            sel     = s_page == pBatt ? (uint8_t)0u : isSub() ? (uint8_t)(pSystem - pSource) : isSet() ? (uint8_t)(s_page - pSource) : s_page;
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

/* The question of a push, and its two answers. The first one is the safe one. */
PA_COLD_SEC void question()
{
    static const char *const kAsk[] = {"Output on?", "Run, output on?", "Reset all settings?", "Reset totals?", "Clear the log?", "Zero the current", "Start the battery?", "Discharge now?", "Restart, output off?", "Reset, output off?"};
    const bool               zero = s_ed.q == qZero;
    const char *const        w[]  = {zero ? "Quick" : "No", zero ? "Full" : "Yes"};
    (void)put(12, 2, kAsk[s_ed.q]);
    int right = 380;
    for (int k = 1; k >= 0; k--) {
        const bool s = s_ed.val == k;
        right -= pill(right, 1, w[k], true, s ? kAccent : kRule, s ? kAccent : kGround, s ? kGround : kText) + 6;
    }
}

/* The frame of the knob: white where it stands, orange and wider on what it changes. */
PA_COLD_SEC void frame()
{
    int           x = 4, y = 1, w = 380, h = 25;
    const bool    ed = s_ed.k != Ed::None;
    if (s_hid && !ed) {
        return;
    }
    const uint8_t a  = s_ed.k == Ed::Ask ? (uint8_t)aBar : s_foc.a;
    switch (a) {
    case aBar: w = !ed && s_msgMs == 0u && s_barW != 0 ? s_barW : w; break;
    case aV:
    case aI: y = a == aV ? 28 : 116; h = 84; break;
    case aRow: {
        const int k = s_foc.i - s_top[s_page];
        if (s_page == pBatt && battRun()) {
            x = 4 + k * 192;
            y = 245;
            w = 188;
            h = 41;
        } else if (s_page == pSweep) {
            y = 29 + k * 85 / 2;
            h = 42;
        } else {
            uint8_t n;
            (void)rows(s_page, n);
            y = rowY(s_page) + k * 43;
            w = n > rowVis(s_page) ? 374 : 380;
            h = 41;
        }
        break;
    }
    case aLive:
        x = s_page == pStats ? 4 : s_liveX;
        y = s_page == pStats ? 28 : 257;
        w = s_page == pStats ? 188 : s_liveW;
        h = s_page == pStats ? 84 : 27;
        break;
    case aAvg: x = 8; y = 257; w = width(which(), z23) + 10; h = 27; break;
    case aCharge:
    case aEnergy: x = a == aCharge ? 4 : 196; y = 204; w = 188; h = 82; break;
    case aSide:
        if (s_ed.k != Ed::Cur) {
            x = 388;
            y = s_foc.i == 0u ? 2 : s_foc.i == 1u ? 99 : 196;
            w = 90;
            h = s_foc.i == 2u ? 91 : 93;
            break;
        }
        [[fallthrough]];
    case aPlot:
    case aList: y = 28; w = s_page == pLog ? 374 : 380; h = 258; break;
    default: x = 2 + s_foc.i * 96; y = 290; w = 92; h = 28; break;
    }
    if (ed && s_ed.f == fBchem) {   /* its list */
        x = 4;
        w = 380;
        y = 29 + (s_ed.val > 9 ? 9 : s_ed.val < 0 ? 0 : (int)s_ed.val) * 25;
        h = 27;
    }
    const uint16_t c = ed ? kAccent : kText;
    const int      t = ed ? 3 : 2;
    fill(x, y, w, t, c);
    fill(x, y + h - t, w, t, c);
    fill(x, y + t, t, h - 2 * t, c);
    fill(x + w - t, y + t, t, h - 2 * t, c);
}

bool        lanUp() { return s_set.lanLink != 0u && s_st.ip != 0u; }
const char *usbName() { return s_st.usb == 2u ? "USB 3.0" : s_st.usb == 1u ? "USB 2.0" : nullptr; }

void bar()
{
    s_barW = 0;
    if (s_msgMs != 0u || s_ed.k != Ed::None) {
        card(4, 1, 380, 25, kAccent, kRaised);
        if (s_ed.k == Ed::Ask) {   /* before any message: its answer switches things */
            question();
            return;
        }
        if (s_msgMs != 0u) {
            Text t = s_msg;
            while (t.n != 0u && width(t.s, z23) > 364) {   /* a reason from the main core may be long */
                t.s[--t.n] = '\0';
            }
            (void)put(12, 2, t.s);
            return;
        }
        if (s_knob && s_ed.k != Ed::Type) {
            (void)put(12, 2, s_ed.k >= Ed::Ask || s_ed.k == Ed::Pct ? "Turn: change   Push: done" : "Turn: change   Push: set");
            return;
        }
        const int x = put(12, 2, s_ed.k == Ed::Type ? "Then press " : isNum(s_ed.f) ? kNum[s_ed.f].type : "Turn the knob, then ");
        (void)put(x, 2, "ENTER", z23, hot());
        return;
    }
    if (s_st.trip != 0u) {
        card(4, 1, 380, 25, kDanger, kDanger);
        (void)put(12, 2, faultName(s_st.trip));
        putR(376, 2, !s_knob ? "ENTER clears" : s_foc.a == aBar ? "Push: clear" : "Clear");
        return;
    }
    if (((s_st.faultsHi >> (FAULT_DISTURBED - 32u)) & 1u) != 0u) {   /* the output key's light still says on or off */
        card(4, 1, 380, 25, kDanger, kDanger);
        (void)put(12, 2, "Disturbed. Restart the unit.");
        return;
    }
    if ((s_st.alert & kWeakUsb) != 0u) {
        card(4, 1, 380, 25, kDanger, kDanger);
        (void)put(12, 2, "Weak charger. Use 20 V 3 A.");
        return;
    }
    const bool foc = focused();
    const bool both = s_st.usb != 0u && lanUp();   /* two cables: short words at the left */
    int left = 4;   /* right edge of what stands at the left */
    const auto first = [&](int w) { s_barW = (int16_t)w; return w; };
    if (on()) {
        const char *const word = (s_st.flags & (kRec | kZeroed)) == (kRec | kZeroed) || s_st.batt != kBattOff || both ? "ON" : "OUTPUT ON";   /* room for both, or for BATT */
        const int w = first(foc ? pill(4, 1, word, false, kOk, kGround, kText, true, kOk) : pill(4, 1, word, false, kAccent, kAccent, kGround));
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
        if (s_st.zeroPct != 0u && (s_st.flags & kStarting) == 0u) {   /* by itself, output off */
            Text z(both ? "ZERO " : "ZEROING ");
            z.num(s_st.zeroPct, 0u).add(" %");
            left += first(pill(4, 1, z.s, false, kAccent, kAccTint, kAccent));
        } else {
            left += first(pill(4, 1, (s_st.flags & kStarting) != 0u ? "STARTING" : both ? "OFF" : "OUTPUT OFF", false, kRule, kGround, kMuted));
        }
    }
    if (s_st.batt != kBattOff && left + 6 + 14 + width("BATT", z23) < 384 - 131) {   /* 131: the input voltage and a gap */
        left += 6;
        left += pill(left, 1, "BATT", false, qc(PanelData::kV), kGround, qc(PanelData::kV));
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
    /* The ways to the PC, one label: two did not fit beside OUTPUT OFF (owner 12-28) */
    const char *way = s_st.usb == 2u ? "USB3" : s_st.usb == 1u ? "USB2" : lanUp() ? "LAN" : nullptr;
    const char *const all = s_st.usb == 2u ? "USB3+LAN" : "USB2+LAN";
    if (both && fits(all, false)) {
        way = all;
    }
    if (way != nullptr && fits(way, false)) {
        right -= pill(right, 1, way, true, kOk, kOkTint, kOk) + 6;
    }
    if ((s_st.flags & kZeroed) != 0u && fits("ZERO", false)) {
        right -= pill(right, 1, "ZERO", true, kRule, kGround, kText) + 6;
    }
    if (s_st.tempDc > -500 && s_st.tempDc < 2000) {
        Text c;
        const int32_t d = s_st.tempDc;
        if (d <= -5) {   /* rounds to -1 or less */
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

PA_COLD_SEC Val value(uint8_t q, int64_t nano, uint8_t digits = 4u)
{
    static const PanelText::Unit kU[] = {PanelText::kA, PanelText::kV, PanelText::kW};
    if (nano == PanelData::kNone) {
        return kNoValue;
    }
    if (q != PanelData::kV && digits >= 4u && (s_set.range & 3u) > 1u) {   /* a fixed range: every figure is from it. AUTO: a mean may be from all three */
        return PanelText::ranged(nano, s_set.range & 3u, kU[q]);
    }
    if (q == PanelData::kI) {
        return digits >= 4u ? PanelText::reading(nano) : PanelText::current(nano, digits, (s_set.range & 3u) <= 1u);   /* beside a lane or a cursor: three figures */
    }
    return q == PanelData::kV && nano >= 999500000 ? PanelText::volt((uint64_t)nano) : PanelText::eng(nano, digits, kU[q]);
}
PA_COLD_SEC Val chargeOf(int64_t nc) { return s_set.units != 0u ? PanelText::eng(divSigned(nc, 3600u), 4u, PanelText::kAh) : PanelText::eng(nc, 4u, PanelText::kC); }
Val energyOf(int64_t nj) { return s_set.units != 0u ? PanelText::eng(divSigned(nj, 3600u), 4u, PanelText::kWh) : PanelText::eng(nj, 4u, PanelText::kJ); }
Val energy() { return energyOf(s_st.nJ); }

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
    rich(x + 9, y + 41, r, richW(r, z32, true) > 175 ? z23 : z32, q >= 0 ? qc((uint8_t)q) : kText);
}


/* What a counter's tile says at its right: under the knob what the push does. */
Text counterNote(uint8_t at)
{
    return s_foc.a == at && s_knob && !s_hid ? Text("Reset") : at == aEnergy ? runTime() : Text("");
}

/* ---- Home ---- */

Str<16> battName(const Pick &p);

constexpr int kSetX = 247;   /* the right column: "LIMIT OCP 0.05" just fits */
/* The trip in the unit, "OVP 4.25". It always holds one: at the highest nobody set it, 0. */
void tripNote(int y, uint8_t f, const char *l2)
{
    const bool     volt = f == fV;
    const uint32_t m    = volt ? s_set.ovpMv : s_set.overMa;   /* mV, mA */
    Str<16>        t(volt ? "OVP " : "OCP ");
    if (m == 0u || m >= (volt ? CFG_OVP_LIMIT_MAX_MV : CFG_ISET_MAX_MA)) {
        t.add('0');
    } else if (m < 5u) {   /* 0.00 would read as not set */
        t.num(m).add("mA");
    } else {
        t.num((m + 5u) / 10u, 2u);
    }
    const int  w    = width(l2, zLab);
    const bool over = w > 60;   /* BATTERY, FOLD AT: no room beside it, the trip stands over it */
    label(kSetX, over ? y + 20 : y + 14, l2);
    (void)put(kSetX + (over ? 0 : w + 4), over ? y + 3 : y + 19, t.s, z17, kDanger);
}

void readout(int y, const char *n, uint8_t q, const Val &v, const char *l2, uint8_t f)
{
    const bool sel = (s_ed.k != Ed::None ? s_ed.f : s_fld) == f;
    card(4, y, 380, 84, sel && !(s_knob && s_ed.k == Ed::None) ? kAccent : kRule);   /* with keys: where the digits go. The knob has its frame */
    label(13, y + 7, n, q);
    const int x = put(11, y + 30, v.v.s, z54, qc(q));
    if (x + 9 + width(v.u, z32) < 238) {
        (void)put(x + 9, y + 49, v.u, z32, kMuted);
    } else {   /* "999.999 mA": the small unit stays left of the line */
        (void)put(x + 4, y + 56, v.u, z23, kMuted);
    }
    fill(241, y + 9, 1, 66, kRule);
    if (f == fV && s_st.batt != kBattOff && !(s_ed.k != Ed::None && s_ed.f == fV)) {   /* the battery sets it: its charge */
        tripNote(y, f, s_st.batt == kBattPaused ? "PAUSED" : s_st.batt == kBattEmpty ? "EMPTY" : l2);
        uint32_t   cells = 1u;
        const Pick p = battUnit();
        Text t(battName(p).s);
        t.add(' ').num((s_st.battSoc + 50u) / 100u).add(" %");
        if (battType(p.mv, cells) >= 0 && width(t.s, z23) <= 133) {   /* the app's bar: "NMC 87 %" */
            const bool big = width(t.s, z32) <= 129;
            (void)put(kSetX, big ? y + 42 : y + 47, t.s, big ? z32 : z23, qc(q));
        } else {
            rich(kSetX, y + 42, number(fSoc, (int32_t)s_st.battSoc * 10, false), z23, qc(q));
        }
        return;
    }
    tripNote(y, f, l2);
    rich(kSetX, y + 42, field(f), z23, kText);   /* "0001.0 mA": the ampere digit under the knob, the value small */
}

/* The voltage and current as shown, dashes while there is none. true in [0], [1]: there is one. */
void readings(Val &v, Val &i, bool (&ok)[2])
{
    ok[0] = s_dispOk && (s_st.flags & kVoltOk) != 0u;
    ok[1] = s_dispOk && s_disp.i.mean != PanelData::kNone;
    v     = PanelText::volt((uint64_t)s_disp.v.mean);
    i     = PanelText::ranged(ok[1] ? s_disp.i.mean : 0, rangeOf(), PanelText::kA);
    if (!ok[0]) {
        v.v = Str<16>("-.----");
    }
    if (!ok[1]) {
        i.v = Str<16>("-.--");
    }
}

void home()
{
    Val  v, i;
    bool ok[2];
    readings(v, i, ok);
    const bool vOk = ok[0], iOk = ok[1];
    readout(28, "VOLTAGE", PanelData::kV, v, s_st.batt != kBattOff && !(s_ed.k != Ed::None && s_ed.f == fV) ? "BATTERY" : "SET", fV);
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
    tile(196, 204, 82, "ENERGY", -1, energy(), counterNote(aEnergy).s);
    const bool ed = s_ed.k != Ed::None;
    if (s_st.trip != 0u && !ed) {
        side(0, "CLEAR", "TRIP", kFull);
    } else {
        side(0, "SET V", "", ed && s_ed.f == fV ? kFull : kPlain);
    }
    side(1, "SET I", "", ed && s_ed.f == fI ? kFull : kPlain);
    side(2, ed ? "CANCEL" : "ZERO", ed && s_knob ? "HOLD" : "");
}

/* ---- curves: per column the rows a line covers, in 1/16 px ---- */

constexpr int kCols = 288;
constexpr uint8_t kCutTop = 1u, kCutLow = 2u, kNotMeas = 4u;   /* a column's marks */
struct Curve {
    int16_t  x0;                  /* first column */
    int16_t  n;
    int16_t  y0, y1;              /* the lane */
    uint16_t a[kCols], b[kCols];  /* top and bottom, b 0 = nothing here */
    uint8_t  mk[kCols];           /* bits 0..2 the marks; 3..7 where the samples' mean is from b (1) to a (7, with band 31), 0 = drawn solid */
    uint8_t  fade;                /* 0 solid to 15: how far the columns show time */
    uint8_t  pad;
    uint16_t band;                /* Axis::band */
};
static_assert(sizeof(Curve) % 4u == 0u, "cleared by the word");
alignas(4) Curve s_store[4];
Curve *s_curve[3] = {&s_store[0], &s_store[1], &s_store[2]};   /* as drawn */
Curve *s_new = &s_store[3];                           /* the one being made: take() swaps it in, nothing is copied */
struct Box { int16_t x0, y0, x1, y1; } s_box[3] = {{1, 0, 0, 0}, {1, 0, 0, 0}, {1, 0, 0, 0}};   /* what changed in each and is not marked, x1 < x0: nothing */

#if defined(__GNUC__)
#define NOINLINE __attribute__((noinline))
typedef uint32_t __attribute__((may_alias)) Word;
#else
#define NOINLINE
typedef uint32_t Word;
#endif
/* memset goes by the byte. p and n on a word */
NOINLINE void clearWords(void *p, size_t n, uint32_t v)
{
    for (Word *w = static_cast<Word *>(p); n >= 4u; n -= 4u) {
        *w++ = v;
    }
}

void curveBegin(int x0, int x1, int y0, int y1)
{
    Curve &c = *s_new;
    clearWords(&c, sizeof(c), 0u);
    c.x0 = (int16_t)x0;
    c.n  = (int16_t)(x1 - x0 + 1);
    c.y0 = (int16_t)y0;
    c.y1 = (int16_t)y1;
}

GFX_INLINE void cover(int x, int a, int b)
{
    Curve    &c = *s_new;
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

void markCol(int x, uint8_t f)
{
    const int k = x - s_new->x0;
    if (k >= 0 && k < s_new->n) {
        s_new->mk[k] |= f;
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
        const int n = (x | 15) + 1 < x1 ? (x | 15) + 1 : x1, q = n == x1 ? y1 : y0 + dy * (n - x0) / dx;
        cover(x >> 4, (y < q ? y : q) - half, (y < q ? q : y) + half);
        x = n;
        y = q;
    }
}

/* Zoomed out, as the app (state/plotmath.ts fadeOf): more than half the columns tall, each hides a waveform. */
void shade()
{
    Curve &c = *s_new;
    int    k = 0, tall = 0;
    for (int i = 0; i < c.n; i++) {
        if (c.b[i] != 0u) {
            k++;
            tall += c.b[i] - c.a[i] > 14 * 16 ? 1 : 0;
        }
    }
    const int f = k < 2 ? 0 : (tall * 1000 / k - 500) / 20;   /* 0.5 to 0.8 of the columns: 0 to 15 */
    c.fade      = (uint8_t)(f < 0 ? 0 : f > 15 ? 15 : f);
}

/* The mean y of column k's samples, as its share of the column from the bottom. */
void meanAt(int k, uint32_t sum, uint32_t n, int parts)
{
    Curve &c = *s_new;
    if (n != 0u && k >= 0 && k < c.n && c.b[k] > c.a[k]) {
        const int share = clampI(((int)c.b[k] - (int)(sum / n)) * parts / (c.b[k] - c.a[k]), 0, parts);   /* sevenths: finer redraws every column in every frame. A band of noise 31, its mean is a line */
        c.mk[k] |= (uint8_t)((share + 1) << 3);
    }
}

/* The new curve in place of lane l's, and the box of the columns that differ. */
void take(uint8_t l)
{
    Curve &c = *s_curve[l], &n = *s_new;
    int    x0 = 0, x1 = -1, y0 = INT16_MAX, y1 = 0;
    const bool all = c.fade != n.fade || c.band != n.band;
    for (int k = 0; k < kCols; k++) {
        if (c.a[k] == n.a[k] && c.b[k] == n.b[k] && c.mk[k] == n.mk[k] && (!all || n.b[k] == 0u)) {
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
            if ((p->mk[k] & 7u) != 0u) {   /* a mark at the top or the bottom of the lane */
                y0 = p->y0 * 16 < y0 ? p->y0 * 16 : y0;
                y1 = p->y1 * 16 > y1 ? p->y1 * 16 : y1;
            }
        }
    }
    s_new      = &c;
    s_curve[l] = &n;
    if (x1 < 0 || y0 == INT16_MAX) {
        return;
    }
    Box       &b = s_box[l];
    const Box  d = {(int16_t)(n.x0 + (x0 > 4 ? x0 - 4 : 0)), (int16_t)(y0 >> 4),   /* a mark is never left of the first column */
                    (int16_t)(n.x0 + x1 + 4), (int16_t)(y1 >> 4)};
    if (b.x1 < b.x0) {
        b = d;
    } else {   /* not marked yet: both */
        b = {d.x0 < b.x0 ? d.x0 : b.x0, d.y0 < b.y0 ? d.y0 : b.y0, d.x1 > b.x1 ? d.x1 : b.x1, d.y1 > b.y1 ? d.y1 : b.y1};
    }
}

void curve(uint8_t l, int y0, int y1, uint16_t c)
{
    if (Item *i = item(iCurve, s_curve[l]->x0, y0 - 2, s_curve[l]->n, y1 - y0 + 4, c)) {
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

struct Axis {
    uint8_t  q;
    bool     log;
    int64_t  bot, top;   /* linear: the values at the bottom and the top line */
    int64_t  step;       /* linear: from a grid line to the next */
    int      y0, y1;     /* px */
    uint8_t  sh;         /* linear: (top - bot) >> sh is under 2^18 */
    int32_t  keyBot, keyTop;   /* linear: keys under and over these are past the scale */
    int32_t  keyLow;           /* linear: a newest point under this asks for a new scale */
    uint16_t band;             /* the lines are about as high as the noise of a reading: columns up to this, 1/16 px, are drawn weak with their mean in full. 0: not */
    uint32_t t, inv;     /* linear: (top - bot) >> sh, and for divBy() */
};

struct Lane {            /* as drawn last */
    Axis    a;
    int16_t x0, x1;
    uint8_t rows;
} s_lane[3];

/* The app's Y scale (state/steady.ts): grows the moment data leaves it, shrinks only after 3 s of much less. */
struct Steady {
    int64_t  lo, hi, nlo, nhi;
    uint32_t t;
    bool     set;
} s_steady[3];
uint8_t  s_steadyOf = 0xFFu;   /* the window the steady scales are of, and which line: 16 the means */
uint32_t s_clockMs;

/* Lanes whose scale is due, a bit each. Working one out takes 2 ms: the next lane at every reading, in a frame of its own, and at
 * once when a newest point leaves its scale. Bits 3 to 5: still due a round later, then with the list. kFit: none of them stands (a key,
 * a trigger, live again). */
constexpr uint8_t kFit = 0x80u;
uint8_t  s_fit = kFit, s_turn;

void steady(uint8_t q, int64_t dLo, int64_t dHi, int64_t &lo, int64_t &hi)
{
    Steady &s = s_steady[q];
    if (!s.set) {
        s = {lo, hi, lo, hi, s_clockMs, true};
    } else if (dLo < s.lo || dHi > s.hi) {
        s = {lo < s.lo ? lo : s.lo, hi > s.hi ? hi : s.hi, lo, hi, s_clockMs, true};
    } else {
        s.nlo = lo < s.nlo ? lo : s.nlo;
        s.nhi = hi > s.nhi ? hi : s.nhi;
        if (s_clockMs - s.t >= 3000u) {
            if (divSigned(s.nhi - s.nlo, 3u) < divSigned(s.hi - s.lo, 5u)) {   /* under 0.6 of it */
                s.lo = s.nlo;
                s.hi = s.nhi;
            }
            s.nlo = lo;
            s.nhi = hi;
            s.t   = s_clockMs;
        }
    }
    lo = s.lo;
    hi = s.hi;
}

/* n / d without the divide instruction (35 cycles). inv = (2^32 - 1) / d */
inline uint32_t divBy(uint32_t n, uint32_t d, uint32_t inv)
{
    uint32_t q = (uint32_t)(((uint64_t)n * inv) >> 32);
    while (n - q * d >= d) {   /* once at most, or twice */
        q++;
    }
    return q;
}

constexpr int32_t kLogSpan = 5103;   /* six decades */
int32_t logLo(const Axis &a) { return a.q == PanelData::kP ? 3402 : 2551; }   /* 10 uW or 1 uA */

int yOf(const Axis &a, int64_t nano)   /* 1/16 px. Past the scale: its top or bottom line */
{
    const int h = (a.y1 - a.y0) * 16;
    int       d;
    if (a.log) {
        d = (lg2(nano > 0 ? (uint64_t)nano : 1u) - logLo(a)) * h / kLogSpan;
    } else {
        const uint32_t t = (uint32_t)((uint64_t)(a.top - a.bot) >> a.sh);
        uint64_t       x = nano > a.bot ? (uint64_t)(nano - a.bot) >> a.sh : 0u;
        d                = (int)((x > t ? t : (uint32_t)x) * (uint32_t)h / t);
    }
    return a.y1 * 16 - clampI(d, 0, h);
}

/* yOf() of a sample's key, linear: the same result in 32-bit steps. It runs two or three times for every point of every frame. */
int yKey(const Axis &a, int32_t key)
{
    const int h = (a.y1 - a.y0) * 16;
    if (a.log) {
        return yOf(a, PanelData::nano(key, (PanelData::Q)a.q));
    }
    if (key <= a.keyBot || key >= a.keyTop) {   /* on the lines or past them: rare */
        return yOf(a, PanelData::nano(key, (PanelData::Q)a.q));
    }
    uint32_t lo, hi;
    if (a.q == PanelData::kV) {
        const uint64_t v = (uint64_t)(uint32_t)key * 256000u;
        lo = (uint32_t)v;
        hi = (uint32_t)(v >> 32);
    } else {   /* PanelData::unpack() */
        const uint32_t c = (uint32_t)(key < 0 ? -key : key), e = c >> PanelData::kKeyBits, one = 1u << PanelData::kKeyBits;
        const uint32_t m = e == 0u ? c : (c & (one - 1u)) | one, s = e == 0u ? 0u : e - 1u;
        lo = s < 32u ? m << s : 0u;
        hi = s == 0u ? 0u : s < 32u ? m >> (32u - s) : m << (s - 32u);
        if (key < 0) {
            hi = ~hi + (lo == 0u ? 1u : 0u);
            lo = 0u - lo;
        }
    }
    const uint32_t bl = (uint32_t)(uint64_t)a.bot, bh = (uint32_t)((uint64_t)a.bot >> 32);
    hi = hi - bh - (lo < bl ? 1u : 0u);
    lo -= bl;
    const uint32_t x = a.sh == 0u ? lo : (lo >> a.sh) | (hi << (32u - a.sh));   /* inside the scale: under 2^18 */
    return a.y1 * 16 - (int)divBy((x > a.t ? a.t : x) * (uint32_t)h, a.t, a.inv);
}

/* The graph is drawn from the 1 ms steps while they come; the 10 min window always from the readings. Paused: as it was then. */
bool steps() { return s_win < PanelData::kFine && (s_paused ? s_pauseFine : s_quiet < CFG_UI_STEP_OFF_MS); }

/* The column of a sample `ago` ms before the right end, in 1/16 px. */
int xOf(uint32_t ago, int x0, int x1)
{
    const uint32_t span = PanelData::spanMs(s_win), w = (uint32_t)(x1 - x0) * 16u;
    if (span <= 20000u) {
        static uint32_t of = 1u, inv = 0xFFFFFFFFu;
        if (of != span) {
            of  = span;
            inv = 0xFFFFFFFFu / span;
        }
        return x1 * 16 - (int)divBy(ago * w, span, inv);
    }
    return x1 * 16 - (int)(ago / 100u * w / (span / 100u));
}

/* A point as the graph shows it. Avg: false for the one still being made, its mean is of a few ms only and jumps. */
inline bool seen(PanelData::Sample &s, uint32_t half)
{
    if (s_mean) {
        s.lo = s.hi = s.mean;
        return s.ago >= half;
    }
    return true;
}

/* What sets the scale: lowest and highest of every column, as unsigned codes in the order of the values. They are
 * worked out in s_new (a, b, mk) before its curve is made. */
uint16_t toCol(int32_t k, uint8_t q) { return (uint16_t)(q == PanelData::kV ? k : k + 32768); }
int64_t  ofCol(uint32_t c, uint8_t q) { return PanelData::nano(q == PanelData::kV ? (int32_t)c : (int32_t)c - 32768, (PanelData::Q)q); }
constexpr uint8_t kColGap = 1u, kRunEnd = 2u;

/* The k-th of m values from the lowest, without moving them. */
uint32_t kth(const uint16_t *v, int m, int k)
{
    uint32_t lo = 0u, hi = 0xFFFFu;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2u;
        int            n = 0;
        for (int i = 0; i < m; i++) {
            n += v[i] <= mid ? 1 : 0;
        }
        if (n > k) {
            hi = mid;
        } else {
            lo = mid + 1u;
        }
    }
    return lo;
}

/* state/plotmath.ts scaleSpan: a single short peak does not set the scale, a train of pulses does. False: no data. In RAM. */
NOINLINE bool scaleSpan(uint8_t q, int n, int64_t &a, int64_t &b)
{
    constexpr int kPeakPx = 10, kPeakShare = 10;   /* %, */
    uint16_t *const cl = s_new->a, *const ch = s_new->b;
    uint16_t lo = 0xFFFFu, hi = 0u;
    int      m = 0, from = 0;
    for (int i = 0; i < n; i++) {   /* m <= i: the runs are packed to the front in place */
        if (cl[i] <= ch[i]) {
            lo      = cl[i] < lo ? cl[i] : lo;
            hi      = ch[i] > hi ? ch[i] : hi;
            cl[m]   = cl[i];
            ch[m++] = ch[i];
        } else if ((s_new->mk[i] & kColGap) != 0u) {
            if (m > from) {
                s_new->mk[m - 1] |= kRunEnd;
                from = m;
            }
        } else if (m > from) {   /* zoomed in, a column without a sample belongs to the one before it */
            cl[m] = cl[m - 1];
            ch[m] = ch[m - 1];
            m++;
        }
    }
    if (lo > hi) {
        return false;
    }
    s_new->mk[m - 1] |= kRunEnd;
    a = ofCol(lo, q);
    b = ofCol(hi, q);
    if (n < 4 * kPeakPx) {
        return true;
    }
    uint32_t va = 0xFFFFu, vb = 0u;   /* the level held for kPeakPx pixels in a row */
    from = 0;
    for (int end = 1; end <= m; end++) {
        if ((s_new->mk[end - 1] & kRunEnd) == 0u) {
            continue;
        }
        const int k = kPeakPx < end - from ? kPeakPx : end - from;
        for (int i = from; i + k <= end; i++) {
            int      j = i;
            uint32_t up = 0u, dn = 0xFFFFu;
            for (; j < i + k && (va == 0xFFFFu || up < va || dn > vb); j++) {
                up = cl[j] > up ? cl[j] : up;
                dn = ch[j] < dn ? ch[j] : dn;
            }
            if (j == i + k) {
                va = up < va ? up : va;
                vb = dn > vb ? dn : vb;
            }
        }
        from = end;
    }
    const int cut = m * kPeakShare / 100;   /* more than this go past it: a train, up to where that share is */
    int       over = 0, under = 0;
    for (int i = 0; i < m; i++) {
        over += ch[i] > vb ? 1 : 0;
        under += cl[i] < va ? 1 : 0;
    }
    if (over > cut) {
        vb = kth(ch, m, m - 1 - cut);
    }
    if (under > cut) {
        va = kth(cl, m, cut);
    }
    if (va > vb) {
        const uint32_t t = va;
        va = vb;
        vb = t;
    }
    const int64_t na = ofCol(va, q), nb = ofCol(vb, q);
    if (divSigned(b - a, 3u) > divSigned(nb - na, 2u)) {   /* more than 1.5 times: the peaks stay out */
        a = na;
        b = nb;
    }
    return true;
}

/* 1, 2, 2.5, 4 or 5 times a power of ten, the first one of at least x */
PA_COLD_SEC uint64_t niceStep(uint64_t x, uint64_t least)
{
    x = x > least ? x : least;
    for (uint64_t d = 1u;; d *= 10u) {
        static const uint8_t kM[] = {10u, 20u, 25u, 40u, 50u};
        for (uint8_t m : kM) {
            uint32_t       rem;
            const uint64_t s = divSmall(d * m, 10u, &rem);
            if (s >= x && rem == 0u) {
                return s;
            }
        }
    }
}

int64_t downTo(int64_t x, uint64_t step)
{
    uint64_t n = x >= 0 ? (uint64_t)x : (uint64_t)-x + step - 1u, d = step;
    if (d > 0xFFFFFFFFu) {   /* watts: such a step is whole micros */
        n = divSmall(n, 1000u);
        d = divSmall(d, 1000u);
    }
    const int64_t k = (int64_t)PanelText::div64(n, (uint32_t)d);
    return (x >= 0 ? k : -k) * (int64_t)step;
}

/* The least height of a scale of single readings: their noise takes a fifth of it (plotmath.ts leastHeight). top: the highest
 * value, by it the range. */
PA_COLD_SEC int64_t leastSpan(uint8_t q, int64_t top)
{
    static const int64_t kI[] = {16000, 760000, 57500000};   /* nA: 23 times the noise of one reading in LOW, MID and HIGH, rms [V] 26.868 */
    const int64_t uv = s_dispOk ? divSigned(s_disp.v.mean, 1000u) : 0, ma = 1000000;
    uint8_t       r  = s_set.range & 3u;
    if (r == 0u) {   /* AUTO: the range that reads it, power by its current */
        const int64_t c = q == PanelData::kI ? top : uv > 1000 ? divSigned(top * 1000, (uint32_t)divSigned(uv, 1000u)) : 0;
        r = c <= (int64_t)s_set.lowUa * 1000 ? 1u : c <= (int64_t)s_set.midMa * ma ? 2u : 3u;
    }
    const int64_t least = q == PanelData::kI ? kI[r - 1u] : divSigned(kI[r - 1u] * divSigned(uv, 1000u), 1000u);
    return least > 1000 ? least : 1000;
}

/* The scale of a lane: the app's fit (margins, single peaks left out, ends of each track) on round grid lines. */
PA_COLD_SEC Axis axis(uint8_t q, int x0, int x1, int y0, int y1, uint8_t rowsN)
{
    Axis      a = {q, q != PanelData::kV && !s_lin, 0, 0, 0, y0, y1, 0u, 0, 0, 0, 0u, 1u, 0u};
    const int n = x1 - x0 + 1;
    const uint8_t of = (uint8_t)(s_win | (s_mean ? 16u : 0u));
    if (s_steadyOf != of) {
        s_steadyOf = of;
        memset(s_steady, 0, sizeof(s_steady));
    }
    clearWords(s_new->a, sizeof(s_new->a), 0xFFFFFFFFu);
    clearWords(s_new->b, sizeof(s_new->b) + sizeof(s_new->mk), 0u);
    const bool     fine = steps();
    const uint32_t half = PanelData::pointMs(s_win, fine) / 2u;
    PanelData::Walk   w(s_win, fine, (PanelData::Q)q);
    PanelData::Sample s;
    while (w.next(s)) {
        const int c = (xOf(s.ago, x0, x1) >> 4) - x0;
        if (c < 0 || c >= n) {
            continue;
        }
        if (!w.ok) {
            s_new->mk[c] = kColGap;
            continue;
        }
        if (!seen(s, half)) {
            continue;
        }
        const uint16_t lo = toCol(s.lo, q), hi = toCol(s.hi, q);
        s_new->a[c] = lo < s_new->a[c] ? lo : s_new->a[c];
        s_new->b[c] = hi > s_new->b[c] ? hi : s_new->b[c];
    }
    /* least height of the axis, least grid step, and the ends (state/plotmath.ts NO_DATA, AXIS_ENDS) */
    static const int64_t kLeast[] = {CFG_UI_I_SPAN_NA, 20000000, 1000}, kStepMin[] = {5, 1000000, 100};
    static const int64_t kEndLo[] = {-20000000, -500000000, -300000000}, kEndHi[] = {5000000000ll, 20000000000ll, 75000000000ll};
    static const int64_t kNoneHi[] = {3000000000ll, 16000000000ll, 45000000000ll};
    int64_t dLo = 0, dHi = kNoneHi[q];
    const bool have = scaleSpan(q, n, dLo, dHi), single = !s_mean && fine && q != PanelData::kV;
    int64_t    lo = dLo, hi = dHi, least = kLeast[q];
    if (have) {
        if (single) {
            least = leastSpan(q, dHi);
            if (dLo < 0 && dHi > -8 * dLo) {   /* the noise of a coarse range beside a load: the scale begins at 0 */
                lo = dLo = 0;
            }
        }
        const int64_t mag = divSigned(dHi < 0 ? -dHi : dHi, 2500u);
        int64_t       span = dHi - dLo;
        span = span < mag ? mag : span;
        span = span < least ? least : span;
        lo   = dLo - divSigned(span, 10u);
        hi   = dHi + divSigned(span * 2, 5u);
        if (lo < 0 && (dLo >= 0 || q == PanelData::kP)) {
            lo = dLo >= 0 ? 0 : lo;
        }
        if (q == PanelData::kP && lo > 0) {
            lo = 0;
        }
        if (q == PanelData::kV && dLo >= 0) {   /* from 0: a fitted voltage is all noise, redrawn in every frame: under 60 a second */
            lo = 0;
        }
        steady(q, dLo, dHi, lo, hi);
    }
    lo = lo < kEndLo[q] ? kEndLo[q] : lo;
    hi = hi > kEndHi[q] ? kEndHi[q] : hi;
    hi = hi > lo ? hi : lo + kLeast[q];
    uint64_t step = niceStep(PanelText::div64((uint64_t)(hi - lo) + rowsN - 1u, rowsN), (uint64_t)kStepMin[q]);
    for (;;) {
        a.bot = downTo(lo, step);
        if (a.bot + (int64_t)(step * rowsN) >= hi) {
            break;
        }
        step = niceStep(step + 1u, 0u);
    }
    a.step = (int64_t)step;
    a.top  = a.bot + (int64_t)(step * rowsN);
    while (((uint64_t)(a.top - a.bot) >> a.sh) >= (1u << 18)) {
        a.sh++;
    }
    /* the lowest key at or over bot, the highest at or under top: keys are in the order of the values */
    int32_t k[2];
    for (uint8_t end = 0; end < 2u; end++) {
        int32_t from = q == PanelData::kV ? -1 : -32768, to = 65535;   /* from: under it, to: not */
        while (to - from > 1) {
            const int32_t mid = (from + to) / 2;
            const int64_t v   = PanelData::nano(mid, (PanelData::Q)q);
            (v >= a.bot + (end != 0u ? a.top - a.bot + 1 : 0) ? to : from) = mid;
        }
        k[end] = to;
    }
    a.keyBot = k[0];
    a.keyTop = k[1] - 1;
    a.keyLow = single && a.bot == 0 ? PanelData::key(-divSigned(a.top, 8u), (PanelData::Q)q) : a.keyBot;
    a.t      = (uint32_t)((uint64_t)(a.top - a.bot) >> a.sh);
    const uint32_t noise = single && !a.log && have ? (uint32_t)((uint64_t)(least / 2) >> a.sh) * (uint32_t)((y1 - y0) * 16) / a.t : 0u;
    a.band   = noise > 6u * 16u ? (uint16_t)noise : (uint16_t)0u;   /* beside a step or a pulse too: the same noise always looks the same */
    a.inv    = 0xFFFFFFFFu / a.t;
    return a;
}

/* The scale lane l is drawn with: the one that stands, or a new one. */
PA_COLD_SEC Axis axisOf(uint8_t l, uint8_t q, int x0, int x1, int y0, int y1, uint8_t rowsN)
{
    if ((s_fit & (kFit | 8u << l)) == 0u && steps()) {
        return s_lane[l].a;
    }
    s_fit &= (uint8_t)~(9u << l);
    return axis(q, x0, x1, y0, y1, rowsN);
}

/* The curve of lane l: every point where its time puts it, to 1/16 px, so the line moves with every frame. Over a time
 * without a value the line is joined dashed and marked, as the app joins its gaps. A value past the scale is marked. */
void trace(uint8_t l, const Axis &a, int x0, int x1, uint8_t rowsN)
{
    s_lane[l] = {a, (int16_t)x0, (int16_t)x1, rowsN};
    curveBegin(x0, x1, a.y0, a.y1);
    const bool     fine = steps();
    const uint32_t half = PanelData::pointMs(s_win, fine) / 2u;
    uint16_t       left = PanelData::count(s_win, fine);
    int            lastX = -1, lastY = 0;
    bool           gap = false;
    /* The mean of each column, for the shading; only a lane shaded in the last frame, or it is walked once more. */
    bool     means = !a.log && (a.band != 0u || s_curve[l]->fade != 0u);
    int      col = -1;
    uint32_t sum = 0u, sumN = 0u;
    const auto mean = [&](int c, uint32_t y) {
        if (c != col) {
            if (sumN != 0u && col < kCols) {
                s_tmp.mean[col] = (uint16_t)(sum / sumN);
            }
            col = c;
            sum = sumN = 0u;
        }
        sum += y;
        sumN++;
    };
    clearWords(s_tmp.mean, sizeof(s_tmp.mean), 0u);
    PanelData::Walk   w(s_win, fine, (PanelData::Q)a.q);
    PanelData::Sample s;
    while (w.next(s)) {
        left--;
        const int x = xOf(s.ago, x0, x1);
        if (x < x0 * 16) {
            continue;   /* too old */
        }
        if (!w.ok) {
            gap = lastX >= 0;
            continue;
        }
        if (!seen(s, half)) {
            continue;
        }
        const int  yl = yKey(a, s.lo), yh = s.hi == s.lo ? yl : yKey(a, s.hi), c = x >> 4;
        const bool over = !a.log && s.hi > a.keyTop, under = !a.log && s.lo < a.keyBot;
        if (gap) {
            for (int gx = lastX; gx < x; gx += 6 * 16) {
                const int ge = gx + 3 * 16 < x ? gx + 3 * 16 : x;
                seg(gx, lastY + (yl - lastY) * (gx - lastX) / (x - lastX), ge, lastY + (yl - lastY) * (ge - lastX) / (x - lastX), 8);
            }
            for (int gx = lastX >> 4; gx <= c; gx++) {
                markCol(gx, kNotMeas);
            }
            gap = false;
        } else if (lastX >= 0) {
            seg(lastX, lastY, x, yl, 13);
        }
        seg(x, yl, x, yh - 8, 13);
        if (over) {
            markCol(c, kCutTop);
        }
        if (under) {
            markCol(c, kCutLow);
        }
        if (means) {
            mean(c - x0, s.mean == s.lo ? (uint32_t)yl : (uint32_t)yKey(a, s.mean));
        }
        if (left < 2u && (over || (under && s.lo < a.keyLow))) {
            s_fit |= (uint8_t)(1u << l);
        }
        lastX = x;
        lastY = yl;
    }
    shade();
    s_new->band = a.band;
    if (a.log) {   /* tall pulses shaded in every column: under 60 frames a second */
        s_new->fade = 0u;
    }
    if (s_new->fade != 0u || a.band != 0u) {
        if (!means) {   /* shaded from this frame on: once more for the means. The points come in the order of the columns */
            PanelData::Walk again(s_win, fine, (PanelData::Q)a.q);
            while (again.next(s)) {
                const int x = xOf(s.ago, x0, x1);
                if (again.ok && x >= x0 * 16) {
                    mean((x >> 4) - x0, (uint32_t)yKey(a, s.mean));
                }
            }
        }
        mean(kCols, 0u);   /* the last one is done */
        uint16_t was = 0u;   /* a band: a column no point falls in goes on with the mean beside it, or it stands out in full */
        for (int k = 0; k < kCols && a.band != 0u && was == 0u; k++) {
            was = s_tmp.mean[k];
        }
        for (int k = 0; k < s_new->n; k++) {
            const uint16_t y = s_tmp.mean[k] != 0u ? s_tmp.mean[k] : was;
            was              = a.band != 0u ? y : (uint16_t)0u;
            meanAt(k, y, y != 0u ? 1u : 0u, s_new->b[k] - s_new->a[k] <= a.band ? 30 : 6);
        }
    }
    take(l);
}

/* ---- numbers of the graph ---- */

/* Cursor A or B in this window, ms before its right edge. One that was never moved, or is not in it: at its first place. */
uint32_t curMs(uint8_t c)
{
    const uint32_t span = PanelData::spanMs(s_win), x = c == 2u ? s_cb : s_ca;
    return x < span ? x : span / 50u * (c == 2u ? 10u : 35u);
}

/* The points from one time before the right edge to another, both with it. The same twice: that point. */
struct Part {
    int64_t  mean, lo, hi;
    uint32_t ms;       /* covered by values */
};
PA_COLD_SEC Part part(uint8_t q, uint32_t from, uint32_t to)
{
    if (from > to) {
        const uint32_t t = from;
        from = to;
        to   = t;
    }
    const bool     fine = steps();
    const uint32_t each = PanelData::pointMs(s_win, fine);
    Part           r = {0, INT64_MAX, INT64_MIN, 0u};
    int64_t        sum = 0;
    uint32_t       n = 0u;
    PanelData::Walk   w(s_win, fine, (PanelData::Q)q);
    PanelData::Sample s;
    while (w.next(s)) {
        const int32_t start = (int32_t)s.ago - (int32_t)((each + 1u) / 2u);   /* of the point, from its middle */
        if (!w.ok || start + (int32_t)each <= (int32_t)from || start > (int32_t)to) {
            continue;
        }
        const int64_t lo = PanelData::nano(s.lo, (PanelData::Q)q), hi = PanelData::nano(s.hi, (PanelData::Q)q);
        sum += PanelData::nano(s.mean, (PanelData::Q)q);
        r.lo = lo < r.lo ? lo : r.lo;
        r.hi = hi > r.hi ? hi : r.hi;
        n++;
    }
    if (n == 0u) {
        return {PanelData::kNone, PanelData::kNone, PanelData::kNone, 0u};
    }
    const uint32_t cover = n * each;
    r.mean = PanelText::mean(sum, n);
    r.ms   = cover < to - from ? cover : to - from;
    return r;
}

Part between(uint8_t q) { return part(q, curMs(1u), curMs(2u)); }

/* Charge of a current over its time, energy of a power. */
PA_COLD_SEC Val sumOf(uint8_t q, const Part &p)
{
    const int64_t x = divSigned(p.mean * (int64_t)p.ms, 1000u);
    return p.ms == 0u ? kNoValue : q == PanelData::kP ? energyOf(x) : chargeOf(x);
}

/* The graph's number and its name. Avg: the mean of the window from the readings, exact, every sample. Now: as Home shows it.
 * Last: the picture stands still, its newest reading. */
const char *which() { return s_mean ? "Avg" : PanelData::held(s_win) ? "Last" : "Now"; }
PA_COLD_SEC int64_t number(uint8_t q)
{
    if (s_mean) {
        return PanelData::stat(s_win, (PanelData::Q)q).mean;
    }
    if (PanelData::held(s_win)) {
        const uint8_t  w = s_paused ? (uint8_t)0u : s_win;   /* paused: all of them at once, the first has every reading */
        const uint16_t n = PanelData::count(w, false);
        return n != 0u ? PanelData::nano(PanelData::at(w, (uint16_t)(n - 1u)), (PanelData::Q)q, 0u) : PanelData::kNone;
    }
    if (!s_dispOk || (s_st.flags & kVoltOk) == 0u) {
        return PanelData::kNone;
    }
    return (q == PanelData::kV ? s_disp.v : q == PanelData::kI ? s_disp.i : s_disp.p).mean;
}

Text join(const Val &v)
{
    Text t(v.v.s);
    return t.add(' ').add(v.u);
}

/* Beside the three lanes: three figures, volts with three places under 10 V. */
PA_COLD_SEC Text brief(uint8_t q, int64_t x)
{
    if (x == PanelData::kNone) {
        return Text("-");
    }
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

/* A label of the axis: the unit of the largest, the places of the step. Never nA (owner 12-22). */
PA_COLD_SEC Val axisVal(uint8_t q, int64_t x, const Axis &a)
{
    static const char *const kU[3][4] = {{"A", "mA", U_MICRO "A", U_MICRO "A"}, {"V", "mV", U_MICRO "V", U_MICRO "V"}, {"W", "mW", U_MICRO "W", U_MICRO "W"}};
    const int64_t mag = a.top > -a.bot ? a.top : -a.bot;
    const uint8_t i = mag >= 999999999 || q == PanelData::kV ? (mag >= 999999999 ? 0u : 1u) : mag >= 1000000 ? 1u : 2u;
    const uint8_t p = (uint8_t)(9u - 3u * i);   /* 10^p nano in one */
    uint8_t       dec = 0u;
    while (dec < 3u && dec < p) {
        uint32_t unit = 1u;   /* at most 10^9 */
        for (uint8_t k = 0; k < p - dec; k++) {
            unit *= 10u;
        }
        if (PanelText::div64((uint64_t)a.step, unit) * unit == (uint64_t)a.step) {
            break;
        }
        dec++;
    }
    Val            r;
    const uint64_t v = PanelText::roundDiv10((uint64_t)(x < 0 ? -x : x), (uint8_t)(p - dec));
    if (x < 0 && v != 0u) {
        r.v.add('-');
    }
    r.v.num(v, v != 0u ? dec : 0u);
    r.u = kU[q][i];
    return r;
}

/* A time: "350 ms", "7.08 s", "1.5 min", "2 h" (the app's span()). */
PA_COLD_SEC Text timeOf(uint32_t ms)
{
    Text t;
    if (ms < 1000u) {
        return t.num(ms).add(" ms");
    }
    if (ms < 60000u) {
        Str<16> v;
        v.num((ms + 5u) / 10u, 2u);
        PanelText::strip(v);
        return t.add(v.s).add(" s");
    }
    const bool h = ms >= 3600000u;
    Str<16>    v;
    v.num(h ? (ms + 18000u) / 36000u : (ms + 300u) / 600u, 2u);
    PanelText::strip(v);
    return t.add(v.s).add(h ? " h" : " min");
}

/* A time to one point of the graph: "-140 ms", "-1.208 s", "-13.2 s". */
PA_COLD_SEC Text pointTime(uint32_t ms, bool before)
{
    Text t(before && ms != 0u ? "-" : "");
    if (s_win == 0u) {
        return t.num(ms).add(" ms");
    }
    return (s_win == 1u ? t.num(ms, 3u) : t.num(ms / 100u, 1u)).add(" s");
}
PA_COLD_SEC Text apart()
{
    const uint32_t a = curMs(1u), b = curMs(2u), ms = a > b ? a - b : b - a;
    return s_win == 1u ? pointTime(ms, false) : timeOf(ms);
}
PA_COLD_SEC int curX(uint8_t c, int x0, int x1) { return xOf(curMs(c), x0, x1) >> 4; }

/* The app's window names (state/view.ts WINDOWS). */
const char *const kSpan[] = {"200 ms", "2 s", "20 s", "10 min"};
const char *const kRangeName[] = {"", "LOW", "MID", "HIGH"};

PA_COLD_SEC void grid(int x0, int x1, int y0, int y1, uint8_t rowsN)
{
    for (uint8_t i = 0; i <= rowsN; i++) {
        fill(x0, y0 + i * (y1 - y0) / rowsN, x1 - x0, 1, kRule);
    }
    for (uint8_t i = 0; i <= 5u; i++) {
        fill(x0 + i * (x1 - x0) / 5, y0, 1, y1 - y0, kRule);
    }
}

/* The app's cursors: A orange, B blue and dashed. The one the knob moves is wider. */
PA_COLD_SEC void cursors(int x0, int x1, int y0, int y1)
{
    const int xa = curX(1u, x0, x1), xb = curX(2u, x0, x1);
    if (s_cur == 2u) {
        (void)item(iDash, xb - 1, y0, 2, y1 - y0, kBlue);
        fill(xa, y0, 1, y1 - y0, kAccent);
    } else {
        (void)item(iDash, xb, y0, 1, y1 - y0, kBlue);
        fill(xa - 1, y0, 2, y1 - y0, kAccent);
    }
}

const char *const kCurN[] = {"OFF", "A", "B"};
PA_COLD_SEC void cursorKey() { side(2, "CURSOR", kCurN[s_cur], s_cur != 0u ? kFull : kPlain, -1, s_cur != 0u ? pointTime(curMs(s_cur), true).s : ""); }

/* Where the trigger came. */
PA_COLD_SEC void trigLine(int x0, int x1, int y0, int y1)
{
    const int k = PanelData::mark(s_win);
    if (k >= 0) {
        fill(x0 + k * (x1 - x0) / 1000, y0, 1, y1 - y0, kAccent);
    }
}

/* Under the graph: what its numbers and lines are, the window, Live or Paused (the app's two buttons), the range now, the
 * newest end. */
PA_COLD_SEC void timeLine(int x0, int x1)
{
    const bool  h = PanelData::held(s_win), on_ = s_foc.a == aLive && s_knob && !s_hid;
    const char *const end = "0 s";
    Text        left("-");
    (void)put(13, 259, which(), z23, s_mean ? hot() : kText);
    const int   from = put(x0, 259, left.add(kSpan[s_win]).s, z23, kMuted);
    const int   mid = h ? (from + x1 - width(end, z23)) / 2 : (x0 + x1) / 2;
    const char *word = h ? (!s_knob ? "ENTER: live" : on_ ? "Push: live" : s_paused ? "Paused" : "Held") : on_ ? "Push: pause" : "Live";
    const uint16_t c = h ? hot() : on_ ? kMuted : kOk;
    const int      w = width(word, z23);
    s_liveX          = (int16_t)(mid - w / 2 - (!h && !on_ ? 18 : 4));
    s_liveW          = (int16_t)(mid - w / 2 + w + 4 - s_liveX);
    if (!h && !on_) {
        disc(mid - w / 2 - 14, 267, 9, kOk);
    }
    (void)put(mid - w / 2, 259, word, z23, c);
    if (!h && !on_) {
        const char *const r = kRangeName[rangeOf()];
        putR(x1 - 46, 259, r, z23, kMuted);
    }
    putR(x1, 259, end, z23, kMuted);
}

/* The three lanes of the app, with their axis at the left and the number in the trace's colour: number(), with cursors on what
 * the active one stands on: the highest and the lowest reading of that point, or its mean. */
PA_COLD_SEC void graph3()
{
    constexpr int X0 = 106, X1 = 376;
    card(4, 28, 380, 258);
    for (uint8_t l = 0; l < 3u; l++) {
        const uint8_t q  = l;
        const int     y0 = 33 + l * 75, y1 = y0 + 68;
        const Axis    a = axisOf(l, q, X0, X1, y0, y1, 2u);
        grid(X0, X1, y0, y1, 2);
        trigLine(X0, X1, y0, y1);
        trace(l, a, X0, X1, 2u);
        curve(l, y0, y1, qc(q));
        Text n, low;
        if (s_cur == 0u) {
            n = brief(q, number(q));
        } else {
            const Part p = part(q, curMs(s_cur), curMs(s_cur));
            n   = brief(q, s_mean ? p.mean : p.hi);
            low = s_mean ? n : brief(q, p.lo);
        }
        static const char *const kTop[] = {"1 A", "20 V", "10 W"}, *const kBot[] = {"1 " U_MICRO "A", "", "10 " U_MICRO "W"};
        const Val vt = a.log ? Val() : axisVal(q, a.top, a), vb = a.log ? Val() : axisVal(q, a.bot, a);
        /* a wide label loses its space, a wider one its unit: the mean beside it says it */
        const auto lane = [&](const Val &v) {
            Text t = join(v);
            if (width(t.s, z23) > X0 - 8) {
                t = Text(v.v.s);
                t.add(v.u);
            }
            return width(t.s, z23) > X0 - 8 ? Text(v.v.s) : t;
        };
        putR(X0 - 6, y0 - 4, a.log ? kTop[q] : lane(vt).s, z23, kMuted);
        if (s_cur != 0u && strcmp(n.s, low.s) != 0) {
            putR(X0 - 6, y0 + 15, n.s, z19, qc(q));
            putR(X0 - 6, y0 + 31, low.s, z19, qc(q));
        } else {
            putR(X0 - 6, y0 + 22, n.s, z23, qc(q));
        }
        putR(X0 - 6, y0 + 47, a.log ? kBot[q] : lane(vb).s, z23, kMuted);
    }
    if (s_cur != 0u) {
        cursors(X0, X1, 33, 251);
        const Part i = between(PanelData::kI);
        (void)put(13, 259, apart().s, z23, kText);
        Text p("Peak ");
        putMid(120, 150, 259, p.add(brief(PanelData::kI, i.hi).s).s, z23, kText);
        putR(376, 259, join(sumOf(PanelData::kI, i)).s);
    } else {
        timeLine(X0, X1);
    }
    side(0, "TRACE", "ALL");
    side(1, "SCALE", s_lin ? "LIN" : "LOG");
    cursorKey();
}

PA_COLD_SEC void graph1()
{
    constexpr int            X0 = 86, X1 = 372, Y0 = 68, Y1 = 242;
    const uint8_t            q  = (uint8_t)(s_tr - 1u);
    static const char *const kName[] = {"CURRENT", "VOLTAGE", "POWER"}, *const kLetter[] = {"I", "V", "P"};
    const uint16_t           c  = qc(q);
    const Axis               a  = axisOf(0u, q, X0, X1, Y0, Y1, 6u);
    const Part               p  = s_cur != 0u ? between(q) : Part{0, 0, 0, 0u};
    card(4, 28, 380, 258);
    label(13, 33, kName[q], q);
    {
        const auto named = [](int r, const char *n, const char *v, uint8_t z = z23) {
            const int y = z == z23 ? 33 : 36;   /* on one line */
            putR(r, y, v, z);
            r -= width(v, z) + 7;
            putR(r, y, n, z, kMuted);
            return r - width(n, z) - 12;
        };
        if (s_cur == 0u) {
            const int64_t m = number(q);
            (void)named(376, which(), m == PanelData::kNone ? "-" : join(value(q, m)).s);
        } else {   /* the point under the cursor */
            const Part at = part(q, curMs(s_cur), curMs(s_cur));
            const Text hi = brief(q, at.hi), lo = brief(q, at.lo);
            if (s_mean) {
                (void)named(376, which(), brief(q, at.mean).s);
            } else if (strcmp(hi.s, lo.s) == 0) {
                putR(376, 33, hi.s);
            } else {
                const Val  l   = value(q, at.lo, 3u);   /* "-9.995 uA" twice: one unit, or Low runs into the title */
                const bool one = width(hi.s, z19) + width(lo.s, z19) > 145 && value(q, at.hi, 3u).u == l.u;
                (void)named(named(376, "High", hi.s, z19), "Low", one ? l.v.s : lo.s, z19);   /* at 23 px the two ran into the title */
            }
        }
    }
    grid(X0, X1, Y0, Y1, 6);
    trigLine(X0, X1, Y0, Y1);
    trace(0, a, X0, X1, 6u);
    curve(0, Y0, Y1, c);
    if (s_cur != 0u) {
        cursors(X0, X1, Y0, Y1);
    }
    bool wide = false;   /* "28.26 uA": the numbers of the scale in the smaller type, all of them */
    for (uint8_t i = 0; i <= 6u && !a.log; i = (uint8_t)(i + 2u)) {
        const Val v = axisVal(q, a.top - a.step * (int64_t)i, a);
        wide        = wide || width(v.v.s, z23) + width(v.u, z23) + 3 > X0 - 5;
    }
    for (uint8_t i = 0; i <= 6u; i = (uint8_t)(i + 2u)) {
        Text t;
        if (a.log) {
            static const char *const kI6[] = {"1 A", "10 mA", "100 " U_MICRO "A", "1 " U_MICRO "A"},
                              *const kP6[] = {"10 W", "100 mW", "1 mW", "10 " U_MICRO "W"};
            t.add((q == PanelData::kP ? kP6 : kI6)[i / 2u]);
        } else {
            const Val v = axisVal(q, a.top - a.step * (int64_t)i, a);
            const int wv = width(v.v.s, z23), wu = width(v.u, z23), r = X0 - 3;
            const int y = Y0 - 12 + i * (Y1 - Y0) / 6;
            if (wide) {
                const int wu19 = width(v.u, z19);
                if (width(v.v.s, z19) + wu19 + 3 > r - 5) {   /* "-67.023 mW": the unit under it, clear of the title and of the line below */
                    const int y2 = y + (i == 0u ? 10 : i == 6u ? -12 : 0);
                    putR(r, y2 - 8, v.v.s, z19, kMuted);
                    putR(r, y2 + 12, v.u, z19, kMuted);
                    continue;
                }
                putR(r, y + 2, v.u, z19, kMuted);
                putR(r - wu19 - 3, y + 2, v.v.s, z19, kMuted);
                continue;
            }
            if (wv + wu > 68) {   /* "667 mW": a narrow gap, or it leaves the screen */
                putR(r, y, v.u, z23, kMuted);
                putR(r - wu - 3, y, v.v.s, z23, kMuted);
                continue;
            }
            t = join(v);
        }
        const int w = width(t.s, z23);   /* "100 mW" would begin a pixel too far left */
        (void)put(w > X0 - 7 ? 2 : X0 - 5 - w, Y0 - 12 + i * (Y1 - Y0) / 6, t.s, z23, kMuted);
    }
    if (s_cur != 0u) {
        const int      xa = curX(1u, X0, X1), xb = curX(2u, X0, X1), gap = xa > xb ? xa - xb : xb - xa;
        const uint16_t ca = kAccent, cb = kBlue;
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
        /* the app's selection: length, peak and charge; a voltage or a power their ends and energy */
        (void)put(13, 259, apart().s, z23, kText);
        Text m(q == PanelData::kV ? "Min " : "Peak ");
        m.add(brief(q, q == PanelData::kV ? p.lo : p.hi).s);
        putMid(110, 150, 259, m.s, z23, kText);
        if (q == PanelData::kV) {
            Text x("Max ");
            putR(376, 259, x.add(brief(q, p.hi).s).s);
        } else {
            putR(376, 259, join(sumOf(q, p)).s);
        }
    } else {
        timeLine(X0, X1);
    }
    side(0, "TRACE", kLetter[q], kPlain, q);
    side(1, "SCALE", a.log ? "LOG" : "LIN", q == PanelData::kV ? kFaint : kPlain);
    cursorKey();
}

/* ---- Stats, Log ---- */

/* The app's Statistics panel: of a graph window, of the run, or of the part between the cursors (its selection). */
PA_COLD_SEC void stats()
{
    static const char *const kLetter[] = {"I", "V", "P"}, *const kT[] = {"200 ms", "2 s", "20 s", "10 min", "Whole"};
    const uint8_t            q    = s_show;
    const bool               sel  = s_cur != 0u, whole = !sel && s_time >= PanelData::kWindows;
    PanelData::Stat          s;
    uint32_t                 ms = 0u;
    int64_t                  nc = 0, nj = 0;
    bool                     haveI = true, haveP = true;
    if (sel) {
        const Part m = between(q), i = between(PanelData::kI), w = between(PanelData::kP);
        s  = {m.mean, m.lo, m.hi};
        ms = m.ms;
        haveI = i.ms != 0u;
        haveP = w.ms != 0u;
        nc = haveI ? divSigned(i.mean * (int64_t)i.ms, 1000u) : 0;
        nj = haveP ? divSigned(w.mean * (int64_t)w.ms, 1000u) : 0;
    } else {
        s = PanelData::stat(s_time, (PanelData::Q)q, &ms);
        if (whole) {
            nc = s_st.nC;
            nj = s_st.nJ;
        } else {
            uint32_t   mi = 0u, mp = 0u;
            const auto i = PanelData::stat(s_time, PanelData::kI, &mi), w = PanelData::stat(s_time, PanelData::kP, &mp);
            haveI = mi != 0u;
            haveP = mp != 0u;
            nc = haveI ? divSigned(i.mean * (int64_t)(mi / 100u), 10u) : 0;
            nj = haveP ? divSigned(w.mean * (int64_t)(mp / 100u), 10u) : 0;
        }
    }
    const bool  held = !whole && PanelData::held(sel ? s_win : s_time);
    const char *note = !held ? (sel ? "A to B" : "") : s_knob && !s_hid && s_foc.a == aLive ? "Push: live" : sel ? "A to B" : s_paused ? "PAUSED" : "HELD";
    tile(4, 28, 84, "MEAN", q, value(q, s.mean), note);
    tile(196, 28, 84, "MIN", q, value(q, s.lo));
    tile(4, 116, 84, "MAX", q, value(q, s.hi));
    Val d = kNoValue;
    if (ms != 0u) {
        d.v = Str<16>(timeOf(ms).s);
        d.u = "";
    }
    tile(196, 116, 84, "DURATION", -1, d);
    tile(4, 204, 82, "CHARGE", -1, haveI ? chargeOf(nc) : kNoValue, whole ? counterNote(aCharge).s : "");
    tile(196, 204, 82, "ENERGY", -1, haveP ? energyOf(nj) : kNoValue, whole ? counterNote(aEnergy).s : "");
    side(0, "SHOW", kLetter[q], kPlain, q);
    side(1, "TIME", sel ? "A to B" : kT[s_time]);
    side(2, "RESET");
}

void scroll(int n, int vis, int top, int y = 28)
{
    if (n > vis) {
        const int h = 284 - y;
        fill(381, y, 3, h, kRule);
        fill(381, y + h * top / n, 3, h * vis / n, kMuted);
    }
}

PA_COLD_SEC void logs()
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
        static const char *const kEv[] = {"Started", "Output on", "Output off", "Fault cleared", "Current zeroed", "Totals reset", "Sequence started", "Sequence done", "Settings reset", "Trigger armed", "Trigger off", "Charge reset", "Energy reset"};
        const uint16_t           c     = e.ev == evFault ? kDanger : e.ev == evOn ? kOk : e.ev <= evOff || focused() ? kMuted : kBlue;
        disc(118, y + 17, 10, c);
        if (e.ev == evTrig) {
            t = Text("Triggered on ");
            (void)put(139, y + 10, t.add(nth(kSrcN, e.code & 7u)).s);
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

PA_COLD_SEC void setupRows(uint8_t p, int y0, int vis)
{
    uint8_t    n;
    const uint8_t *L = rows(p, n);
    moveSel(p, 0, n, vis);
    const int top = s_top[p], w = n > vis ? 374 : 380;
    for (int i = 0; i < vis && top + i < n; i++) {
        const uint8_t f = L[top + i];
        const int  y   = y0 + i * 43;
        const bool sel = top + i == s_sel[p], ed = s_ed.k != Ed::None && (s_ed.f == f || (f == fAtl && s_ed.f == fLms)), last = f == fLast;
        Rich       v, d;   /* d: the delay beside Turn off */
        const char *word = nullptr;   /* the value, where it is one of the texts */
        uint16_t   c = kText;
        uint8_t code = 0u;   /* the trip that is this row's */
        if (p == pLimits) {
            code = f == fOvp ? (uint8_t)FAULT_OVP : f == fOcp ? (uint8_t)FAULT_ILIM_TRIP : f == fI ? (uint8_t)FAULT_LIMIT_OFF
                 : f == fVin ? (uint8_t)FAULT_SUPPLY_DROP : 0u;
        }
        const bool tripped = code != 0u && s_st.trip == code;
        int        right   = w - 6;
        if (p == pBatt && !battRun() && (f == fSoc || isBattNum(f)) && (!battHave() || (f == fBcells && battGet(fBchem) < 0))) {
            word = "--";
        } else if (f == fSoc && !ed) {
            v = number(fSoc, get(fSoc), false);
        } else if (f == fBchem) {
            v.a = battName(battShown());
        } else if (f == fBother) {
            word = ">";
            c    = kMuted;
        } else if (isNum(f)) {
            v = field(f);
        } else if (f == fAtl) {
            const bool    ms = ed && s_ed.f == fLms;
            const int32_t x  = ed && !ms ? s_ed.val : s_set.atLimit;
            word = nth(kAtlN, x < 3 ? x : 0);
            v.all = ed && !ms;
            if (x == 2) {   /* its delay beside it */
                const uint32_t t = lmsOf((uint8_t)(ms ? s_ed.val : get(fLms)));
                d.a.num(t < 1000u ? t : t / 1000u);
                d.u   = t < 1000u ? "ms" : "s";
                d.all = ms;
            }
        } else if (isPct(f)) {
            v.a.num((uint32_t)get(f));
            v.u   = "%";
            v.all = ed;
        } else if (f == fBatt) {
            if (s_st.batt != kBattOff) {
                v = number(fSoc, get(fSoc), false);
                c = hot();
            } else {
                word = "Off";
            }
        } else if (f == fDisNow) {
            word = s_set.disRelay != 0u ? "Running" : "Start";
            c   = s_set.disRelay != 0u ? hot() : kText;
        } else if (f < fTrig) {
            const int32_t x = ed ? s_ed.val : get(f);
            const Opt    &o = kOpt[f - fRange];
            if (f == fTport && x < 0) {
                word = "In";
            } else if (f == fAvg && x < 0) {
                word = s_set.average == 2u ? "2/s" : "0.5/s";
            } else if (x >= 0 && x < o.n) {
                word = nth(o.name, x);
                c   = o.name == kOnOff ? (x != 0 ? hot() : kText) : strcmp(word, "Auto") == 0 ? hot() : kText;
            } else if (f == fFan) {
                v.a.num(s_set.fan).add(" %");
            } else {
                word = "Custom";
            }
            v.all = ed;
        } else if (f == fTrig) {
            word = armed() ? "Armed" : PanelData::mark(2) >= 0 ? "Triggered" : "Off";
            c   = armed() ? hot() : kText;
        } else if (f == fVin) {
            if ((s_st.flags & kVinOk) != 0u) {
                v.a.num((s_st.vinMv + 50u) / 100u, 1u).add(" V");
            } else {
                word = "-";
            }
        } else if (f == fUse) {   /* USB first; both work at the same time */
            word = usbName() == nullptr ? (lanUp() ? "Ethernet" : "-") : !lanUp() ? usbName() : s_st.usb == 2u ? "USB 3.0, LAN" : "USB 2.0, LAN";
        } else if (f == fIp || f == fMask || f == fUsbIp) {
            const uint32_t ip = f == fIp ? s_st.ip : f == fMask ? s_set.mask : s_st.usb != 0u ? NET_USB_IP : 0u;
            if (ip != 0u) {
                v.a.num(ip >> 24).add('.').num((ip >> 16) & 255u).add('.').num((ip >> 8) & 255u).add('.').num(ip & 255u);
            } else {
                word = "-";
            }
        } else if (f >= fGoMeas) {
            word = ">";
            c   = kMuted;
        } else if (f == fZero) {
            word = (s_st.flags & kZeroed) != 0u ? "Undo zero" : "Zero now";
        } else if (f == fPulse) {
            word = "Send";
        } else if (f == fRestart) {
            word = "Restart";
        } else if (f == fFactory) {
            word = "Reset";
        } else if (f == fSwT) {
            if (s_set.swNs != 0u) {
                v.a.num((s_set.swNs + 50u) / 100u, 1u);
                v.u = "\xC2\xB5" "s";
            } else {
                word = "-";
            }
        } else if (f == fLink) {
            static const char *const kLink[] = {"Down", "10 Mbit, half", "10 Mbit, full", "100 Mbit, half", "100 Mbit, full"};
            word = kLink[s_set.lanLink < 5u ? s_set.lanLink : 0u];
        } else if (f >= fScpi && f <= fConsole) {
            static const uint16_t kPort[] = {5025, 4880, 5026, 5024};
            v.a.num(kPort[f - fScpi]);
        } else if (f == fClock) {
            if ((s_st.flags & kClockOk) != 0u) {
                v.a.two(s_st.clockS / 3600u % 24u).add(':').two(s_st.clockS / 60u % 60u).add(':').two(s_st.clockS % 60u);
            } else {
                word = "-";
            }
        } else if (f == fSupply) {
            v.a = Str<16>(s_set.usbIn != 0u ? "USB-C" : "DC input");
            if ((s_st.flags & kVinOk) != 0u) {
                v.a.add(", ").num((s_st.vinMv + 5u) / 10u, 2u);
                v.u = "V";
            }
        } else if (f == fFw) {
            v.a = s_ver;
        }
        if (word != nullptr) {
            v.a = Str<16>(word);
        }
        card(4, y, w, 41, sel && !(s_knob && s_ed.k == Ed::None) ? kAccent : kRule, sel ? kRaised : kSurface);
        (void)put(13, y + 9, nth(pageRows(p)->name, top + i), z23, tripped || (last && s_last.n != 0u && !focused()) ? kDanger : sel ? kText : kMuted);
        if (last) {
            putR(right, y + 9, s_last.n != 0u ? s_last.s : "None");
        } else if (f == fSerial) {
            putR(right, y + 9, s_serial.s);
        } else if (f == fBchem && p == pBatt && battHave() && battMsg() != nullptr) {
            putR(right, y + 9, battMsg(), z23, kMuted);
        } else if (f == fLanName) {
            Text host("poweranalyzer-");
            for (int k = 12; k >= 0; k -= 4) {
                host.add("0123456789abcdef"[(s_st.hostId >> k) & 15u]);
            }
            putR(right, y + 9, host.add(".local").s);
        } else {
            if (d.u != nullptr) {
                richR(right, y + 5, d, z32, kText);
                right -= richW(d, z32, true) + 14;
            }
            richR(right, y + 5, v, z32, tripped ? kDanger : c);
        }
        if (isPct(f) && p == pPanel) {
            const int x = 6 * get(f) / 5;
            fill(158, y + 16, 120, 9, kRule);
            fill(158, y + 16, x, 9, focused() ? kMuted : kAccent);
            card(154 + x, y + 11, 8, 19, kText, kText);
        }
    }
    scroll(n, vis, top, p >= pBatt ? y0 : 28);
}

/* Setup's side keys: EDIT and CANCEL unless the page has its own. */
PA_COLD_SEC void setupKeys(const char *a = nullptr, const char *a2 = "", KeyLook al = kPlain, const char *b = nullptr, const char *b2 = "", KeyLook bl = kPlain)
{
    if (s_ed.k != Ed::None) {
        side(0, "APPLY", s_knob ? "PUSH" : "ENTER", kFull);
        side(1, "CANCEL", s_knob ? "HOLD" : "");
    } else {
        side(0, a != nullptr ? a : "EDIT", a2, a != nullptr ? al : kPlain);
        side(1, b != nullptr ? b : "CANCEL", b2, b != nullptr ? bl : kFaint);
    }
    side(2, "HOME");
}

#include "PanelBattDraw.inc"

PA_COLD_SEC void battery()
{
    if (battRun()) {
        battRunning();
        setupKeys("STOP", "", kFull, s_st.batt == kBattPaused ? "RESUME" : "PAUSE", "", canPause() ? kPlain : kFaint);
        return;
    }
    battChoice();
    if (!(s_ed.k == Ed::Opt && s_ed.f == fBchem)) {
        setupRows(pBatt, 157, 3);
    }
    setupKeys("START", "", battHave() && s_bd.soc != 0u ? kFull : kFaint, s_bOther ? "CANCEL" : "PAUSE", "", s_bOther ? kPlain : kFaint);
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
        const int  x  = put(15, y + 10, nth(kStepN, ek ? s_ed.val : s_step[i].ramp), z23, ek ? hot() : kText);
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
    curveBegin(12, 286, 208, 283);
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
    setupKeys(run ? "STOP" : "RUN", "", kFull, "ADD", "STEP", run ? kFaint : kPlain);
}

PA_COLD_SEC void inputs()
{
    for (uint8_t i = 0; i < 8u; i++) {
        const int  x    = 4 + i * 238 / 5;
        const bool h    = ((s_st.inputs >> i) & 1u) != 0u, lit = h && s_inp, foc = focused();
        card(x, 28, 45, 84, lit ? (foc ? kMuted : kOk) : kRule, lit ? (foc ? kRaised : kOkTint) : kSurface);
        putMid(x, 45, 37, nth(kSrcN, i), z23, i == s_set.trigSrc ? hot() : kMuted);
        putMid(x, 45, 69, !s_inp ? "-" : h ? "H" : "L", z32, lit ? (foc ? kText : kOk) : kMuted);
    }
    setupRows(pIo, 115, 4);
    setupKeys(armed() ? "STOP" : "ARM", "", kFull, "LOGIC", s_inp ? "ON" : "OFF");
}

/* A page under SYSTEM: its name as the app's Settings has it, then its rows. */
PA_COLD_SEC void subPage()
{
    static const char *const kN[] = {"MEASUREMENT", "DISPLAY", "FRONT PANEL", "NETWORK", "SYSTEM"};
    label(12, 29, kN[s_page - pMeas]);
    setupRows(s_page, rowY(s_page), rowVis(s_page));
    setupKeys();
}

void build()
{
    s_n = s_pn = 0u;
    s_lost     = false;
    keepFrame();
    switch (s_page) {
    case pHome: home(); break;
    case pGraph:
        if (s_tr == 0u) {
            graph3();
        } else {
            graph1();
        }
        s_fit &= (uint8_t)~kFit;
        break;
    case pStats: stats(); break;
    case pLog: logs(); break;
    case pSource: setupRows(pSource, 28, 6); setupKeys(); break;
    case pSweep: sweep(); break;
    case pLimits:
        setupRows(pLimits, 28, 6);
        if (s_st.trip != 0u) {
            setupKeys("CLEAR", "FAULT", kFull);
        } else {
            setupKeys();
        }
        break;
    case pIo: inputs(); break;
    case pBatt: battery(); break;
    case pMeas:
    case pDisp:
    case pPanel:
    case pNet:
    case pUnit: subPage(); break;
    default:
        setupRows(pSystem, 28, 6);
        setupKeys(s_sureMs != 0u ? "SURE?" : "RESET", s_sureMs != 0u ? "" : "ALL", s_sureMs != 0u ? kFull : kPlain);
        break;
    }
    bar();
    tabs();
    frame();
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

/* state/plotmath.ts strength(): the part of a column held longest in full, the rest by its time, never invisible */
uint8_t strength(int share, uint8_t fade)   /* share in 1/256 */
{
    const int r = share >= 128 ? 256 : share * 256 / (256 - share);
    return (uint8_t)(15 - (fade * 84 * (256 - r) + 12800) / 25600);
}

void drawCurve(Gfx &g, const Item &i)
{
    int x = i.x, y = i.y, w = i.w, h = i.h;
    if (!g.cut(x, y, w, h)) {
        return;
    }
    const Curve &c = *s_curve[i.txt];
    Gfx::Ramp    ramp;
    g.ramp(ramp, i.c, kSurface, kRule);
    uint8_t up[8], dn[8];                 /* zoomed out, as the app (plot.ts paintTime): both parts as strong as the time there */
    for (int at = 1; at < 8 && c.fade != 0u; at++) {
        const int share = (at - 1) * 256 / 6;
        up[at] = strength(share, c.fade);
        dn[at] = strength(256 - share, c.fade);
    }
    for (int px = x; px < x + w; px++) {
        const int k = px - c.x0;
        const int a = c.a[k], b = c.b[k], at = c.mk[k] >> 3;
        if (b <= a) {
            continue;
        }
        const bool noise = b - a <= c.band;
        if (at == 0 || (c.fade == 0u && !noise) || b - a <= 4 * 16) {
            g.column(px, a, b, 15u, ramp);
            continue;
        }
        if (noise) {   /* its reach weak, its mean a line. What stands out of it as any pulse */
            const int y = clampI(b - (at - 1) * (b - a) / 30, a + 13, b - 13);
            g.column(px, a, y - 13, 5u, ramp);
            g.column(px, y - 13, y + 13, 15u, ramp);
            g.column(px, y + 13, b, 5u, ramp);
            continue;
        }
        const int m = b - (at - 1) * (b - a) / 6;   /* split at the mean: share under a half from place 4 on */
        const int split = clampI(at < 4 ? (m < b - 32 ? m : b - 32) : (m > a + 32 ? m : a + 32), a, b) & ~15;
        g.column(px, a, split, up[at], ramp);
        g.column(px, split, b, dn[at], ramp);
    }
    /* what a column has beside its line: a value past the top or the bottom (the app's triangles), a time without one */
    const int k0 = x - c.x0 - 7, k1 = x + w - c.x0 + 7;   /* a mark reaches that far */
    for (int k = k0 < 0 ? 0 : k0; k < c.n && k < k1; k++) {
        const uint8_t f = c.mk[k] & 7u;
        if (f == 0u) {
            continue;
        }
        if ((f & kNotMeas) != 0u) {
            g.fill(c.x0 + k, c.y0, 1, 3, kMuted);
        }
        const int cx = clampI(c.x0 + k, c.x0 + 3, c.x0 + c.n - 4);
        for (int d = 0; d < 4; d++) {
            if ((f & kCutTop) != 0u && (k == 0 || (c.mk[k - 1] & kCutTop) == 0u)) {
                g.fill(cx - d, c.y0 + d, 2 * d + 1, 1, i.c);
            }
            if ((f & kCutLow) != 0u && (k == 0 || (c.mk[k - 1] & kCutLow) == 0u)) {
                g.fill(cx - d, c.y1 - d, 2 * d + 1, 1, i.c);
            }
        }
    }
}

}  // namespace

PA_COLD void begin(SharedUi *ui, void (*fence)(), const char *version, const char *serial)
{
    s_serial = Str<20>(serial);
    s_ui    = ui;
    s_fence = fence;
    s_ver   = Str<16>(version);
    s_st    = State();
    s_have  = s_dispOk = s_logF = false;
    s_inp   = true;
    s_page  = pHome;
    s_setup = pSource;
    s_fld   = fV;
    s_ed.k  = Ed::None;
    s_tr = s_cur = s_show = 0u;
    s_win      = 2u;               /* 20 s: with three lanes 2 s is under 60 frames a second */
    s_lin      = true;             /* Log is never the default (owner 12-22) */
    s_time     = PanelData::kRun;  /* Whole, as the app */
    s_paused = s_mean = false;
    s_ca = s_cb = 0xFFFFFFFFu;
    s_steadyOf  = 0xFFu;
    s_fit      = kFit;
    s_logN  = s_msgMs = s_sureMs = 0u;
    s_foc   = {aV, 0u};
    s_knob  = true;
    s_moved = s_hid = s_told = s_pDown = s_off = s_tripDue = false;
    s_nextMs = s_tMs = s_idleMs = 0u;
    s_tDir   = 0;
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
    s_btN = s_btWhy = s_bSend = 0u;
    s_btWant = s_bOther = false;
    s_bd     = Pick();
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
        s_tripDue = true;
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
    if (!first && (st.alert & ~was.alert & kLeft) != 0u) {
        say("Range is HIGH now, over 0.25 A");
    }
    if ((flip & (kHit | kArmed)) != 0u) {
        if (s_paused || s_cur != 0u) {   /* cursors stand on the picture that goes now */
            goLive();
        }
        s_fit = kFit;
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
        } else if (strcmp(n, "Sequence done") == 0) {
            event(evSweepDone);
        }
    }
    if (st.ack == s_ui->wr) {   /* V5F has taken everything: its values are the true ones, a refused one goes back */
        s_set = st.set;
        s_inp = (st.flags & kInputsOn) != 0u;
    }
    if ((was.batt == kBattOff) != (st.batt == kBattOff)) {
        battView();
        if (st.batt != kBattOff) {
            s_btWant = s_btWant || s_btN == 0u;   /* Home names it */
        }
    }
    battSync();
    if (st.n != was.n || first) {
        if (st.n != 0u && (st.flags & kVoltOk) != 0u) {   /* without a current the voltage still counts */
            const bool amp = (st.flags & kAmpOk) != 0u;
            PanelData::add(st.r, amp);
            s_fit |= (uint8_t)(((s_fit >> s_turn) & 1u) << (s_turn + 3u) | 1u << s_turn);
            s_turn = (uint8_t)(s_turn < 2u && s_tr == 0u ? s_turn + 1u : 0u);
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

PA_COLD_SEC void key(uint8_t kind, uint8_t id, int8_t val)
{
    if (s_zDown && kind != kRepeat && (kind == kUp ? id == kSide3 : kind == kDown || kind == kTurn)) {
        s_zDown = false;
        if (kind == kUp) {
            (void)send(kZero, 0u);   /* V5F says what it did, or why not */
        }
    }
    s_fit = kFit;
    const bool back = s_hid && (kind == kTurn || (id == kPush && kind == kDown));   /* this touch only shows the frame */
    if (back) {
        s_hid = false;
    }
    if (kind <= kTurn) {
        s_idleMs  = 0u;
        s_tripDue = false;
        s_moved   = kind == kTurn || id == kPush || (s_moved && (kind != kDown || id == kOutput || id == kEnter));
        s_knob   = kind == kTurn || id == kPush || (s_knob && (kind != kDown || id == kOutput));
    }
    if (kind == kTurn) {
        s_pDown = s_pDown && s_pMs < CFG_UI_KNOB_GONE_MS;
        if (val != 0 && !s_pDown && !back) {
            knob(val);
        }
    } else if (id == kPush && kind <= kRepeat) {
        pushKey(kind);
        s_pLong = s_pLong || back;   /* its release opens nothing; held on, it still switches the output off */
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

/* Still long enough. Not in an edit or a question, and not from a trip that one push clears. */
bool hides() { return !s_hid && s_idleMs >= CFG_UI_KNOB_HIDE_MS && s_ed.k == Ed::None && !(s_st.trip != 0u && s_foc.a == aBar); }

/* What waits for the hand to be still, and an off that found the command ring full. Called while one of them is due. */
PA_COLD_SEC void knobLater()
{
    if (hides()) {
        s_hid   = true;
        s_moved = false;   /* ENTER does not act on a place nobody sees */
        s_dirty = true;
    }
    if (s_off) {
        s_off = !send(kOut, 0u);
    }
    if (s_tripDue && s_idleMs >= CFG_UI_KNOB_IDLE_MS && s_ed.k == Ed::None) {   /* never under a moving hand: its push meant something else */
        s_tripDue = false;
        s_foc     = {aBar, 0u};   /* one push clears it */
        s_hid     = false;
        s_dirty   = true;
    }
    if (s_knob && s_ed.k != Ed::None && s_ed.k != Ed::Type && s_idleMs >= CFG_UI_KNOB_LEAVE_MS) {
        if (s_ed.k == Ed::Pct || s_ed.k > Ed::Ask) {
            s_ed.k = Ed::None;   /* it is on already */
        } else {
            back();
        }
        s_dirty = true;
    }
}

void tick(uint32_t ms)
{
    takeSteps(ms);
    s_clockMs += ms;
    if (s_paused) {
        s_pauseMs += ms;
    }
    s_swAge += ms;
    s_zMs += ms;
    if (s_zDown && s_zMs >= kZeroHoldMs) {
        s_zDown = false;
        (void)send(kZero, 1u);
    }
    s_pMs += ms;
    s_tMs += ms;
    s_idleMs += ms;
    const bool ed = s_ed.k != Ed::None;
    if (s_off || hides() || (s_tripDue && !ed && s_idleMs >= CFG_UI_KNOB_IDLE_MS) || (ed && s_knob && s_idleMs >= CFG_UI_KNOB_LEAVE_MS)) {
        knobLater();
    }
    uint32_t *const kT[] = {&s_msgMs, &s_sureMs, &s_nextMs};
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
        if (((s_fit >> l) & 1u) == 0u) {
            continue;
        }
        Lane      &w = s_lane[l];
        const Axis a = axis(w.a.q, w.x0, w.x1, w.a.y0, w.a.y1, w.rows);
        s_fit &= (uint8_t)~(9u << l);
        if (a.top != w.a.top || a.bot != w.a.bot) {
            w.a = a;
            return true;   /* its labels change too */
        }
        break;   /* the next lane in the next frame */
    }
    for (uint8_t l = 0; l < n; l++) {
        const Lane was = s_lane[l];
        trace(l, was.a, was.x0, was.x1, was.rows);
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
    uint32_t *const hash = s_tmp.hash;
    for (uint16_t i = 0; i < s_n; i++) {
        hash[i]    = hashOf(s_item[i]);
        uint16_t k = i;   /* nearly always at its old place */
        if (k >= s_wasN || s_was[k].hash != hash[i] || s_was[k].w == 0) {
            k = 0u;
            while (k < s_wasN && (s_was[k].hash != hash[i] || s_was[k].w == 0)) {
                k++;
            }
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
    uint16_t first = 0u;   /* a card over the whole band: nothing under it is drawn */
    for (uint16_t k = 0; k < s_n; k++) {
        const Item &i = s_item[k];
        first = i.kind == iBox && g.covers(i.x + 1, i.y + 1, i.w - 2, i.h - 2) ? (uint16_t)(k + 1u) : first;
    }
    g.clear(first != 0u ? s_item[first - 1u].c2 : kGround);
    for (uint16_t k = first; k < s_n; k++) {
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
        case iMini: {   /* the app's little curve: full on the left. By columns: no line drawing in the image for it */
            const BattFile::Type &t = s_bt[i.txt];
            const int             span = t.mv[20] > t.mv[0] ? t.mv[20] - t.mv[0] : 1, last = i.w - 1;
            int                   was = i.y;
            for (int q = 0; q <= last; q++) {
                const int at = (last - q) * 20, j = at / last < 19 ? at / last : 19;
                const int v  = t.mv[j] + (t.mv[j + 1] - t.mv[j]) * (at - j * last) / last;
                const int y  = i.y + i.h - 2 - (v - t.mv[0]) * (i.h - 2) / span;
                was          = q == 0 ? y : was;
                g.fill(i.x + q, y < was ? y : was, 1, (y < was ? was - y : y - was) + 2, i.c);
                was = y;
            }
            break;
        }
        default:
            for (int y = 0; y < i.h; y += 7) {
                g.fill(i.x, i.y + y, i.w, i.h - y < 4 ? i.h - y : 4, i.c);
            }
            break;
        }
    }
}

#if !defined(CH32H417)
/* Host test: where the frame stands, what is edited, and everything it can stand on. */
Where where()
{
    keepFrame();
    return {s_page, s_foc.a, s_foc.i, (uint8_t)s_ed.k, s_ed.k == Ed::Ask ? s_ed.q : s_ed.f, s_ed.val, s_hid};
}
uint8_t places(uint8_t (&a)[32][2])
{
    Foc           o[kStops];
    const uint8_t n = stops(o);
    for (uint8_t k = 0; k < n; k++) {
        a[k][0] = o[k].a;
        a[k][1] = o[k].i;
    }
    return n;
}
#endif

bool battWant() { return s_btWant; }   /* asked every pass: in RAM */

PA_COLD void battFile(const uint8_t *data, uint32_t n, BattFile::Why why)
{
    s_btN    = why == BattFile::kOk ? BattFile::parse(data, n, s_bt, BattFile::kMax) : 0u;
    s_btWhy  = (uint8_t)(why == BattFile::kOk && s_btN == 0u ? BattFile::kBad : why);
    s_btWant = false;
    s_dirty  = true;
    if (s_ed.f == fBchem && s_ed.k == Ed::Opt) {
        s_ed.k = Ed::None;
    }
    if (s_have) {
        battSync();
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

const char *find(const char *part)
{
    for (uint16_t k = 0; k < s_n; k++) {
        if (s_item[k].kind == iText && strstr(&s_pool[s_item[k].txt], part) != nullptr) {
            return &s_pool[s_item[k].txt];
        }
    }
    return nullptr;
}
bool shows(const char *text)
{
    for (uint16_t k = 0; k < s_n; k++) {
        if (s_item[k].kind == iText && strcmp(&s_pool[s_item[k].txt], text) == 0) {
            return true;
        }
    }
    return false;
}
const char *overlap()
{
    for (uint16_t k = 0; isSet() && k < s_n; k++) {   /* the setup pages */
        const Item &a = s_item[k];
        for (uint16_t j = (uint16_t)(k + 1u); a.kind == iText && j < s_n; j++) {
            const Item &b = s_item[j];
            if (b.kind == iText && a.x < b.x + b.w && b.x < a.x + a.w && a.y + 6 < b.y + b.h - 6 && b.y + 6 < a.y + a.h - 6) {
                return &s_pool[b.txt];
            }
        }
    }
    return nullptr;
}
const char *homeHit()
{
    const auto top = [](const Item &i) { return i.y + font(i.size).asc - font(i.size).cap; };
    const auto low = [](const Item &i) { return i.y + font(i.size).asc; };
    for (uint16_t k = 0; k < s_n; k++) {
        const Item &a = s_item[k];
        if (a.kind != iText || a.x < 242 || a.x >= 384 || a.y >= 200 || low(a) < 30) {
            continue;
        }
        if (a.x + a.w > 379 || top(a) < (a.y < 110 ? 32 : 120)) {
            return &s_pool[a.txt];
        }
        for (uint16_t j = 0; j < s_n; j++) {
            const Item &b = s_item[j];
            if (j != k && b.kind == iText && a.size != b.size && a.x < b.x + b.w + 3 && b.x < a.x + a.w + 3 && top(a) < low(b) + 3 && top(b) < low(a) + 3
                && !(a.size == z32 || b.size == z32 ? low(a) == low(b) : false)) {   /* a value and its unit stand on one line */
                return &s_pool[a.txt];
            }
        }
    }
    return nullptr;
}
#endif

}  // namespace PanelScreen
