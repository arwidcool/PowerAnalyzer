#include "v5f/PanelUi.h"

#include <stddef.h>
#include <string.h>

#include "board/Acq.h"
#include "board/CapModel.h"
#include "board/LimitMode.h"
#include "board/Logic.h"
#include "board/Cal.h"
#include "board/CurCal.h"
#include "board/OutCurrent.h"
#include "board/Ovp.h"
#include "board/PanelLink.h"
#include "board/Protect.h"
#include "net/FwUpdate.h"
#include "board/RangeCmp.h"
#include "board/Relay.h"
#include "board/Sense.h"
#include "board/ScpiBoard.h"
#include "board/Settings.h"
#include "board/OutputSeq.h"
#include "board/Store.h"
#include "board/UsbPd.h"
#include "board/SourceMode.h"
#include "div64.h"
#include "net/Net.h"
#include "net/Scpi.h"
#include "net/Services.h"
#include "pa_age.h"
#include "pa_cold.h"
#include "shared_mailbox.hpp"
#include "shared_ui.hpp"
#include "system/Arduino_h417.h"
#include "system/Fmt.h"
#include "system/Debug.h"
#include "system/Fault.h"

#include "board_config.h"
#include "board_faults.h"

using namespace UiShare;

namespace {

constexpr uint8_t kPushKey = 8u, kOutputKey = 9u;   /* DATA/PANEL_LINK.md */

/* Settings::display: 0 = the defaults */
constexpr uint8_t kBitAvg = 7u, kBitIntroOff = 8u, kBitUnits = 16u, kBitLook = 0x60u, kLookShift = 5u;

SharedUi *s_ui;
uint32_t  s_stepAt, s_readAt, s_stepUs;
uint32_t  s_rd;               /* commands taken */
State     s_st;               /* what goes out next */
uint8_t   s_disp;             /* Settings::display as shown */
bool      s_dispLoaded, s_dispDue;
uint32_t  s_onAt;             /* the output came on */

int64_t   s_remC, s_remE;   /* what is not yet a whole nC or nJ */
uint32_t  s_remT;           /* ... or ms */
uint32_t  s_changes;        /* SYST:SETT:COUN? */

/* sweep */
Step     s_step[kSteps];
uint8_t  s_steps, s_at;
uint32_t s_t0, s_from, s_begin;   /* this step's start (ms) and voltage, the sweep's start */
bool     s_swOn, s_swWait;
bool     s_swBack;                /* the set voltage goes back to s_swUser once the output is off */
uint32_t s_swUser, s_swMv;        /* mV: set before the sweep, set by it last */

/* What was set at the panel, the page or by command, kept over power off. The output itself always starts off. */
struct Saved {
    uint16_t mv, ovpMv;
    uint32_t ua;
    uint16_t ldoMw;
    uint8_t  range, sense, discharge, guard;
    uint8_t  trig;   /* source in bits 0 to 2, bit 3: fall */
    uint8_t  pre;
};
struct Limits {
    uint16_t disMs, maxMv;    /* longest discharge, VOLT:MAX */
    uint32_t maxUa, overUs;   /* CURR:MAX, CURR:PROT:DEL */
    uint16_t overMa;          /* CURR:PROT */
    uint8_t  fine;            /* the software auto-range */
    uint8_t  atLimit;         /* LimitLogic::pack; 0 in every record saved before it existed: hold */
};
static_assert(offsetof(Limits, atLimit) == 15u && LimitLogic::unpack(0u).mode == LimitLogic::Hold, "older records");
static_assert(sizeof(Limits) == 16u && CFG_LIM_ADDR_A >= CFG_SET_ADDR_A + 32u && CFG_LIM_ADDR_A + 32u <= CFG_SET_ADDR_B &&
              CFG_LIM_ADDR_B >= CFG_SET_ADDR_B + 32u && CFG_LIM_ADDR_B + 32u <= CFG_VTAB_ADDR_A, "one free page each");
static_assert(sizeof(Saved) == 16u, "saved image: a change needs a new CFG_SRC_MAGIC");
PA_COLD_DATA const Saved kSvDef = {CFG_UI_DEF_MV, CFG_OVP_DEFAULT_MV, CFG_UI_DEF_UA, CFG_LDO_P_MAX_MW, 0u, 0u, 0u, 1u, CFG_UI_DEF_TRIG_SRC, CFG_UI_DEF_TRIG_PRE};
PA_COLD_DATA const Limits kLimDef = {CFG_DISCHARGE_MAX_MS, CFG_VOUT_MAX_MV, CFG_ISET_MAX_MA * 1000u, CFG_OCP_DELAY_US, CFG_ISET_MAX_MA, 1u, 0u};
Limits   s_lim = kLimDef;
Saved    s_sv = kSvDef;
uint32_t s_swImg[kSteps];   /* one step: bits 0 to 13 mV, 14 ramp, 15 to 31 time in 10 ms, 0 = no step */
Store::Rec s_rec[3] = {{{CFG_SRC_ADDR_A, CFG_SRC_ADDR_B}, CFG_SRC_MAGIC, 1u, sizeof(s_sv), (uint8_t *)&s_sv, 0u, 0u, Store::None},
                       {{CFG_SWP_ADDR_A, CFG_SWP_ADDR_B}, CFG_SWP_MAGIC, 1u, sizeof(s_swImg), (uint8_t *)s_swImg, 0u, 0u, Store::None},
                       {{CFG_LIM_ADDR_A, CFG_LIM_ADDR_B}, CFG_LIM_MAGIC, 1u, sizeof(s_lim), (uint8_t *)&s_lim, 0u, 0u, Store::None}};
constexpr uint8_t kSrcRec = 1u, kSwpRec = 2u, kLimRec = 4u;
constexpr uint8_t kRead = 3u, kInUse = 4u;
uint8_t  s_loaded;          /* records read, then kInUse */
bool     s_asked;
uint8_t  s_due;             /* records to save */
uint32_t s_dueAt, s_wait;   /* the last change, and saved this long after it */
bool     s_now;             /* a restart waits for the records */
bool     s_defaults;        /* SYST:FACT: the defaults are being saved */

/* trigger and recording */
bool     s_armSoon, s_hit, s_recOn, s_stream;
uint32_t s_recAt;

PA_COLD void note(const char *s)
{
    Fmt::format(s_st.note, sizeof(s_st.note), "%s", s);
    if (s_st.note[0] >= 'a' && s_st.note[0] <= 'z') {   /* a reason of ScpiDev's as it is */
        s_st.note[0] = (char)(s_st.note[0] - 'a' + 'A');
    }
    s_st.noteSeq++;
}

/* ScpiDev's reasons in the words of the front panel: a console command name helps nobody there. */
PA_COLD bool refused(const char *why)
{
    if (why == nullptr) {
        return false;
    }
    static PA_COLD_DATA const struct {
        const char *has, *say;
    } kSay[] = {
        {"too high", "Too much current"},   {"no current", "No current reading"}, {"settled", "Wait for the output"},
        {"already", "Zero is running"},     {"range", "Out of range"},            {"ADS1115", "Remote sense not ready"},
        {"discharge", "Discharge is running"}, {"24 V", "No 24 V input"},            {"USB", "USB-C power too low"},
        {"output off", "Output is off"},    {"output on", "Turn the output off first"}, {"lower the voltage", "Lower the voltage first"},
        {"lower the current", "Lower the current limit first"}, {"busy", "Busy, try again"},
    };
    char b[80];
    Fmt::format(b, sizeof(b), "%s", why);
    for (const auto &k : kSay) {
        if (strstr(b, k.has) != nullptr) {
            note(k.say);
            return true;
        }
    }
    note(why);
    return true;
}

/* The faults that switch the output off (board_faults.h). */
PA_COLD uint8_t trip()
{
    static PA_COLD_DATA const uint8_t kTrip[] = {FAULT_ILIM_TRIP, FAULT_LIMIT_OFF, FAULT_OVP, FAULT_SUPPLY_DROP, FAULT_PD_LOST, FAULT_PUMP, FAULT_SELFTEST, FAULT_HSE_LOST, FAULT_WATCHDOG};
    const uint64_t live = Fault::live();
    for (const uint8_t c : kTrip) {
        if (((live >> c) & 1u) != 0u) {
            return c;
        }
    }
    return 0u;
}

uint32_t setMv() { return ScpiDev::volt() / 1000u; }   /* the unit's own, as the PC reads it: 0 V until somebody sets one */

uint32_t setUa()
{
    const uint32_t ua = ScpiDev::curr();
    return ua != 0u ? ua : CFG_UI_DEF_UA;
}

/* Output on with the values the screen shows, also when nobody set any yet. */
PA_COLD const char *outputOn()
{
    if (trip() != 0u) {
        return "Clear the fault first";
    }
    if (SourceMode::active()) {   /* a battery or a sequence from the PC: it brings its own voltage */
        return ScpiDev::output(true);
    }
    const uint32_t mv = setMv(), ua = setUa();
    if (const char *w = ScpiDev::setCurr(ua)) {
        return w;
    }
    if (const char *w = ScpiDev::setVolt(mv * 1000u)) {
        return w;
    }
    return ScpiDev::output(true);
}

PA_COLD void sweepStop(const char *why)
{
    s_swOn = false;
    (void)ScpiDev::output(false);
    note(why);
}

PA_COLD void sweepStart()
{
    const uint32_t n = s_ui->sweepN;
    if (n == 0u || n > kSteps) {
        return;
    }
    for (uint32_t k = 0; k < n; k++) {
        s_step[k] = s_ui->sweep[k];
    }
    s_steps = (uint8_t)n;
    s_from  = s_step[0].mv;   /* a ramp first has nothing to ramp from: it holds */
    const uint32_t user = s_swBack ? s_swUser : setMv();
    if (const char *w = ScpiDev::setVolt(s_from * 1000u)) {
        refused(w);
        return;
    }
    s_swUser = user;
    s_swMv   = s_from;
    s_swBack = true;
    if (const char *w = outputOn()) {
        refused(w);
        return;
    }
    s_swOn       = true;
    s_swWait     = true;   /* the time starts when the output is on */
    s_at         = 0u;
    s_st.sweepMs = 0u;
}

/* Every CFG_UI_STEP_MS: the voltage for now. The setpoint ramp in Setpoints smooths between two of them. */
PA_COLD void sweep()
{
    const ScpiDev::Out o = ScpiDev::out();
    if (o == ScpiDev::Out::Off) {
        s_swOn = false;   /* a trip, the OUTPUT key or the PC switched it off */
        note("Sequence stopped");
        return;
    }
    if (s_swWait) {
        if (o != ScpiDev::Out::On) {
            return;
        }
        s_swWait = false;
        s_t0 = s_begin = millis();
    }
    s_st.sweepMs = msSince(s_begin);
    while (msSince(s_t0) >= s_step[s_at].ms) {   /* steps gone by: at most kSteps, no wait */
        s_t0 += s_step[s_at].ms;
        s_from = s_step[s_at].mv;
        if (++s_at >= s_steps) {
            sweepStop("Sequence done");
            return;
        }
    }
    const Step &p  = s_step[s_at];
    uint32_t    mv = p.mv;
    if (p.ramp != 0u) {   /* mV x ms in 32 bits: a step over 65 s counts in 16 ms */
        const uint32_t sh = p.ms > 65535u ? 4u : 0u, ms = p.ms >> sh, now = msSince(s_t0) >> sh;
        const uint32_t d  = p.mv > s_from ? p.mv - s_from : s_from - p.mv, part = d * (now < ms ? now : ms) / ms;
        mv = p.mv > s_from ? s_from + part : s_from - part;
    }
    if (mv != ScpiDev::volt() / 1000u) {
        if (ScpiDev::setVolt(mv * 1000u) != nullptr) {
            sweepStop("Sequence stopped");
            return;
        }
        s_swMv = mv;
    }
}

/* After a sweep. A voltage set since then stays. */
PA_COLD void sweepBack()
{
    if (ScpiDev::volt() / 1000u != s_swMv) {
        s_swBack = false;
    } else if (ScpiDev::out() == ScpiDev::Out::Off) {   /* never moves a live output */
        s_swBack = false;
        (void)refused(ScpiDev::setVolt(s_swUser * 1000u));
    }
}

uint8_t from255(uint8_t v) { return (uint8_t)((v * 100u + 127u) / 255u); }
PA_COLD uint8_t to255(uint32_t p) { return (uint8_t)(((p > 100u ? 100u : p) * 255u + 50u) / 100u); }

PA_COLD void display(uint8_t clear, uint8_t set)
{
    s_disp    = (uint8_t)((s_disp & ~clear) | set);
    s_dispDue = true;
}

PA_COLD void backlight(uint32_t p) { PanelLink::saveBacklight((uint8_t)(p < CFG_UI_BL_MIN ? CFG_UI_BL_MIN : p)); }

PA_COLD void keep(uint8_t rec)
{
    s_due |= rec;
    s_dueAt = millis();
    s_wait  = CFG_UI_SAVE_MS;
}

/* The inputs' level shifter gets one step of CFG_UI_STEP_MS to settle, else switching it on is the edge. */
PA_COLD void trigger(bool on)
{
    Logic::disarm();
    s_armSoon = on;
    if (on && !Logic::enabled()) {
        Logic::enable(true);
    }
}

PA_COLD void trigSet(uint8_t clear, uint8_t set)
{
    s_sv.trig = (uint8_t)((s_sv.trig & ~clear) | set);
    keep(kSrcRec);
    if (s_armSoon || Logic::armed()) {
        trigger(true);
    }
}

/* All records are read. The limits count at once; the rest waits for useRest(). */
PA_COLD void useLimits()
{
    if (s_rec[2].seq != 0u) {
        Relay::setDischargeMs(s_lim.disMs);
        Protect::overCurrent(s_lim.overMa, s_lim.overUs);
        LimitMode::set(LimitLogic::unpack(s_lim.atLimit));
        (void)refused(OutputSeq::setMaxMv(s_lim.maxMv));
        (void)refused(OutputSeq::setMaxUa(s_lim.maxUa));
    }
    if (s_rec[0].seq == 0u) {   /* never saved */
        s_sv.discharge = Relay::autoDischarge() ? 1u : 0u;
    } else {
        (void)refused(ScpiDev::setOvp(s_sv.ovpMv * 1000u));
        (void)Protect::powerMw(s_sv.ldoMw);
        Relay::setAutoDischarge(s_sv.discharge != 0u);
        Protect::fold(s_sv.guard != 0u);
        if (ScpiDev::curr() == 0u) {   /* else the PC was first */
            (void)refused(ScpiDev::setCurr(s_sv.ua));
        }
    }
    uint32_t n = 0u;
    for (; n < kSteps && (s_swImg[n] >> 15) != 0u; n++) {
        const uint32_t x = s_swImg[n];
        s_ui->sweep[n]   = {(uint8_t)((x >> 14) & 1u), 0u, (uint16_t)(x & 0x3FFFu), (x >> 15) * 10u};
    }
    s_ui->sweepN = n;
}

/* After the auto-zero at the start, which uses the setpoint and the ranges itself. */
PA_COLD void useRest()
{
    if (s_rec[0].seq == 0u || ScpiDev::out() != ScpiDev::Out::Off) {
        return;   /* never moves a live output */
    }
    if (ScpiDev::volt() == 0u) {
        (void)refused(ScpiDev::setVolt(s_sv.mv * 1000u));
    }
    (void)refused(ScpiDev::setRange(s_sv.range));
    (void)refused(ScpiDev::setSense(s_sv.sense != 0u));
}

PA_COLD void loaded(Store::Rec &)
{
    s_asked = false;
    if (++s_loaded == kRead) {
        useLimits();
    }
}

PA_COLD void stored(Store::Rec &r)
{
    if (r.res != Store::Ok) {
        s_defaults = false;
        note("Settings not saved");
    }
}

/* Set by the page, the app or a command: into the record too. Limits soon, the voltage and current late: a sequence of
 * them would wear the EEPROM. */
void follow()
{
    if (s_defaults || CurCal::busy()) {
        return;   /* after SYST:FACT the record holds the defaults. A calibration has settings of its own: a power cut in it kept "hold at the limit" */
    }
    Saved n     = s_sv;
    n.ovpMv     = (uint16_t)(ScpiDev::ovp() / 1000u);
    n.ldoMw     = (uint16_t)Protect::powerMw();
    n.range     = ScpiDev::rangeSet();
    n.sense     = ScpiDev::sense() ? 1u : 0u;
    n.discharge = Relay::autoDischarge() ? 1u : 0u;
    n.guard     = Protect::foldOn() ? 1u : 0u;
    if (memcmp(&n, &s_sv, sizeof(n)) != 0) {
        s_sv = n;
        keep(kSrcRec);
    }
    const Limits l = {(uint16_t)Relay::dischargeMs(), (uint16_t)OutputSeq::maxMv(), OutputSeq::maxUa(), Protect::overDelayUs(),
                      (uint16_t)Protect::overMa(), (uint8_t)1u, LimitLogic::pack(LimitMode::get())};
    if (memcmp(&l, &s_lim, sizeof(l)) != 0) {
        s_lim = l;
        keep(kLimRec);
    }
    const uint32_t mv = ScpiDev::volt() / 1000u, ua = ScpiDev::curr();
    if (SourceMode::active() || Cal::guiding() || s_swOn || s_swBack || mv == 0u || ua == 0u || (mv == s_sv.mv && ua == s_sv.ua)) {
        return;   /* a battery, a sequence, a sweep or a calibration moves them; 0: not set yet */
    }
    s_sv.mv = (uint16_t)mv;
    s_sv.ua = ua;
    if (s_due != 0u && s_wait == CFG_UI_SAVE_MS) {
        return;   /* goes with what is saved soon */
    }
    keep(kSrcRec);
    s_wait = CFG_UI_SAVE_FAR_MS;
}

/* One small step per call: read the records at the start, later save what was changed. Store never waits. */
PA_COLD void records()
{
    if (s_loaded < kRead) {
        if (!s_asked && Settings::done()) {
            s_asked = Store::load(s_rec[s_loaded], loaded);
        }
        return;
    }
    if (s_loaded < kInUse) {
        const char *why;
        if (!ScpiDev::zeroing(why)) {
            s_loaded = kInUse;
            useRest();
        }
        return;
    }
    const uint32_t age = msSince(s_dueAt);
    if (Store::busy() || (!s_now && (age < s_wait || s_swOn || (!OutputSeq::settled() && age < CFG_UI_SAVE_MAX_MS)))) {
        return;
    }
    const uint8_t i = (s_due & kSrcRec) != 0u ? 0u : (s_due & kSwpRec) != 0u ? 1u : 2u;
    if (i == 1u) {
        const uint32_t n = s_ui->sweepN;
        for (uint32_t k = 0; k < kSteps; k++) {
            const Step p = s_ui->sweep[k];
            s_swImg[k]   = k < n ? p.mv | (p.ramp != 0u ? 1u << 14 : 0u) | ((p.ms + 5u) / 10u) << 15 : 0u;
        }
    }
    if (Store::save(s_rec[i], stored)) {
        s_due &= (uint8_t)~(1u << i);
    }
}

PA_COLD void resetAll()
{
    display(0xFFu, 0u);
    backlight(CFG_PANEL_BL_DEF);
    PanelLink::setLedBright(CFG_PANEL_BRIGHT_DEF);
    PanelLink::setLedRest(CFG_PANEL_REST_DEF);
    PanelLink::setVolume(to255(CFG_UI_DEF_VOL));
    PanelLink::setFan(CFG_PANEL_FAN_AUTO);
    PanelLink::setTheme(0u);
    refused(ScpiDev::setOvp(CFG_OVP_DEFAULT_MV * 1000u));
    (void)Protect::powerMw(CFG_LDO_P_MAX_MW);
    refused(ScpiDev::setRange(0u));
    refused(ScpiDev::setSense(false));
    Relay::setAutoDischarge(false);
    Protect::fold(true);
    Relay::setDischargeMs(CFG_DISCHARGE_MAX_MS);
    Protect::overCurrent(CFG_ISET_MAX_MA, CFG_OCP_DELAY_US);
    LimitMode::set(LimitLogic::unpack(0u));
    (void)OutputSeq::setMaxMv(CFG_VOUT_MAX_MV);
    (void)OutputSeq::setMaxUa(CFG_ISET_MAX_MA * 1000u);
    trigger(false);
    s_sv = kSvDef;
    keep(kSrcRec);
    if (ScpiDev::out() == ScpiDev::Out::Off) {   /* never moves a live output */
        refused(ScpiDev::setVolt(CFG_UI_DEF_MV * 1000u));
        refused(ScpiDev::setCurr(CFG_UI_DEF_UA));
    }
}

/* The ops from kRelay on, one setting each: the same call as the command of the PC. */
PA_COLD_DATA const ScpiDev::Par kOpPar[] = {ScpiDev::Par::Relay, ScpiDev::Par::ChargeFirst, ScpiDev::Par::DisTime, ScpiDev::Par::OverCurr,
                                            ScpiDev::Par::OverDelay, ScpiDev::Par::MaxVolt, ScpiDev::Par::MaxCurr,
                                            ScpiDev::Par::RangeLow, ScpiDev::Par::RangeMid, ScpiDev::Par::StartZero, ScpiDev::Par::Dhcp,
                                            ScpiDev::Par::TrigPort, ScpiDev::Par::BattSpeed, ScpiDev::Par::BattEmpty};

/* The battery chosen on the unit, in the calls of the app's Start: stop what runs, the pack, then on. */
PA_COLD void battPick(bool start)
{
    const Pick p = s_ui->pick;
    if (start) {
        if (trip() != 0u) {
            note("Clear the fault first");
            return;
        }
        if (s_swOn) {
            sweepStop("Sequence stopped");
        }
        if ((SourceMode::sequence() && refused(ScpiDev::set(ScpiDev::Par::SeqState, 0u))) ||
            (SourceMode::battOn() && refused(ScpiDev::set(ScpiDev::Par::BattState, 0u)))) {
            return;
        }
    } else if (SourceMode::battOn()) {
        note("Stop the battery first");
        return;
    }
    uint32_t uv[21];
    for (uint8_t i = 0; i < 21u; i++) {
        uv[i] = p.mv[i] * 1000u;
    }
    if (refused(ScpiDev::battCurve(uv)) || refused(ScpiDev::set(ScpiDev::Par::BattCap, p.capUah)) ||
        refused(ScpiDev::set(ScpiDev::Par::BattRes, p.resUohm)) || refused(ScpiDev::set(ScpiDev::Par::BattCut, p.cutMv * 1000u)) ||
        refused(ScpiDev::set(ScpiDev::Par::BattSoc, p.soc * 10000u)) || !start ||
        refused(ScpiDev::set(ScpiDev::Par::BattState, 1u))) {
        return;
    }
    if (ScpiDev::out() == ScpiDev::Out::Off) {
        refused(outputOn());
    }
}

PA_COLD void run(uint8_t op, uint32_t a)
{
    if (op >= kRelay && op - kRelay < (int)(sizeof(kOpPar) / sizeof(kOpPar[0]))) {
        refused(ScpiDev::set(kOpPar[op - kRelay], a));
        return;
    }
    switch (op) {
    case kDisRelay: refused(ScpiDev::discharge(a != 0u)); break;
    case kPulseDelay:
    case kPulseWidth: {
        uint32_t d = 0u, w = 0u;
        ScpiDev::pulse(d, w);
        refused(ScpiDev::setPulse(op == kPulseDelay ? a : d, op == kPulseWidth ? a : w));
        break;
    }
    case kSendPulse: refused(ScpiDev::trigger()); break;
    case kReboot:    refused(ScpiDev::restart()); break;
    case kFactory:   refused(ScpiDev::factory()); break;
    case kSetMv:
        if (s_swOn) {
            note("Stop the sequence first");
            break;
        }
        if (!refused(ScpiDev::setVolt(a * 1000u))) {
            s_sv.mv = (uint16_t)a;
            keep(kSrcRec);
        }
        break;
    case kSetUa:
        if (!refused(ScpiDev::setCurr(a))) {
            s_sv.ua = a;
            keep(kSrcRec);
        }
        break;
    case kSetOvpMv:
        if (!refused(ScpiDev::setOvp(a * 1000u))) {
            s_sv.ovpMv = (uint16_t)a;
            keep(kSrcRec);
        }
        break;
    case kSetLdoMw:
        if (!Protect::powerMw(a)) {
            note("Out of range");
            break;
        }
        s_sv.ldoMw = (uint16_t)a;
        keep(kSrcRec);
        break;
    case kRange:
        if (!refused(ScpiDev::setRange((uint8_t)a))) {
            s_sv.range = (uint8_t)a;
            keep(kSrcRec);
        }
        break;
    case kSense:
        if (!refused(ScpiDev::setSense(a != 0u))) {
            s_sv.sense = a != 0u ? 1u : 0u;
            keep(kSrcRec);
        }
        break;
    case kDischarge:
        Relay::setAutoDischarge(a != 0u);
        s_sv.discharge = a != 0u ? 1u : 0u;
        keep(kSrcRec);
        break;
    case kGuard:
        Protect::fold(a != 0u);
        s_sv.guard = a != 0u ? 1u : 0u;
        keep(kSrcRec);
        break;
    case kAtLimit:   LimitMode::set({a < LimitLogic::kModes ? (LimitLogic::Mode)a : LimitLogic::Hold, LimitMode::get().ms}); break;
    case kLimitMs:   LimitMode::set({LimitMode::get().mode, (uint16_t)(a < CFG_LIMOFF_MAX_MS ? a : CFG_LIMOFF_MAX_MS)}); break;
    case kTrigSrc:   trigSet(7u, (uint8_t)(a & 7u)); break;
    case kTrigEdge:  trigSet(8u, a != 0u ? 8u : 0u); break;
    case kTrigPre:
        s_sv.pre = (uint8_t)(a < 100u ? a : 100u);
        keep(kSrcRec);
        break;
    case kTrigArm:   trigger(a != 0u); break;
    case kKeepSweep: keep(kSwpRec); break;
    case kBacklight: backlight(a); break;
    case kKeyLights: PanelLink::setLedBright(to255(a)); break;
    case kKeyRest:   PanelLink::setLedRest((uint8_t)a); break;
    case kVolume:    PanelLink::setVolume(to255(a)); break;
    case kAverage:   display(kBitAvg, (uint8_t)(a < 5u ? a : 0u)); break;
    case kIntro:     display(kBitIntroOff, a != 0u ? 0u : kBitIntroOff); break;
    case kHide:      refused(ScpiDev::setHide((a < 100u ? a : 100u) * 10000u)); break;
    case kUnits:     display(kBitUnits, a != 0u ? kBitUnits : 0u); break;
    case kLook:      display(kBitLook, (uint8_t)((a < 3u ? a : 0u) << kLookShift)); break;
    case kFan:       PanelLink::setFan((uint8_t)a); break;
    case kKeyTheme:  PanelLink::setTheme((uint8_t)a); break;
    case kZero:
        if (ScpiDev::zeroed()) {   /* pressed again: undone */
            ScpiDev::zeroOff();
            note("Zero removed");
        } else if (const char *w = ScpiDev::zero(a != 0u)) {
            refused(w);
        } else {
            note(ScpiDev::out() == ScpiDev::Out::Off ? (a != 0u ? "Full zero, all ranges" : "Zeroing all ranges") : "Current zeroed");
        }
        break;
    case kClearTrip: ScpiDev::clearFaults(); break;
    case kResetTotals:
        if (a != 2u) {   /* 0: all, 1: the charge, 2: the energy and its time */
            s_st.nC = s_remC = 0;
        }
        if (a != 1u) {
            s_st.nJ = s_remE = 0;
            s_st.totalMs = s_remT = 0u;
        }
        break;
    case kInputs:
        if (a == 0u) {
            trigger(false);
        }
        Logic::enable(a != 0u);
        break;
    case kSweep:
        if (a != 0u && !s_swOn) {
            sweepStart();
        } else if (a == 0u && s_swOn) {
            sweepStop("Sequence stopped");
        }
        break;
    case kOut:   /* the knob on the display: the same as the OUTPUT key */
        if (a == 0u) {
            (void)ScpiDev::output(false);
        } else {
            refused(outputOn());
        }
        break;
    case kBatt:   /* 0: the app's Stop battery: the battery ends and the output goes off */
        refused(ScpiDev::set(ScpiDev::Par::BattState, a));
        if (a == 0u) {
            (void)ScpiDev::output(false);
        }
        break;
    case kBattPick: battPick(a != 0u); break;
    case kBattSoc: refused(ScpiDev::set(ScpiDev::Par::BattSoc, (a < 100000u ? a : 100000u) * 1000u)); break;
    case kResetAll: resetAll(); break;
    default:        break;
    }
}

bool commands()
{
    const uint32_t wr = s_ui->wr;
    if (wr == s_rd) {
        return false;
    }
    mboxFence();
    if (wr - s_rd > 8u) {
        s_rd = wr - 8u;   /* V3F never overruns the ring; its restart may */
    }
    for (; s_rd != wr; s_rd++) {
        const Cmd &c = s_ui->cmd[s_rd & 7u];
        run(c.op, c.arg);
    }
    return true;
}

/* A new reading, once CapModel has one. Without one the stream is off (a restart, ACQ OFF): with the output off nothing else
 * reads the voltage, so it is started again. Until it runs the slow readings, every CFG_UI_READ_MS. */
PA_COLD_SEC bool newReading(bool got, const CapModel::Window &w)   /* 10 a second */
{
    Reading &r = s_st.r;
    bool     v = false, i = false;
    if (got) {
        const int32_t uv = ScpiBoard::shownUv(w.uv);
        CapModel::windowOff(uv - (int32_t)w.uv);
        r.v[0] = uv > 0 ? (uint32_t)uv : 0u;
        r.v[1] = w.uvLo < r.v[0] ? w.uvLo : r.v[0];
        r.v[2] = w.uvHi > r.v[0] ? w.uvHi : r.v[0];
        v      = true;
        i      = !w.none;   /* none: a setpoint move took the whole time */
        r.i[0] = i ? w.na : 0;
        r.i[1] = i ? w.naLo : 0;
        r.i[2] = i ? w.naHi : 0;
        r.p[0] = i ? w.nw : 0;
        r.p[1] = i ? w.nwLo : 0;
        r.p[2] = i ? w.nwHi : 0;
    } else {
        if (!Acq::owns()) {
            (void)Acq::start();
        }
        uint32_t mv = 0u, ua = 0u;
        uint16_t nano = 0u;
        v = Ovp::outMv(mv, CFG_LIVE_MAX_AGE_MS);
        i = OutCurrent::showUa(ua, nano, CFG_LIVE_MAX_AGE_MS);
        r.v[0] = r.v[1] = r.v[2] = mv * 1000u;
        r.i[0] = r.i[1] = r.i[2] = (int64_t)ua * 1000 + nano;
        r.p[0] = r.p[1] = r.p[2] = divSigned((int64_t)mv * r.i[0], 1000u);
    }
    if (!Relay::k1Closed()) {   /* behind the open relay: not at the posts (owner 12-27) */
        r      = {};
        r.v[0] = r.v[1] = r.v[2] = CapModel::postsUv();
        v = i = true;
    }
    const uint32_t us = usSince(s_stepUs);
    s_stepUs += us;
    s_readAt = millis();
    s_st.flags = (uint16_t)((s_st.flags & ~(kVoltOk | kAmpOk)) | (v ? kVoltOk : 0u) | (i ? kAmpOk : 0u));
    s_st.n++;
    if (!v || !i || (s_st.flags & kOn) == 0u || us > 1000000u) {
        return true;   /* totals: output on only, and only what was measured */
    }
    /* nA x us: a million of them are one nC. Current and power hold for the whole time since the last reading. */
    s_remC += r.i[0] * us;
    s_remE += r.p[0] * us;
    const int64_t c = divSigned(divSigned(s_remC, 1000u), 1000u), e = divSigned(divSigned(s_remE, 1000u), 1000u);
    s_remC -= c * 1000000;
    s_remE -= e * 1000000;
    s_st.nC += c;
    s_st.nJ += e;
    s_remT += us;
    s_st.totalMs += s_remT / 1000u;
    s_remT %= 1000u;
    return true;
}

bool reading()   /* every CFG_UI_STEP_MS */
{
    CapModel::Window w;
    const bool       got = CapModel::takeWindow(w);
    if (!got && msSince(s_readAt) < CFG_UI_READ_MS + CFG_UI_READ_MS / 2u) {
        return false;
    }
    return newReading(got, w);
}

uint8_t mode()
{
    if ((s_st.flags & kOn) == 0u) {
        return kModeNone;
    }
    if ((s_st.flags & (kVoltOk | kAmpOk)) != (kVoltOk | kAmpOk)) {
        return kCv;
    }
    const uint32_t mv = s_st.r.v[0] / 1000u, set = ScpiDev::volt() / 1000u;
    const int64_t  na = s_st.r.i[0];
    if (mv < CFG_UI_SHORT_MV && set > 1000u && na > CFG_UI_SHORT_NA && msSince(s_onAt) > CFG_UI_SETTLE_MS) {
        return kShort;
    }
    if (Protect::powerLimited()) {
        return kCp;
    }
    return na >= (int64_t)(ScpiDev::curr() / 1000u * CFG_UI_CC_PERMILLE) * 1000 ? kCc : kCv;
}

/* A firmware update has the whole screen; how it ended stays CFG_FW_END_MS */
void updNow()
{
    static uint32_t s_endAt;
    using FwUpdate::Stage;
    const Stage t = FwUpdate::stage();
    uint8_t     u = kUpdNone;
    if (t >= Stage::Copy) {
        u = (uint8_t)((uint8_t)t - (uint8_t)Stage::Copy + kUpdCopy);
        if ((u == kUpdRestart || u == kUpdTrial) && FwUpdate::now().what[0] == 'p') {
            u = (uint8_t)(u - kUpdRestart + kUpdPanelRestart);
        }
        if (t < Stage::Done) {
            s_endAt = millis();
        } else if (millis() - s_endAt >= CFG_FW_END_MS) {
            u = kUpdNone;
        }
    }
    static bool s_on;
    const bool  on = t >= Stage::Copy && t < Stage::Done;
    if (on != s_on) {
        s_on = on;
        PanelLink::swapSoon(on);   /* the POWER light purple and the keys dead from the first moment to the last (owner 12-30) */
    }
    s_st.upd    = u;
    s_st.updPct = FwUpdate::percent();
}
/* An update: what the display has drawn, into the log beside the loader's lines. */
PA_COLD void updDrawn()
{
    static uint8_t s_drawn;
    const uint8_t  d = g_mailbox.disp.ram;
    if (d != s_drawn) {
        s_drawn = d;
        Debug::printf("  upd %u %u, drawn %d\r\n", (unsigned)FwUpdate::stage(), (unsigned)FwUpdate::percent(), (int)d - 1);
    }
}
static_assert((uint8_t)FwUpdate::Stage::Failed - (uint8_t)FwUpdate::Stage::Copy == kUpdFailed - kUpdCopy, "same order");

/* Battery mode for the screens, with every snapshot: 10 a second. */
PA_COLD void battery()
{
    s_st.batt    = kBattOff;
    const BattLogic::Pack &pk = SourceMode::pack();
    s_st.battSet = pk.curve ? 1u : 0u;
    if (s_st.battSet == 0u) {
        return;
    }
    SourceMode::BattInfo i;
    SourceMode::battInfo(i, false);
    s_st.battSoc    = (uint16_t)((i.soc + 5000u) / 10000u);
    s_st.battStart  = (uint16_t)((SourceMode::battStart() + 5000u) / 10000u);
    s_st.battUah    = i.usedUah;
    for (uint8_t k = 0; k < 21u; k++) {
        s_st.battMv[k] = (uint16_t)((pk.uv[k] + 500u) / 1000u);
    }
    if (SourceMode::battOn()) {
        s_st.batt = i.state == SourceMode::Batt::Paused ? kBattPaused : i.state == SourceMode::Batt::Empty ? kBattEmpty
                  : ScpiDev::out() != ScpiDev::Out::On ? kBattWaits : kBattRuns;   /* SourceMode::battWaits() says the same */
    }
}

/* The settings only the setup pages show: with every snapshot, 10 a second. */
PA_COLD void more(Set &s)
{
    s.relay       = (uint8_t)ScpiDev::get(ScpiDev::Par::Relay);
    s.chargeFirst = (uint8_t)ScpiDev::get(ScpiDev::Par::ChargeFirst);
    s.disRelay    = ScpiDev::discharging() ? 1u : 0u;
    s.disMs       = (uint16_t)(ScpiDev::get(ScpiDev::Par::DisTime) / 1000u);
    s.overMa      = (uint16_t)(ScpiDev::get(ScpiDev::Par::OverCurr) / 1000u);
    s.overUs      = ScpiDev::get(ScpiDev::Par::OverDelay);
    s.maxMv       = (uint16_t)(ScpiDev::get(ScpiDev::Par::MaxVolt) / 1000u);
    s.maxUa       = ScpiDev::get(ScpiDev::Par::MaxCurr);
    s.startZero   = (uint8_t)ScpiDev::get(ScpiDev::Par::StartZero);
    s.trigPort    = (uint8_t)ScpiDev::get(ScpiDev::Par::TrigPort);
    s.dhcp        = (uint8_t)ScpiDev::get(ScpiDev::Par::Dhcp);
    bool up = false, fast = false, full = false;
    ScpiDev::link(up, fast, full);
    s.lanLink = !up ? 0u : (uint8_t)(1u + (fast ? 2u : 0u) + (full ? 1u : 0u));
    bool     usb = false;
    uint32_t mv  = 0u;
    ScpiDev::supply(usb, mv);
    s.usbIn = usb ? 1u : 0u;
    s.lowUa = (uint16_t)ScpiDev::get(ScpiDev::Par::RangeLow);
    s.midMa = (uint16_t)(ScpiDev::get(ScpiDev::Par::RangeMid) / 1000u);
    s.swNs  = ScpiDev::rangeTimeNs();
    ScpiDev::pulse(s.pulseDelayUs, s.pulseWidthUs);
    s.mask = ScpiDev::get(ScpiDev::Par::Mask);
    s.battCapUah  = ScpiDev::get(ScpiDev::Par::BattCap);
    s.battResUohm = ScpiDev::get(ScpiDev::Par::BattRes);
    s.battCutMv   = (uint16_t)(ScpiDev::get(ScpiDev::Par::BattCut) / 1000u);
    s.battSpeed   = (uint8_t)ScpiDev::get(ScpiDev::Par::BattSpeed);
    s.battEmpty   = (uint8_t)ScpiDev::get(ScpiDev::Par::BattEmpty);
}

/* Everything a screen shows besides the readings: with a new reading, a command or a trigger, 10 a second. */
PA_COLD_SEC void state()
{
    const ScpiDev::Out o  = ScpiDev::out();
    const bool         on = o == ScpiDev::Out::On;
    if (on && (s_st.flags & kOn) == 0u) {
        s_onAt = millis();
    }
    uint32_t f = s_st.flags & (kVoltOk | kAmpOk);
    f |= on ? kOn : o == ScpiDev::Out::Starting ? kStarting : 0u;
    f |= s_dispLoaded ? kSettings : 0u;
    f |= Logic::enabled() ? kInputsOn : 0u;
    f |= s_swOn ? kSweeping : 0u;
    f |= s_armSoon || Logic::armed() ? kArmed : 0u;
    f |= s_hit ? kHit : 0u;
    f |= LimitMode::folded() ? kFolded : 0u;
    f |= s_loaded >= kRead ? kSweepIn : 0u;
    f |= Cal::refOn() ? kZeroed : 0u;
    const uint8_t rs = ScpiDev::rangeState();
    f |= rs == 1u ? kOver : 0u;
    static uint32_t gateMs;
    if (UsbPd::sourceGate() == nullptr) {
        gateMs = millis();
    }
    s_st.alert   = (uint8_t)((rs > 1u ? kLeft : 0u) | (msSince(gateMs) > CFG_UI_WEAK_MS ? kWeakUsb : 0u));
    s_st.zeroPct = ScpiDev::zeroSweep();
    if (Services::streaming()) {
        s_stream = true;
        f |= s_recOn ? kRec : 0u;
    } else if (s_stream || msSince(s_recAt) > CFG_UI_REC_MS) {
        s_stream = s_recOn = false;   /* the page closed or the link went: the recording is over */
    }
    uint32_t mv = 0u, epoch;
    if (Protect::vinMv(mv, CFG_LIVE_MAX_AGE_MS)) {
        f |= kVinOk;
    }
    s_st.vinMv = mv;
    if (PanelLink::epochNow(epoch)) {
        f |= kClockOk;
        s_st.clockS = epoch % 86400u;
    } else {
        s_st.clockS = millis() / 1000u;
    }
    s_st.flags          = (uint16_t)f;
    s_st.mode           = mode();
    s_st.rangeNow       = ScpiDev::rangeNow();
    s_st.inputs         = Logic::read();
    s_st.trip           = trip();
    battery();
    updNow();
    const uint64_t live = Fault::live();
    s_st.faultsLo       = (uint32_t)live;
    s_st.faultsHi       = (uint32_t)(live >> 32);
    s_st.ip             = Net::ip();
    s_st.usb            = Net::usbKind();
    s_st.hostId         = Net::hostId();
    PanelLink::Status p;
    s_st.tempDc = PanelLink::status(p) ? p.ntcDc : (int16_t)CFG_PANEL_NTC_NONE;

    const PanelLink::Look l = PanelLink::look();
    Set                  &s = s_st.set;
    const Set             was = s;
    static bool           have, ran;
    static uint8_t        hid;
    s.mv        = setMv();
    s.ua        = setUa();
    s.ovpMv     = ScpiDev::ovp() / 1000u;
    s.ldoMw     = Protect::powerMw();
    s.range     = ScpiDev::rangeSet();
    s.sense     = ScpiDev::sense() ? 1u : 0u;
    s.discharge = Relay::autoDischarge() ? 1u : 0u;
    s.guard     = Protect::foldOn() ? 1u : 0u;
    s.atLimit   = LimitMode::get().mode;
    s.limitMs   = LimitMode::get().ms;
    s.backlight = PanelLink::backlight();
    s.keyLights = from255(l.bright);
    s.keyRest   = l.rest;
    s.volume    = from255(l.volume);
    s.fan       = l.fan;
    s.keyTheme  = l.theme;
    const uint8_t a = s_disp & kBitAvg, k = (uint8_t)((s_disp & kBitLook) >> kLookShift);
    s.average  = a < 5u ? a : 0u;
    s.introOff = (s_disp & kBitIntroOff) != 0u ? 1u : 0u;
    s.units    = (s_disp & kBitUnits) != 0u ? 1u : 0u;
    s.look     = k < 3u ? k : 0u;
    s.trigSrc  = s_sv.trig & 7u;
    s.trigFall = (s_sv.trig >> 3) & 1u;
    s.trigPre  = s_sv.pre;
    s.hide     = Settings::get().hide;
    more(s);
    /* counted: everything the app shows too, the fields before backlight */
    if (have && (memcmp(&was, &s, offsetof(Set, backlight)) != 0 || ran != s_swOn || hid != Settings::get().hide)) {
        s_changes++;
    }
    have = true;
    ran  = s_swOn;
    hid  = Settings::get().hide;
}

/* Every setting an app shows and state() does not count, a few a step: all of them within 80 ms. The relays at once.
 * The battery's charge moves by itself and is no setting. */
void watch()
{
    constexpr uint8_t kPars = (uint8_t)ScpiDev::Par::LimitDelay + 1u, kStep = 4u;
    static uint32_t   was[kPars], relays;
    static uint8_t    at;
    static bool       have;
    bool              moved = false;
    for (uint8_t i = 0u; i < kStep; i++) {
        const ScpiDev::Par p = (ScpiDev::Par)at;
        if (p != ScpiDev::Par::BattSoc) {
            const uint32_t v = ScpiDev::get(p);
            moved |= have && v != was[at];
            was[at] = v;
        }
        if (++at == kPars) {
            at   = 0u;
            have = true;
            break;
        }
    }
    const uint32_t r = (Relay::k1Closed() ? 1u : 0u) | (Relay::discharging() ? 2u : 0u) | (Cal::refOn() ? 4u : 0u) | ((uint32_t)ScpiDev::out() << 4);
    moved |= r != relays;
    relays = r;
    if (moved) {
        s_changes++;
    }
}

void publish()
{
    SharedUi      &u   = *s_ui;
    const uint32_t seq = u.seq | 1u;   /* odd: writing */
    s_st.ack           = s_rd;
    u.seq              = seq;
    mboxFence();
    volatile uint32_t *d = reinterpret_cast<volatile uint32_t *>(&u.st);
    const uint32_t    *s = reinterpret_cast<const uint32_t *>(&s_st);
    for (uint32_t i = 0; i < sizeof(State) / 4u; i++) {
        d[i] = s[i];
    }
    mboxFence();
    u.seq = seq + 1u;
}

PA_COLD bool attach()
{
    const SharedDisp &d = g_mailbox.disp;
    if (d.magic != CFG_MBOX_MAGIC || d.ui == 0u) {
        return false;
    }
    s_ui     = reinterpret_cast<SharedUi *>((uintptr_t)d.ui);
    s_rd     = s_ui->wr;
    s_stepUs = micros();
    CapModel::stepsTo(s_ui);
    return true;
}

void settings()
{
    if (!s_dispLoaded && Settings::done()) {
        s_dispLoaded = true;
        s_disp       = s_dispDue ? s_disp : Settings::get().display;
    }
    if (s_dispDue && s_dispLoaded && Settings::setDisplay(s_disp)) {
        s_dispDue = false;   /* the store was free: it is being saved */
    }
}

}  // namespace

