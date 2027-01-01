/*
 * board/SourceMode.cpp - see SourceMode.h.
 */
#include "board/SourceMode.h"

#include "board/Acq.h"
#include "board/Cal.h"
#include "board/CapModel.h"
#include "board/CurCal.h"
#include "board/OutputSeq.h"
#include "board/Ovp.h"
#include "board/Relay.h"
#include "board/SeqLogic.h"
#include "board/Setpoints.h"
#include "board_config.h"
#include "pa_age.h"
#include "pa_cold.h"
#include "pa_lock.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"

namespace {

using SourceMode::Batt;

enum class Mode : uint8_t { None, Battery, Sequence };
Mode     s_mode;
bool     s_live;      /* the output is on and the mode moves it; else it waits for the output */
bool     s_first;     /* no current sample seen yet */
uint32_t s_lastUs;    /* the samples up to here are counted */
uint32_t s_uvOut;     /* OUT+ of the last step, for the zero of the current ranges */

BattLogic::Pack s_pack = {{}, 1000000u, 0u, 0u, 1u, false};
BattLogic::Batt s_batt;
uint32_t        s_soc = 100000000u;
uint32_t        s_start = 100000000u;   /* given to start from: the panel starts there again, as the app does */
Batt            s_bst = Batt::Off;
bool            s_hold;

SeqLogic::Item s_items[CFG_SEQ_STEPS];
uint16_t       s_nItems;
uint32_t       s_reps = 1u;
uint32_t       s_seqTopMv, s_seqTopUa;
uint32_t       s_userMv;    /* the set voltage before the sequence */
bool           s_fromOff;   /* it was started with the output off */
bool           s_seqStops;    /* a step has a stop current */
SeqLogic::Run  s_run;
uint16_t       s_sent;        /* the code sent last */
bool           s_rise;        /* the next rise is a new one */
volatile bool  s_seqDone;

uint32_t ceilingUv()
{
    uint32_t       mv  = OutputSeq::maxMv();
    const uint32_t ovp = Ovp::limitMv();
    mv = mv > ovp ? ovp : mv;
    return mv > CFG_BATT_MAX_UV / 1000u ? CFG_BATT_MAX_UV : mv * 1000u;
}

/* In the ramp interrupt */
void seqTick()
{
    uint16_t code;
    bool     fresh;
    if (!s_run.tick(code, fresh)) {
        s_seqDone = true;
        return;
    }
    const SeqLogic::Item &it = s_items[s_run.idx];
    if (fresh) {
        Setpoints::modeLimit(it.iset, it.ua);
        s_rise = true;
    }
    const uint16_t d      = code > s_sent ? (uint16_t)(code - s_sent) : (uint16_t)(s_sent - code);
    const bool     moving = (it.shape == SeqLogic::Ramp && s_run.t < it.ramp) || (it.shape == SeqLogic::Sin && s_run.t < it.hold);
    if (d == 0u || (moving && d < CFG_SEQ_MIN_CODES)) {
        return;   /* every write costs the stream 2 to 3 samples */
    }
    const bool up = code > s_sent;
    (void)Setpoints::modeSet(code, up && s_rise);
    s_rise = !up;
    s_sent = code;
}

/* The mode is over. The output is untouched. */
PA_COLD void finish(const char *why)
{
    const Mode m = s_mode;
    Setpoints::modeStop();
    s_mode = Mode::None;
    s_live = false;
    if (m == Mode::Battery) {
        OutputSeq::keepMv(s_batt.setUv / 1000u);   /* the next OUTP ON: the battery's voltage, not an older setpoint */
        s_soc = s_batt.soc();
        s_bst = s_bst == Batt::Empty ? Batt::Empty : Batt::Off;
    } else {
        OutputSeq::keepMv(s_userMv);   /* the set voltage from before the sequence */
    }
    Debug::printf("\r\n  %s off: %s\r\n", m == Mode::Battery ? "battery" : "sequence", why);
}

/* The output is off: the battery waits with the charge it has, begin() goes on with it */
PA_COLD void park()
{
    Setpoints::modeStop();
    s_live       = false;
    s_batt.lowUs = 0u;
    s_batt.rest();
    OutputSeq::keepMv(s_batt.setUv / 1000u);
}

/* Stopped by hand: the output stays on where it is, as a fixed voltage again */
PA_COLD void toFixed(const char *why)
{
    const bool     seq = s_mode == Mode::Sequence, live = s_live;
    const uint32_t mv = OutputSeq::mv(), ua = OutputSeq::ua();
    finish(why);
    if (live) {
        (void)OutputSeq::setMv(mv);
        if (seq) {
            (void)OutputSeq::setUa(ua);
        }
    }
}

PA_COLD void toOff(const char *why)
{
    OutputSeq::off();
    finish(why);
}

PA_COLD void begin()
{
    s_live   = true;
    s_first  = true;
    s_uvOut  = OutputSeq::mv() * 1000u;
    s_lastUs = micros();
    Acq::Sum drop[4];
    Acq::takeCharge(drop);   /* from now on */
    if (s_mode == Mode::Battery) {
        Setpoints::modeBegin(nullptr, true);
        s_batt.setUv = s_batt.setUv > ceilingUv() ? ceilingUv() : s_batt.setUv;
        (void)Setpoints::modeSet(Setpoints::codeUpUv(s_batt.setUv), true);
    } else {
        s_seqDone = false;
        s_sent    = Setpoints::vsetUserCode();
        s_run.start(s_items, s_nItems, s_reps, s_sent);
        Setpoints::modeBegin(seqTick, false);
    }
}

/* Every current sample since the last call, their mean, and the time they stand for. false = none yet. */
PA_COLD bool current(int64_t &na, uint32_t &dt)
{
    Acq::Sum s[4];
    Acq::takeCharge(s);
    dt = usSince(s_lastUs);
    if (s[CFG_ADC_CH_LDO_VOLT].n != 0u) {
        s_uvOut = CapModel::outUv(s[CFG_ADC_CH_LDO_VOLT]);
    }
    if (s[0].n + s[1].n + s[2].n == 0u) {
        return false;
    }
    bool floor;
    na = CapModel::currentNaWide(s, s_uvOut, floor);
    s_lastUs += dt;
    return true;
}

/* Every CFG_BATT_STEP_US while a battery or a sequence with a stop current runs */
PA_COLD void liveStep()
{
    if (!Acq::owns()) {
        (void)Acq::start();
    }
    int64_t  na = 0;
    uint32_t dt = 0u;
    if (!current(na, dt)) {
        if (dt > (s_first ? CFG_BATT_FIRST_US : CFG_BATT_DT_MAX_US)) {
            toFixed("no current samples");   /* the charge, or the stop current, is not known any more */
        }
        return;
    }
    if (s_first) {
        s_first = false;   /* the stream just came up: from here on */
        return;
    }
    if (dt > CFG_BATT_DT_MAX_US) {
        toFixed("current samples missed");
        return;
    }
    if (s_mode == Mode::Sequence) {
        const uint32_t stop = s_items[s_run.idx].stopUa;
        if (stop != 0u && na > (int64_t)stop * 1000) {
            toOff("stop current");
        }
        return;
    }
    if (s_bst != Batt::On) {
        return;   /* paused or empty: the voltage stands, nothing is counted */
    }
    /* What the unit's own 47 uF takes or gives is not the DUT's: with nothing connected nothing is counted (owner 12-27) */
    const uint32_t uv = s_batt.step(s_pack, na - CapModel::gives(), dt, ceilingUv());
    (void)Setpoints::modeSet(Setpoints::codeUpUv(uv), false);   /* by the measured table, as a fixed voltage: the plain law was 2 mV off at 4.2 V [V] 12-29 */
    if (s_batt.empty()) {
        s_bst = Batt::Empty;
        if (!s_hold) {
            toOff("empty");
        }
    }
}

void live()
{
    if (usSince(s_lastUs) < CFG_BATT_STEP_US) {
        return;
    }
    if (s_mode == Mode::Sequence && !s_seqStops) {
        return;
    }
    liveStep();
}

PA_COLD const char *mayStart()
{
    if (s_mode != Mode::None) {
        return s_mode == Mode::Battery ? "battery on" : "sequence on";
    }
    if (CurCal::busy()) {
        return "calibrating";   /* it has the output: the points it measured at the battery's voltage went into the saved table */
    }
    if (Relay::discharging()) {
        return "discharge on";
    }
    if (Cal::zeroing()) {
        return "zero running";
    }
    return OutputSeq::state() != OutputSeq::St::Off && OutputSeq::state() != OutputSeq::St::On ? "output coming on" : nullptr;
}

}  // namespace

namespace SourceMode {

void task()
{
    if (s_mode == Mode::None) {
        return;
    }
    const bool on = OutputSeq::state() == OutputSeq::St::On;
    if (!s_live) {
        if (on) {
            begin();
        }
        return;
    }
    if (!on) {   /* by hand or by a protection: VSET is 0 already and stays there */
        if (s_mode == Mode::Battery && s_bst != Batt::Empty) {
            park();
        } else {
            finish("output off");
        }
        return;
    }
    if (!Setpoints::modeOn()) {
        if (s_mode == Mode::Battery && s_bst != Batt::Empty && Setpoints::vsetUserCode() == 0u) {
            park();   /* a protection, seen before the output says it is off */
            return;
        }
        finish(Setpoints::vsetUserCode() == 0u ? "output off" : "another setpoint");
        return;
    }
    if (s_mode == Mode::Sequence && s_seqDone) {
        toOff("done");
        return;
    }
    live();
}

bool active() { return s_mode != Mode::None; }
bool sequence() { return s_mode == Mode::Sequence; }
bool needsAcq() { return s_mode == Mode::Battery || (s_mode == Mode::Sequence && s_seqStops); }

PA_COLD uint32_t topMv()
{
    return s_mode == Mode::Sequence ? s_seqTopMv : s_mode == Mode::Battery ? (s_batt.setUv + 999u) / 1000u : 0u;
}
PA_COLD bool startAt(uint32_t &mv, uint32_t &ua)
{
    if (s_mode != Mode::Sequence || s_live) {
        return false;
    }
    const SeqLogic::Item &it = s_items[0];
    mv = it.shape == SeqLogic::Step || it.shape == SeqLogic::Hold ? it.mv() : 0u;   /* the others move away from where the output is */
    ua = it.ua;
    return true;
}
PA_COLD uint32_t topUa() { return s_mode == Mode::Sequence ? s_seqTopUa : 0u; }

uint32_t stepUa()
{
    IrqLock l;   /* the sequence runs in the ramp interrupt */
    return s_mode == Mode::Sequence && s_live ? s_items[s_run.idx].ua : 0u;
}

PA_COLD void stop()
{
    if (s_mode != Mode::None) {
        finish("output off");
    }
}

PA_COLD void newVoltage()
{
    if (s_mode == Mode::Battery) {
        finish("a voltage was set");
    }
}

/* ---------------------------------------------------------------- battery */

BattLogic::Pack &pack() { return s_pack; }
bool battOn() { return s_mode == Mode::Battery; }
bool battWaits() { return s_mode == Mode::Battery && !s_live; }
PA_COLD void battHold(bool hold) { s_hold = hold; }
bool battHolds() { return s_hold; }

PA_COLD const char *battCharge(uint32_t soc)
{
    if (s_mode != Mode::Battery) {
        s_soc = s_start = soc > 100000000u ? 100000000u : soc;
        s_bst = Batt::Off;
        return nullptr;
    }
    const uint32_t was = s_batt.setUv, top = ceilingUv();
    s_batt.charge(soc);
    s_batt.used   = 0u;   /* counted from the charge set now */
    s_batt.rem    = 0;
    s_batt.lowUs  = 0u;
    s_batt.openUv = s_batt.noLoadUv(s_pack);
    const uint32_t v = s_batt.openUv > s_batt.dropUv ? s_batt.openUv - s_batt.dropUv : 0u;
    s_batt.setUv  = v > top ? top : v;
    if (s_bst == Batt::Empty && soc != 0u) {
        s_bst = Batt::On;
    }
    if (s_live) {
        (void)Setpoints::modeSet(Setpoints::codeUpUv(s_batt.setUv), s_batt.setUv > was);
    } else {
        OutputSeq::keepMv(s_batt.setUv / 1000u);
    }
    return nullptr;
}

PA_COLD const char *battState(Batt want)
{
    if (want == Batt::Off) {
        if (s_mode == Mode::Battery) {
            toFixed("stopped");
        }
        s_bst = Batt::Off;
        return nullptr;
    }
    if (s_mode == Mode::Battery) {
        if (s_bst == Batt::Empty) {
            return "battery empty";
        }
        s_bst = want;
        return nullptr;
    }
    if (want == Batt::Paused) {
        return "battery off";
    }
    if (const char *no = mayStart()) {
        return no;
    }
    if (!s_pack.curve) {
        return "set the curve first";
    }
    s_batt.start(s_pack, s_soc);
    if (s_batt.left == 0u || s_batt.setUv < s_pack.cutUv) {
        return "battery empty";
    }
    if (s_batt.setUv > OutputSeq::maxMv() * 1000u || s_batt.setUv > CFG_BATT_MAX_UV) {
        return "over the voltage ceiling";
    }
    if (s_batt.setUv > Ovp::limitMv() * 1000u) {
        return "over the over-voltage limit";
    }
    if (!Acq::owns() && !Acq::start()) {
        return "ADC down";
    }
    if (OutputSeq::state() != OutputSeq::St::On) {
        OutputSeq::keepMv(s_batt.setUv / 1000u);
    }
    s_start = s_soc;
    s_mode  = Mode::Battery;
    s_bst   = Batt::On;
    s_live = false;   /* task() begins it, on this pass if the output is on */
    return nullptr;
}

PA_COLD void battInfo(BattInfo &i, bool take)
{
    const bool on = s_mode == Mode::Battery;
    if (!on && s_pack.curve) {   /* what it would start with */
        const uint64_t used = s_batt.used;
        const uint32_t drop = s_batt.maxDropUv;
        s_batt.start(s_pack, s_soc);
        s_batt.used      = used;
        s_batt.maxDropUv = drop;
    }
    i = {s_bst, on ? s_batt.soc() : s_soc, s_batt.usedUah(), s_batt.openUv, on && s_live ? s_batt.setUv : 0u, s_batt.maxDropUv};
    if (take) {
        s_batt.maxDropUv = on ? s_batt.dropUv : 0u;
    }
}

PA_COLD uint32_t battStart() { return s_start; }

/* ---------------------------------------------------------------- sequence */

PA_COLD const char *seqClear()
{
    if (s_mode == Mode::Sequence) {
        return "sequence on";
    }
    s_nItems = 0u;
    s_seqTopMv = s_seqTopUa = 0u;
    s_seqStops = false;
    s_reps     = 1u;
    return nullptr;
}

PA_COLD const char *seqAdd(const SeqStep &s)
{
    if (s_mode == Mode::Sequence) {
        return "sequence on";
    }
    if (s_nItems >= CFG_SEQ_STEPS) {
        return "256 steps at most";
    }
    const uint32_t  mv = (s.uv + 500u) / 1000u;
    SeqLogic::Item &it = s_items[s_nItems++];
    it.shape  = s.shape;
    it.setMv(mv);
    it.code   = Setpoints::codeUpMv(mv);   /* as VOLT; worked out here, the interrupt only sends it */
    it.iset   = Setpoints::isetCodeUa(s.ua);
    it.ua     = s.ua;
    it.ramp   = s.ramp;
    it.hold   = s.hold;
    it.stopUa = s.stopUa;
    s_seqTopMv = mv > s_seqTopMv ? mv : s_seqTopMv;
    s_seqTopUa = s.ua > s_seqTopUa ? s.ua : s_seqTopUa;
    s_seqStops = s_seqStops || s.stopUa != 0u;
    return nullptr;
}

PA_COLD bool seqGet(uint16_t n, SeqStep &s)
{
    if (n >= s_nItems) {
        return false;
    }
    const SeqLogic::Item &it = s_items[n];
    s = {(uint8_t)it.shape, it.mv() * 1000u, it.ua, it.ramp, it.hold, it.stopUa};
    return true;
}

PA_COLD uint32_t seqRepeats() { return s_reps; }
PA_COLD const char *seqRepeat(uint32_t n)
{
    if (s_mode == Mode::Sequence) {
        return "sequence on";
    }
    s_reps = n;
    return nullptr;
}

PA_COLD const char *seqRun(bool on)
{
    if (!on) {
        if (s_mode == Mode::Sequence) {
            if (!s_live && s_fromOff && OutputSeq::state() != OutputSeq::St::Off) {
                OutputSeq::off();   /* still coming on: never on to the set voltage instead */
            }
            toFixed("stopped");
        }
        return nullptr;
    }
    if (s_mode == Mode::Sequence) {
        return nullptr;
    }
    if (const char *no = mayStart()) {
        return no;
    }
    if (s_nItems == 0u) {
        return "no steps";
    }
    if (s_seqTopMv > OutputSeq::maxMv()) {
        return "a step is over the voltage ceiling";
    }
    if (s_seqTopUa > OutputSeq::maxUa()) {
        return "a step is over the current ceiling";
    }
    if (s_seqTopMv > Ovp::limitMv()) {
        return "a step is over the over-voltage limit";
    }
    if (s_seqStops && !Acq::owns() && !Acq::start()) {
        return "ADC down";
    }
    s_userMv  = OutputSeq::mv();
    s_fromOff = OutputSeq::state() == OutputSeq::St::Off;
    s_mode    = Mode::Sequence;
    s_live    = false;
    s_seqDone = false;
    s_run     = SeqLogic::Run{};
    return nullptr;
}

PA_COLD void seqInfo(SeqInfo &i)
{
    IrqLock l;   /* the sequence runs in the ramp interrupt */
    const bool on = s_mode == Mode::Sequence;
    i.state = !on ? 0u : s_live ? 1u : 2u;
    i.steps = s_nItems;
    i.step  = on && s_live ? (uint16_t)(s_run.idx + 1u) : (uint16_t)0u;
    i.rep   = on && s_live ? s_run.rep + 1u : 0u;
    i.sec   = on ? s_run.sec : 0u;
    i.sub   = on ? s_run.sub : 0u;
}

}  // namespace SourceMode