namespace {

/* nano-units with their sign; no 64-bit format */
PA_COLD void line(const char *n, const int64_t (&x)[3], const char *u)
{
    Debug::printf("  %s", n);
    for (const int64_t v : x) {
        uint32_t r;
        const uint64_t m = divSmall((uint64_t)(v < 0 ? -v : v), 1000u, &r);
        uint32_t       r2;
        const uint32_t k = (uint32_t)divSmall(m, 1000u, &r2);
        Debug::printf("  %s%lu.%03lu%03lu", v < 0 ? "-" : "", (unsigned long)k, (unsigned long)r2, (unsigned long)r);
    }
    Debug::printf("  %s\r\n", u);
}

PA_COLD int whole(const char *a)   /* -99 to 99, else 100 */
{
    const bool neg = *a == '-';
    a += neg ? 1 : 0;
    int v = *a != '\0' ? 0 : 100;
    for (; *a != '\0' && v < 100; a++) {
        v = *a >= '0' && *a <= '9' ? v * 10 + (*a - '0') : 100;
    }
    return v >= 100 ? 100 : neg ? -v : v;
}

PA_COLD void cmdUi(uint8_t argc, char **argv)
{
    if (argc == 3u && strcmp(argv[1], "key") == 0) {
        const int id = whole(argv[2]);
        if (id >= 0 && id <= 25) {
            PanelLink::keyTest(Mbox::kKeyDown, (uint8_t)id, 0);
            PanelLink::keyTest(Mbox::kKeyUp, (uint8_t)id, 0);
            return;
        }
    }
    if (argc == 3u && strcmp(argv[1], "turn") == 0) {
        const int n = whole(argv[2]);
        if (n >= -20 && n <= 20) {
            PanelLink::keyTest(Mbox::kEnc, 0u, (int8_t)n);
            return;
        }
    }
    if (argc == 2u && strcmp(argv[1], "hold") == 0) {   /* a long push of the knob */
        PanelLink::keyTest(Mbox::kKeyDown, kPushKey, 0);
        PanelLink::keyTest(Mbox::kKeyLong, kPushKey, 0);
        PanelLink::keyTest(Mbox::kKeyUp, kPushKey, 0);
        return;
    }
    if (argc != 1u) {
        Debug::printf("  ui key <0-25>\r\n  ui turn <-20..20>\r\n  ui hold\r\n");
        return;
    }
    const Reading &r = s_st.r;
    const int64_t  v[3] = {(int64_t)r.v[0] * 1000, (int64_t)r.v[1] * 1000, (int64_t)r.v[2] * 1000}, t[3] = {s_st.nC, s_st.nJ, 0};
    Debug::printf("  ui: display %s, reading %lu, flags %04x, mode %u, range %u, trip %u, run %lu ms, changes %lu\r\n", s_ui != nullptr ? "on" : "off",
                  (unsigned long)s_st.n, (unsigned)s_st.flags, (unsigned)s_st.mode, (unsigned)s_st.rangeNow, (unsigned)s_st.trip,
                  (unsigned long)s_st.totalMs, (unsigned long)s_changes);
    line("V", v, "mV: mean, lowest, highest");
    line("I", r.i, "mA");
    line("P", r.p, "mW");
    line("Q, E", t, "mC, mJ");
}

}  // namespace

namespace PanelUi {

PA_COLD void key(uint8_t kind, uint8_t id)
{
    if (kind != Mbox::kKeyDown || id != kOutputKey) {
        return;
    }
    if (ScpiDev::out() != ScpiDev::Out::Off) {   /* at once, also with the display core gone */
        (void)ScpiDev::output(false);
    } else {
        refused(outputOn());
    }
}

}  // namespace PanelUi

PA_COLD void ScpiDev::record(bool on)
{
    s_recOn = on;
    s_recAt = millis();
}

PA_COLD bool ScpiDev::recording() { return s_recOn; }

PA_COLD uint32_t ScpiDev::settingsCount() { return s_changes; }

PA_COLD void ScpiDev::sequence(uint32_t (&v)[4])
{
    v[0] = !s_swOn ? 0u : s_swWait ? 2u : 1u;
    v[1] = s_swOn ? s_at + 1u : 0u;
    v[2] = s_swOn ? 1u : 0u;
    v[3] = s_swOn && !s_swWait ? msSince(s_begin) : 0u;
}

namespace PanelUi {

/* Every CFG_UI_STEP_MS, from flash through the cache: 100 times a second, never every pass. */
PA_COLD_SEC static void step()
{
    updDrawn();
    settings();
    watch();
    if (s_ui == nullptr && !attach()) {
        return;
    }
    if (s_loaded == kInUse) {
        follow();
    }
    if (s_loaded < kInUse || s_due != 0u) {
        records();
    }
    if (s_armSoon) {
        s_armSoon = false;
        Logic::arm(s_sv.trig & 7u, (s_sv.trig & 8u) == 0u);
    }
    const bool hit = Logic::fired();
    if (hit) {
        s_hit = !s_hit;
        note("Triggered");
    }
    const bool cmd = commands();
    if (s_swOn) {
        sweep();
    } else if (s_swBack) {
        sweepBack();
    }
    const bool read = reading();
    const bool moved = (ScpiDev::out() == ScpiDev::Out::On) != ((s_st.flags & kOn) != 0u);
    if (read || cmd || moved || hit) {
        state();
        publish();
    }
}

void task()
{
    if (msSince(s_stepAt) < CFG_UI_STEP_MS) {
        return;
    }
    s_stepAt = millis();
    step();
}


/* SYST:FACT: the records above; records() saves them */
PA_COLD bool factory()
{
    if (s_loaded != kInUse) {
        return false;   /* still being read, that would undo it */
    }
    s_sv         = kSvDef;
    s_lim        = kLimDef;
    s_ui->sweepN = 0u;
    s_due        = kSrcRec | kSwpRec | kLimRec;
    s_dueAt      = millis() - CFG_UI_SAVE_MS;
    s_wait       = CFG_UI_SAVE_MS;
    s_defaults   = true;   /* until the restart */
    return true;
}
PA_COLD void flush() { s_now = s_loaded == kInUse; }
PA_COLD bool saving() { return s_due != 0u && s_loaded == kInUse; }
PA_COLD bool saved() { return s_rec[0].res == Store::Ok && s_rec[1].res == Store::Ok && s_rec[2].res == Store::Ok; }

PA_COLD_DATA const Console::Cmd cmds[] = {
    {"ui", "ui [key <0-25>|turn <n>|hold]: panel screens, reading and test keys", cmdUi},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

PA_COLD bool sweeping() { return s_swOn; }

}  // namespace PanelUi
