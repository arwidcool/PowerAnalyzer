/*
 * board/ScpiBoard.cpp - see ScpiBoard.h.
 */
#include "system/Ladder.h"
#include "board/ScpiBoard.h"

#include "board/Acq.h"
#include "board/Cal.h"
#include "board/CapLogic.h"
#include "board/CapModel.h"
#include "board/ChargePump.h"
#include "board/LimitMode.h"
#include "board/LoadFix.h"
#include "board/DigIo.h"
#include "board/Logic.h"
#include "board/OutCurrent.h"
#include "board/OutputSeq.h"
#include "board/PanelLink.h"
#include "board/Ovp.h"
#include "board/Protect.h"
#include "board/PumpMon.h"
#include "board/Relay.h"
#include "board/Retain.h"
#include "board/Sense.h"
#include "board/Setpoints.h"
#include "board/Settings.h"
#include "board/SourceEnable.h"
#include "board/VoltTrim.h"
#include "board/CalGuide.h"
#include "board/CurCal.h"
#include "board/ZeroAll.h"
#include "board/ZeroSweep.h"
#include "board/Eth.h"
#include "board/RangeCmp.h"
#include "board/SourceMode.h"
#include "board/Store.h"
#include "board_config.h"
#include "pa_age.h"
#include "board_faults.h"
#include "board_pins.h"
#include "fixmath.h"
#include "net/FwUpdate.h"
#include "net/Scpi.h"
#include "net/WebStore.h"
#include "net/WebUpdate.h"
#include "pa_cold.h"
#include "shared_mailbox.hpp"
#include "system/Arduino_h417.h"
#include "system/Fault.h"
#include "system/Fmt.h"
#include "system/Hal.h"
#include "v5f/PanelUi.h"

namespace {

enum class M : uint8_t { Idle, Wait, Run, Tail, Done };   /* Tail: all samples in, OUT+ 4 ms past the end still to come */

static_assert(CFG_SCPI_APER_MAX_US / 10u * (CFG_ACQ_I_SPS / 100000u) <= 131072u, "code sums under 2^33");

M             s_m = M::Idle;
bool          s_ok, s_over, s_quick;
uint32_t      s_measMs, s_lastMs, s_run, s_cur, s_end, s_frames;
Acq::Sum      s_sum[4];   /* IN0..IN3 */
CapModel::Mark s_cap, s_capEnd;     /* at the start of the aperture */
ScpiDev::Meas s_res;

VoltTrim s_trim;   /* fed by learnUv() */

/* the fast reading with what is known of it: its table, and what a load does to it */
int32_t tabled(uint32_t rawUv)
{
    uint32_t seq;
    return (int32_t)rawUv + Cal::fastFixUv(rawUv) + (OutCurrent::range() == 2u ? LoadFix::uv(rawUv, Fix::div<1000u>(OutCurrent::ua(seq))) : 0);
}

PA_COLD uint32_t fixVolts(uint32_t rawUv)
{
    const int32_t v = tabled(rawUv);
    return v < 0 ? 0u : (uint32_t)s_trim.on(v);
}

PA_COLD void result()
{
    const uint32_t uv = fixVolts(CapModel::outUv(s_sum[CFG_ADC_CH_LDO_VOLT]));
    s_res.uv = ZeroSweep::away() ? 0 : (int32_t)uv - s_trim.drop - Sense::leadUv();   /* at the sense leads; as the panel: the posts are not connected [V] 26.737 */
    bool          floor;
    /* the zero at OUT+ before the fast-reading table: the voltage the live zero is learned at [V] measpoll-1 */
    const int64_t na = CapModel::currentNaWide(s_sum, CapModel::outUv(s_sum[CFG_ADC_CH_LDO_VOLT]), floor);
    const int64_t dut = s_quick ? CapModel::shownNow(na) : CapModel::shown(s_cap, s_capEnd, na);
    s_res.none = dut == CapModel::kNone;
    s_res.na   = s_res.none ? 0 : dut;
    s_res.over = s_over;
}

void measTask()
{
    const uint32_t now = millis();
    if ((uint32_t)(now - s_measMs) > CFG_MEAS_TIMEOUT_MS + CFG_SCPI_APER_MAX_US / 1000u) {
        s_ok = false;
        s_m  = M::Done;
        return;
    }
    if (s_m == M::Tail) {
        if (CapModel::ready(s_cap) & CapModel::ready(s_capEnd)) {
            result();
            s_ok = true;
            s_m  = M::Done;
        }
        return;
    }
    if (s_m == M::Run) {
        (void)CapModel::ready(s_cap);
    }
    Acq::View v;
    Acq::view(v);
    if (!v.on || !Acq::running()) {
        if (!Acq::owns()) {
            (void)Acq::start();
        }
        s_m = M::Wait;
        return;
    }
    if (s_m == M::Wait || v.run != s_run || (int32_t)(s_cur - v.from) < 0) {   /* from now on, unbroken */
        for (Acq::Sum &s : s_sum) {
            s = {0u, 0u};
        }
        s_over = false;
        CapModel::mark(s_cap);
        s_run  = v.run;
        s_cur  = v.done;
        s_end  = s_cur + s_frames;
        s_m    = M::Run;
        return;
    }
    const uint16_t *codes = Acq::codeRing();
    const uint8_t  *flags = Acq::flagRing();
    const uint32_t  left  = s_end - s_cur;
    uint32_t        n     = v.done - s_cur;
    n                     = n > left ? left : n;
    n                     = n > CFG_ACQ_PASS_MAX ? CFG_ACQ_PASS_MAX : n;
    for (; n; n--, s_cur++) {
        const uint32_t i = s_cur % CFG_ACQ_RING;
        const uint8_t  f = flags[i];
        if ((f & 0x30u) || (f & 7u) > CFG_ADC_CH_LDO_VOLT) {
            continue;   /* dropped, blanked, or another reader's channel */
        }
        Acq::Sum &s = s_sum[f & 7u];
        s.n++;
        s.sum += codes[i];
        s_over = s_over || ((f & 7u) != CFG_ADC_CH_LDO_VOLT && codes[i] >= CFG_ACQ_SAT_CODE);
    }
    if (s_cur != s_end) {
        return;
    }
    if (s_sum[3].n == 0u || s_sum[0].n + s_sum[1].n + s_sum[2].n == 0u) {
        s_m = M::Wait;   /* only dropped samples: take the next ones */
        return;
    }
    s_quick = CapModel::quick(s_frames / (CFG_ACQ_SPS / 100000u) * 10u);
    if (!s_quick) {
        CapModel::mark(s_capEnd);
        s_m = M::Tail;
        return;
    }
    result();
    s_ok = true;
    s_m  = M::Done;
}

/* TRIG: what the port is told to do. It starts once the sample stream, its timebase, runs. */
uint8_t  s_trigWant;      /* 0 nothing waits, 1 in, 2 a pulse out */
bool     s_trigOut;       /* TRIG:PORT OUT: every *TRG sends a pulse */
uint32_t s_trigMs;
bool     s_trigFall;
uint32_t s_trigDelay, s_trigWidth = CFG_TRIG_OUT_DEFAULT_US;
enum class Act : uint8_t { None, On, Off, Seq };
enum class When : uint8_t { Bus, On, Off, Limit, Step, Fault };
Act      s_trigAct;       /* what a pulse in does */
When     s_trigWhen;      /* what sends a pulse out by itself */

PA_COLD const char *trigGo()
{
    const uint8_t want = s_trigWant;
    if (!Acq::running()) {
        s_trigWant = msSince(s_trigMs) > CFG_MEAS_TIMEOUT_MS ? 0u : want;
        return nullptr;
    }
    s_trigWant = 0u;
    return want == 1u ? Logic::trigIn(!s_trigFall) : Logic::trigOut(s_trigDelay, s_trigWidth);
}

/* A pulse in: its action. Several in one pass count as one. */
PA_COLD void trigAct()
{
    if (s_trigAct == Act::On) {
        (void)ScpiDev::output(true);
    } else if (s_trigAct == Act::Off) {
        (void)ScpiDev::output(false);
    } else if (s_trigAct == Act::Seq && (SourceMode::sequence() || ScpiDev::set(ScpiDev::Par::SeqState, 1u) == nullptr) && OutputSeq::state() == OutputSeq::St::Off) {
        (void)ScpiDev::output(true);   /* armed, by hand or here: it waits for the output */
    }
}

/* Is it so now? For a step: a number of its own for each */
uint32_t trigIs(When w)
{
    uint32_t v[5];
    switch (w) {
    case When::On:    return OutputSeq::state() != OutputSeq::St::Off;
    case When::Off:   return OutputSeq::state() == OutputSeq::St::Off;
    case When::Limit: return LimitMode::state() != LimitMode::State::None;
    case When::Fault: return Fault::live() != 0u;
    case When::Step:  ScpiDev::seq(v); return v[0] != 0u ? v[2] << 16 | v[1] : 0u;
    default:          return 0u;
    }
}
uint32_t s_trigWas;

PA_COLD void trigPrime(When w)
{
    s_trigWas  = trigIs(w);   /* what is so already sends nothing */
    s_trigWhen = w;
}

/* Every main-loop pass */
void trigWatch()
{
    static uint32_t in;
    const uint32_t  n = Logic::pulses();
    if (n != in) {
        in = n;
        trigAct();
    }
    if (s_trigWhen == When::Bus) {
        return;
    }
    const uint32_t now = trigIs(s_trigWhen), was = s_trigWas;
    s_trigWas = now;
    if (s_trigOut && now != 0u && now != was) {
        (void)ScpiDev::trigger();   /* one still running: this one is left out */
    }
}

/* SYST:TIME: the panel holds the clock and answers later; until then the time just set counts */
uint32_t s_clock, s_clockMs;
bool     s_clockSet;

/* SYST:REB and SYST:FACT */
enum class Fact : uint8_t { Off, Want, Settings, Panel, Ui };
Fact        s_fact;
const char *s_factWhy;
bool        s_reboot;
uint32_t    s_rebootMs;
bool        s_down;       /* POWER pressed: the panel waits for our answer */

PA_COLD void startAgain()   /* only while one of the two is under way */
{
    switch (s_fact) {
    case Fact::Want:
        s_fact = Settings::factory() ? Fact::Settings : Fact::Want;   /* once the memory is free */
        return;
    case Fact::Settings:
        if (Store::busy()) {
            return;
        }
        if (Settings::failed()) {
            s_factWhy = "settings not saved";
            s_fact    = Fact::Off;
            return;
        }
        PanelLink::factory();
        s_fact = Fact::Panel;
        return;
    case Fact::Panel:
        if (PanelLink::saving() || Store::busy()) {
            return;
        }
        if (!PanelLink::saved()) {
            s_factWhy = "panel settings not saved";
            s_fact    = Fact::Off;
            return;
        }
        s_fact = PanelUi::factory() ? Fact::Ui : Fact::Panel;
        return;
    case Fact::Ui:
        if (PanelUi::saving() || Store::busy()) {
            return;
        }
        s_fact = Fact::Off;
        if (!PanelUi::saved()) {
            s_factWhy = "panel settings not saved";
            return;
        }
        s_reboot   = true;
        s_rebootMs = millis();
        return;
    default:
        break;
    }
    if (!s_reboot && !s_down) {
        return;
    }
    if (OutputSeq::state() != OutputSeq::St::Off || SourceEnable::cosOn()) {   /* the console or the panel turned it on */
        SourceMode::stop();
        OutputSeq::off();
    }
    const uint32_t t = msSince(s_rebootMs);
    PanelUi::flush();
    if (s_down && !s_reboot) {   /* output off, all saved: the panel may cut the power */
        if (OutputSeq::state() == OutputSeq::St::Off && !SourceEnable::cosOn() && !Store::busy() && !PanelUi::saving() && !PanelLink::saving()) {
            s_down = false;
            PanelLink::goingDown();
        } else if (t >= CFG_RESTART_MAX_MS) {
            s_down = false;
        }
        return;
    }
    if (t >= CFG_RESTART_MS && ((!Store::busy() && !PanelUi::saving() && !PanelLink::saving()) || t >= CFG_RESTART_MAX_MS)) {
        Hal::reboot();
    }
}

PA_COLD const char *noRestart()
{
    return FwUpdate::holds() != nullptr ? "firmware update running"
           : PanelLink::updating() ? "panel update running"
           : WebUpdate::staging() || WebStore::holder() == WebStore::kUpdWho ? "web update running" : nullptr;
}

PA_COLD const char *modeName() { return SourceMode::sequence() ? "sequence on" : "battery on"; }

}  // namespace

namespace ScpiBoard {

PA_COLD void begin() { Retain::fitBack(Retain::kFast, s_trim.fit); }

PA_COLD void tableNew()
{
    s_trim = VoltTrim{};
    Retain::fitForget(Retain::kFast);
}

PA_COLD int32_t fixAt(uint32_t uv) { return (int32_t)fixVolts(uv) - (int32_t)uv; }

PA_COLD bool    outMoved() { return Sense::remote() ? s_trim.moved || s_trim.n == 0u : s_trim.hi - s_trim.lo > CFG_SENSE_SAG_MV * 1000; }
PA_COLD int32_t outSpan() { return s_trim.n == 0u ? INT32_MAX : s_trim.hi - s_trim.lo; }
PA_COLD int32_t dropUv() { return s_trim.drop; }
PA_COLD bool    dropFits() { return s_trim.fits; }
PA_COLD void    dropMoved(int32_t uv) { s_trim.moveDrop(uv); }

PA_COLD int32_t fixMiss()
{
    const int32_t m = s_trim.miss;
    return m > CFG_FAST_DRIFT_MISS_UV || m < -CFG_FAST_DRIFT_MISS_UV ? m : 0;
}

/* Every capacitor step: the mean of every fast sample in it. */
void learnUv(uint32_t rawUv)
{
    int32_t    slow = 0;
    uint32_t   m = 0u, e = 0u;
    const bool have = Sense::slowUv(slow, m, e);
    const int32_t v = tabled(rawUv);
    if (CalGuide::g_see) {
        CalGuide::seeUv(v);
    }
    if (s_trim.step(v - Sense::leadUv(), (int32_t)(Setpoints::goalMv() * 1000u), have, slow, m, e, Sense::remote())) {
        Retain::fitKeep(Retain::kFast, s_trim.fit);
    }
}

/* Every capacitor step, for the stream's header: the app must read the volts MEAS answers. */
int32_t addUv(uint32_t rawUv)
{
    return s_trim.on(tabled(rawUv)) - s_trim.drop - Sense::leadUv() - (int32_t)rawUv;   /* at the sense leads */
}

PA_COLD int32_t shownUv(uint32_t rawUv)
{
    if (ZeroSweep::away()) {
        return 0;   /* the posts are not connected */
    }
    const int32_t v = (int32_t)rawUv + addUv(rawUv);
    return v < 0 && !Sense::remote() ? 0 : v;
}

void task()
{
    OutputSeq::task();
    if (s_reboot || s_down || s_fact != Fact::Off) {
        startAgain();
    }
    if (s_trigWant != 0u) {
        (void)trigGo();
    }
    trigWatch();
    if (s_m == M::Wait || s_m == M::Run || s_m == M::Tail) {
        measTask();
        s_lastMs = millis();
    }
}

}  // namespace ScpiBoard

namespace ScpiDev {

PA_COLD void idn(char *d, size_t n)
{
    uint32_t u[3];
    Hal::uid(u);
    Fmt::format(d, n, "PowerAnalyzer,SMU %s,%08lX%08lX,%s", Board::kHwRev, (unsigned long)u[1], (unsigned long)u[0],
                Board::kFwVersion);
}

PA_COLD const char *setVolt(uint32_t uv) { return CurCal::busy() ? "calibrating" : OutputSeq::setMv((uv + 500u) / 1000u); }
PA_COLD const char *setCurr(uint32_t ua) { return CurCal::busy() ? "calibrating" : OutputSeq::setUa(ua); }
PA_COLD const char *setOvp(uint32_t uv)
{
    return Ovp::setLimit((uv + 500u) / 1000u) ? nullptr : "limit out of range";
}
PA_COLD const char *setSense(bool on) { return Sense::enable(on) ? nullptr : "ADS1115 down"; }

PA_COLD const char *setRange(uint8_t r)
{
    static const ChargePump::Range kR[4] = {ChargePump::Range::Auto, ChargePump::Range::Low, ChargePump::Range::Mid,
                                            ChargePump::Range::High};
    if ((r == 1u || r == 2u) && Relay::k1Closed()) {   /* the load would go through this range's shunt */
        uint32_t ma;
        if (!OutCurrent::avgMa(ma, CFG_RELAY_SAMPLE_MAX_MS)) {
            return "no current reading";
        }
        if (ma > (r == 1u ? CFG_SCPI_RANGE_LOW_UA : CFG_SCPI_RANGE_MID_UA) / 1000u + 1u) {
            return "current too high for this range";
        }
    }
    RangeCmp::leftClear();
    ChargePump::range(kR[r & 3u]);
    return nullptr;
}

PA_COLD const char *setHide(uint32_t us)
{
    return Settings::setHide((uint8_t)((us + 9999u) / 10000u)) ? nullptr : kBusy;
}

PA_COLD uint32_t hideUs() { return Settings::get().hide * 10000u; }

PA_COLD const char *discharge(bool on)
{
    if (!on) {
        Relay::dischargeOff();
        return nullptr;
    }
    return OutputSeq::state() != OutputSeq::St::Off ? "output on" : Relay::dischargeOn();
}

PA_COLD const char *acq(bool on)
{
    if (!on && SourceMode::needsAcq()) {
        return modeName();   /* they count every sample */
    }
    if (!on) {
        Acq::stop();
        return nullptr;
    }
    return Acq::owns() || Acq::start() ? nullptr : "ADC down";
}

PA_COLD const char *output(bool on)
{
    if (CurCal::busy()) {   /* off ends it */
        if (on) {
            return "calibrating";
        }
        CurCal::stop();
        return nullptr;
    }
    if (on) {
        return s_reboot || s_fact != Fact::Off ? "restarting" : OutputSeq::on();
    }
    if (SourceMode::sequence()) {
        SourceMode::stop();
    }
    OutputSeq::offSeen();
    return nullptr;
}

PA_COLD void reset()
{
    CurCal::stop();   /* first: it puts back what was set before it */
    SourceMode::stop();
    OutputSeq::off();
    OutputSeq::forget();
    Protect::overCurrent(CFG_ISET_MAX_MA, CFG_OCP_DELAY_US);
    Protect::fold(true);
    LimitMode::set(LimitLogic::unpack(0u));
    (void)Protect::powerMw(CFG_LDO_P_MAX_MW);
    ChargePump::range(ChargePump::Range::Auto);
    (void)Sense::enable(false);
    (void)Ovp::setLimit(CFG_OVP_DEFAULT_MV);
    Relay::dischargeOff();
    s_trigAct   = Act::None;
    s_trigWhen  = When::Bus;
    s_trigOut   = false;
    s_trigWant  = 0u;
    s_trigFall  = false;
    s_trigDelay = 0u;
    s_trigWidth = CFG_TRIG_OUT_DEFAULT_US;
    Logic::trigOff();
    Logic::listen(LogicTap::Bus::Off);
    DigIo::off();
}

PA_COLD uint8_t checksFailed()
{
    uint8_t n = 0u;
    for (uint8_t i = 0u; i < Ladder::kStepCount; i++) {
        n = (uint8_t)(n + (Ladder::status(Ladder::kSteps[i].rung) == Ladder::FAIL ? 1u : 0u));
    }
    return n;
}

PA_COLD uint8_t     digLevels() { return Logic::read(); }
PA_COLD uint8_t     digListen() { return (uint8_t)Logic::listening(); }
PA_COLD void        setDigListen(uint8_t bus) { Logic::listen((LogicTap::Bus)(bus & 3u)); }

uint32_t volt() { return OutputSeq::mv() * 1000u; }
uint32_t curr() { return OutputSeq::ua(); }
uint32_t ovp() { return Ovp::limitMv() * 1000u; }
bool     sense() { return Sense::on(); }
PA_COLD bool     discharging() { return Relay::discharging(); }

uint8_t rangeSet()
{
    switch (ChargePump::asked()) {
    case ChargePump::Range::Low:  return 1u;
    case ChargePump::Range::Mid:  return 2u;
    case ChargePump::Range::High: return 3u;
    default:                      return 0u;
    }
}

PA_COLD uint8_t rangeNow()
{
    if (ZeroSweep::running() || CurCal::busy()) {   /* their ranges are not the user's */
        return rangeSet() != 0u ? rangeSet() : 1u;
    }
    return (uint8_t)(OutCurrent::range() + 1u);
}
PA_COLD const char *curCal() { return s_reboot ? "restarting" : PanelUi::sweeping() ? "sweep running" : CurCal::start(); }
PA_COLD void curCalStop() { CurCal::stop(); }
PA_COLD void curCalNow(CurCalNow &c)
{
    CurCal::Now n;
    CurCal::now(n);
    c.st    = (uint8_t)n.st;
    c.pct   = n.pct;
    c.part  = n.part;
    c.leftS = n.leftS;
    for (uint8_t r = 0u; r < 3u; r++) {
        c.na[r] = n.offNa[r];
    }
    c.na[3] = n.loadNa;
    c.upS   = millis() / 1000u;
}
PA_COLD uint8_t rangeState() { return RangeCmp::over() != 0u ? 1u : RangeCmp::left() != 0u ? (uint8_t)(RangeCmp::left() + 1u) : 0u; }
bool    acqOn() { return Acq::owns(); }

Out out()   /* the panel asks every 10 ms */
{
    switch (OutputSeq::state()) {
    case OutputSeq::St::On:  return Out::On;
    case OutputSeq::St::Off: return SourceEnable::cosOn() && Relay::k1Closed() ? Out::On : Out::Off;   /* the console's */
    default:                 return Out::Starting;
    }
}

PA_COLD const char *outWhy() { return OutputSeq::why(); }
PA_COLD bool        settled() { return OutputSeq::settled(); }

PA_COLD bool measStart(uint32_t us)
{
    if (s_m == M::Wait || s_m == M::Run || s_m == M::Tail) {
        return false;
    }
    if (s_m == M::Done && msSince(s_lastMs) < CFG_MEAS_TIMEOUT_MS) {
        return false;   /* another connection has not taken its result yet */
    }
    s_frames = us / 10u * (CFG_ACQ_SPS / 100000u);
    s_frames = s_frames < 8u ? 8u : s_frames;
    s_measMs = s_lastMs = millis();
    s_m                 = M::Wait;
    return true;
}

PA_COLD bool measDone(bool &ok, Meas &m)
{
    if (s_m != M::Done) {
        return false;
    }
    ok  = s_ok;
    m   = s_res;
    s_m = M::Idle;
    return true;
}

PA_HOT uint8_t fault(uint8_t i, const char *&name)
{
    const uint64_t live = Fault::live();
    for (uint8_t c = 0u; c < 64u; c++) {
        if (((live >> c) & 1u) && i-- == 0u) {
            name = Fault::name(c);
            return c;
        }
    }
    name = nullptr;
    return 0u;
}

PA_COLD void clearFaults() { Fault::clearAll(); }

PA_COLD const char *zero(bool full)
{
    if (CurCal::busy()) {
        return "calibrating";
    }
    if (SourceMode::active()) {
        return modeName();
    }
    if (OutputSeq::state() == OutputSeq::St::Off && !Relay::k1Closed()) {
        if (Cal::zeroAsked()) {
            return "zero already running";
        }
        ZeroSweep::yield();
        Cal::autoZero(!full, true);   /* every range, relay open; the result or why not goes to the console */
        return nullptr;
    }
    if (OutputSeq::state() != OutputSeq::St::On || !OutputSeq::settled()) {
        return "output not settled";
    }
    return ZeroAll::start();
}
PA_COLD void zeroOff()
{
    ZeroAll::cancel();
    CapModel::userZeroOff();
}
bool zeroed() { return Cal::refOn(); }

PA_COLD uint8_t zeroSweep()
{
    const uint8_t p = ZeroSweep::percent();
    return p != 0u || !ZeroSweep::running() ? p : 1u;
}
PA_COLD bool zeroing(const char *&why)
{
    why = Cal::zeroWhy();
    return Cal::zeroing() || ZeroAll::busy();
}

PA_COLD void panel(int32_t v[7])
{
    PanelLink::Status s;
    const bool        fresh = PanelLink::status(s);
    v[0] = PanelLink::updating() ? Mbox::kLinkUpdating : PanelLink::up() ? Mbox::kLinkUp : Mbox::kLinkDown;
    v[1] = fresh ? s.inMv : 0;
    v[2] = fresh ? s.outMv : 0;
    v[3] = fresh ? s.fanRpm : 0;
    v[4] = fresh ? s.fanPct : 0;
    v[5] = fresh ? s.ntcDc : CFG_PANEL_NTC_NONE;
    v[6] = fresh ? (s.flags | Mbox::kPanelFresh) : 0;
}

/* One bit each, in this order; tools/monitor/index.html has the names. Pins are read back, not what was asked for. */
PA_COLD uint32_t hardware(uint32_t &vinMv, uint32_t &pumpMv)
{
    const uint8_t pin[] = {PIN_EN_LMR, PIN_PG_LMR, PIN_EN_COS, PIN_RELAY_CTRL, PIN_RELAY_CTRL_FET, PIN_RLY_FET,
                           PIN_MCU_OVERWRITE_MOS, PIN_EN_VREF, PIN_PSU_OK, PIN_PD_OK, PIN_USB_DET};   /* bits 0 to 10 */
    uint32_t b = 0u;
    for (uint8_t i = 0u; i < sizeof(pin); i++) {
        b |= digitalRead(pin[i]) != 0 ? 1ul << i : 0u;
    }
    const uint8_t r    = OutCurrent::range();   /* the bypass FETs follow from the range in force */
    const bool    on[] = {ChargePump::pumpOn(), r >= 1u, r >= 2u, Setpoints::isetArmed(), Protect::powerLimited(),
                          Sense::on(), Sense::remote(), Relay::autoDischarge(), Acq::running(), Sense::open()};      /* bits 11 to 20 */
    for (uint8_t i = 0u; i < sizeof(on); i++) {
        b |= on[i] ? 1ul << (11u + i) : 0u;
    }
    bool sat = false;
    if (!Protect::vinMv(vinMv, CFG_LIVE_MAX_AGE_MS)) {
        vinMv = 0u;
    }
    if (!PumpMon::mv(pumpMv, sat, CFG_LIVE_MAX_AGE_MS)) {
        pumpMv = 0u;
    }
    return b;
}

uint16_t questionable()
{
    const uint64_t live = Fault::live();
    const uint64_t v = 1ull << FAULT_OVP, c = 1ull << FAULT_ILIM_TRIP | 1ull << FAULT_LIMIT_OFF;
    return (uint16_t)((live & v ? 1u : 0u) | (live & c ? 2u : 0u) | (Protect::powerLimited() ? 8u : 0u) | (live & ~(v | c) ? 512u : 0u));
}

/* ---------------------------------------------------------------- the PC app's settings */

const char kBusy[] = "busy";

/* The panel's sweep sets the voltage itself, as a battery or a sequence does: one at a time. */
static PA_COLD_DATA const char kSweep[] = "sweep running";
static PA_COLD bool sweeping()
{
    uint32_t v[4];
    sequence(v);
    return v[0] != 0u;
}

PA_COLD const char *set(Par p, uint32_t v)
{
    BattLogic::Pack &pk = SourceMode::pack();
    switch (p) {
    case Par::BattCap:
    case Par::BattRes:
    case Par::BattCut:
        if (SourceMode::battOn()) {
            return modeName();
        }
        (p == Par::BattCap ? pk.capUah : p == Par::BattRes ? pk.resUohm : pk.cutUv) = v;
        return nullptr;
    case Par::BattSoc:   return SourceMode::battCharge(v);
    case Par::BattSpeed: pk.speed = (uint8_t)v; return nullptr;
    case Par::BattEmpty: SourceMode::battHold(v != 0u); return nullptr;
    case Par::BattState:
        if (v == 1u && sweeping()) {
            return kSweep;
        }
        return SourceMode::battState(v == 0u ? SourceMode::Batt::Off : v == 1u ? SourceMode::Batt::On : SourceMode::Batt::Paused);
    case Par::SeqRepeat: return SourceMode::seqRepeat(v);
    case Par::SeqState:  return v != 0u && sweeping() ? kSweep : SourceMode::seqRun(v != 0u);
    case Par::Relay:     return OutputSeq::setRelay(v == 0u ? OutputSeq::Rel::Auto : v == 1u ? OutputSeq::Rel::Open : OutputSeq::Rel::Closed);
    case Par::ChargeFirst: return Settings::setChargeFirst(v != 0u) ? nullptr : kBusy;
    case Par::DisAuto:   return Settings::setAutoDis(v != 0u) ? nullptr : kBusy;
    case Par::DisTime:   Relay::setDischargeMs(v / 1000u); return nullptr;
    case Par::OverCurr:  Protect::overCurrent(v / 1000u, Protect::overDelayUs()); return nullptr;
    case Par::OverDelay: Protect::overCurrent(Protect::overMa(), v); return nullptr;
    case Par::ShortGuard: Protect::fold(v != 0u); return nullptr;
    case Par::Power:     return Protect::powerMw(v / 1000u) ? nullptr : "out of range";
    case Par::AtLimit:   LimitMode::set({(LimitLogic::Mode)v, LimitMode::get().ms}); return nullptr;
    case Par::LimitDelay: LimitMode::set({LimitMode::get().mode, (uint16_t)((v + 500u) / 1000u)}); return nullptr;
    case Par::MaxVolt:   return OutputSeq::setMaxMv(v / 1000u);
    case Par::MaxCurr:   return OutputSeq::setMaxUa(v);
    case Par::RangeMode: return nullptr;   /* SOFT is the only one (owner 12-27) */
    case Par::Hide:      return setHide(v);
    case Par::RangeParts:
        if (Store::busy()) {
            return kBusy;
        }
        return RangeCmp::parts(v != 0u);
    case Par::RangeLow:
    case Par::RangeMid:
        if (Store::busy()) {
            return kBusy;
        }
        return RangeCmp::limit(p == Par::RangeLow, p == Par::RangeLow ? v : v / 1000u) ? nullptr : "not saved";
    case Par::Backlight:
        if (!PanelLink::up()) {
            return "panel not connected";
        }
        PanelLink::saveBacklight((uint8_t)v);
        return nullptr;
    case Par::StartScreen: return v == 0u ? nullptr : "no graph screen yet";
    case Par::Dhcp:
    case Par::Addr:
    case Par::Mask: {
        uint32_t ip, mask;
        Eth::fixed(ip, mask);
        if (p == Par::Dhcp && v == 0u && ip == 0u) {
            return "no address yet";
        }
        if (p == Par::Mask && Eth::dhcp()) {
            return "turn DHCP off first";
        }
        ip   = p == Par::Dhcp ? (v != 0u ? 0u : ip) : p == Par::Addr ? v : ip;
        mask = p == Par::Mask ? v : mask != 0u ? mask : CFG_LAN_MASK_DEFAULT;
        return Eth::setNet(ip, mask) ? nullptr : kBusy;
    }
    case Par::TrigPort:
        s_trigWant = 0u;
        s_trigOut  = v == 2u;
        Logic::trigOff();
        if (v == 0u) {
            return nullptr;
        }
        if (!Acq::owns()) {
            if (const char *no = acq(true)) {
                return no;
            }
        }
        if (v == 2u) {
            return nullptr;
        }
        s_trigWant = 1u;
        s_trigMs   = millis();
        return trigGo();
    case Par::TrigEdge:
        s_trigFall = v != 0u;
        return Logic::trigMode() == 1u ? Logic::trigIn(!s_trigFall) : nullptr;
    case Par::TrigAct:  s_trigAct = (Act)v; return nullptr;
    case Par::TrigWhen: trigPrime((When)v); return nullptr;
    case Par::Logic: Logic::enable(v != 0u); return nullptr;
    case Par::StartZero: return Settings::setStartZero(v != 0u) ? nullptr : kBusy;
    }
    return nullptr;
}

PA_COLD uint32_t get(Par p)
{
    const BattLogic::Pack &pk = SourceMode::pack();
    uint32_t               ip, mask;
    switch (p) {
    case Par::BattCap:    return pk.capUah;
    case Par::BattRes:    return pk.resUohm;
    case Par::BattCut:    return pk.cutUv;
    case Par::BattSpeed:  return pk.speed;
    case Par::BattEmpty:  return SourceMode::battHolds() ? 1u : 0u;
    case Par::BattSoc:
    case Par::BattState: {
        SourceMode::BattInfo i;
        SourceMode::battInfo(i, false);
        return p == Par::BattSoc ? i.soc : !SourceMode::battOn() ? 0u : i.state == SourceMode::Batt::Paused ? 2u : 1u;
    }
    case Par::SeqRepeat:  return SourceMode::seqRepeats();
    case Par::SeqState:   return SourceMode::sequence() ? 1u : 0u;
    case Par::Relay:      return (uint32_t)OutputSeq::relay();
    case Par::ChargeFirst: return OutputSeq::chargeFirst() ? 1u : 0u;
    case Par::DisAuto:    return Relay::autoDischarge() ? 1u : 0u;
    case Par::DisTime:    return Relay::dischargeMs() * 1000u;
    case Par::OverCurr:   return Protect::overMa() * 1000u;
    case Par::OverDelay:  return Protect::overDelayUs();
    case Par::ShortGuard: return Protect::foldOn() ? 1u : 0u;
    case Par::Power:      return Protect::powerMw() * 1000u;
    case Par::MaxVolt:    return OutputSeq::maxMv() * 1000u;
    case Par::MaxCurr:    return OutputSeq::maxUa();
    case Par::RangeMode:  return 0u;
    case Par::RangeParts: return Settings::newParts() ? 1u : 0u;
    case Par::Hide:       return hideUs();
    case Par::RangeLow:   return RangeCmp::limitNow(true);
    case Par::RangeMid:   return RangeCmp::limitNow(false) * 1000u;
    case Par::Backlight:  return PanelLink::backlight();
    case Par::StartScreen: return 0u;
    case Par::Dhcp:       return Eth::dhcp() ? 1u : 0u;
    case Par::Addr:
    case Par::Mask:
        Eth::fixed(ip, mask);
        return p == Par::Addr ? ip : mask;
    case Par::TrigPort:   return s_trigOut ? 2u : s_trigWant != 0u ? s_trigWant : Logic::trigMode();
    case Par::TrigEdge:   return s_trigFall ? 1u : 0u;
    case Par::TrigAct:    return (uint32_t)s_trigAct;
    case Par::TrigWhen:   return (uint32_t)s_trigWhen;
    case Par::Logic:      return Logic::enabled() ? 1u : 0u;
    case Par::StartZero:  return Settings::startZero() ? 1u : 0u;
    case Par::AtLimit:    return LimitMode::get().mode;
    case Par::LimitDelay: return LimitMode::get().ms * 1000u;
    }
    return 0u;
}

PA_COLD const char *mode()
{
    /* Folded back into a near short the current is far under the limit: the voltage tells. */
    uint32_t   mv;
    const bool low = OutputSeq::settled() && Ovp::outMv(mv, CFG_LIVE_MAX_AGE_MS) && mv + OutputSeq::mv() / 16u + 100u < OutputSeq::mv();
    return out() != Out::On ? "OFF" : low || Sense::limiting() ? "CC" : "CV";
}

PA_COLD const char *limitState()
{
    static PA_COLD_DATA const char *const kS[] = {"NONE", "LIM", "FOLD", "TRIP"};
    return kS[(uint8_t)LimitMode::state()];
}

PA_COLD bool faultLog(uint8_t i, LogLine &l)
{
    Fault::Entry e;
    if (!Fault::logAt(i, e, l.before)) {
        return false;
    }
    l.code  = e.code;
    l.name  = Fault::name(e.code);
    l.ago   = l.before ? 0u : millis() / 1000u - e.t;
    l.value = e.arg;
    return true;
}

/* The two inputs as UsbPd::sourceGate() sees them: PSU_OK from about 15 V at the DC input, PD_OK with USB-C plugged in */
PA_COLD void supply(bool &usb, uint32_t &mv)
{
    usb = digitalRead(PIN_PSU_OK) == 0 && digitalRead(PIN_PD_OK) != 0;
    if (!Protect::vinMv(mv, CFG_LIVE_MAX_AGE_MS)) {
        mv = 0u;
    }
}

PA_COLD void limits(uint32_t &n, uint64_t &us) { OutCurrent::limits(n, us); }

PA_COLD const char *restart()
{
    if (const char *no = noRestart()) {
        return no;
    }
    (void)output(false);
    s_reboot   = true;
    s_rebootMs = millis();
    return nullptr;
}

PA_COLD const char *factory()
{
    if (const char *no = noRestart()) {
        return no;
    }
    (void)output(false);
    s_factWhy = nullptr;
    s_fact    = Fact::Want;
    return nullptr;
}
PA_COLD bool factoryDone(const char *&why)
{
    why = s_factWhy;
    return s_fact == Fact::Off;
}

PA_COLD const char *battCurve(const uint32_t (&uv)[21])
{
    if (SourceMode::battOn()) {
        return modeName();
    }
    BattLogic::Pack &pk = SourceMode::pack();
    static_assert(BattLogic::kPoints == 21u, "SOUR:BATT:CURV");
    for (uint8_t i = 0u; i < 21u; i++) {
        pk.uv[i] = uv[i];
    }
    pk.curve = true;
    return nullptr;
}
PA_COLD void battCurveNow(uint32_t (&uv)[21])
{
    for (uint8_t i = 0u; i < 21u; i++) {
        uv[i] = SourceMode::pack().uv[i];
    }
}
PA_COLD void batt(uint32_t v[6])
{
    SourceMode::BattInfo i;
    SourceMode::battInfo(i, true);
    v[0] = (uint32_t)i.state;
    v[1] = i.soc;
    v[2] = i.usedUah;
    v[3] = i.openUv;
    v[4] = i.setUv;
    v[5] = i.dropUv;
}

PA_COLD const char *seqClear() { return SourceMode::seqClear(); }
PA_COLD const char *seqAdd(const Step &s) { return SourceMode::seqAdd({s.shape, s.uv, s.ua, s.ramp, s.hold, s.stopUa}); }
PA_COLD bool        seqStep(uint32_t n, Step &s)
{
    SourceMode::SeqStep t;
    if (n >= CFG_SEQ_STEPS || !SourceMode::seqGet((uint16_t)n, t)) {
        return false;
    }
    s = {t.shape, t.uv, t.ua, t.ramp, t.hold, t.stopUa};
    return true;
}
PA_COLD void seq(uint32_t v[5])
{
    SourceMode::SeqInfo i;
    SourceMode::seqInfo(i);
    v[0] = i.state;
    v[1] = i.step;
    v[2] = i.rep;
    v[3] = i.sec;
    v[4] = i.sub;
}

PA_COLD uint32_t rangeTimeNs() { return RangeCmp::worstNs(); }

PA_COLD void cal(CalNow &c)
{
    Cal::Guide g;
    Cal::guide(g);
    c = {g.state, g.point, g.item, g.micro, g.unsaved, g.date, g.zeros};
}
PA_COLD const char *calPoint(uint8_t item, uint8_t n)
{
    if (SourceMode::active() || CurCal::busy()) {
        return CurCal::busy() ? "calibrating" : modeName();
    }
    return out() != Out::On ? "turn the output on first" : Cal::guidePoint(item, n);
}
PA_COLD const char *calValue(uint8_t item, uint8_t n, uint32_t v)
{
    Cal::Guide g;
    Cal::guide(g);
    const char *name = Cal::guideItem(item);
    return g.state != 2u || g.item != name || g.point != n ? "take this point first" : Cal::guideValue(v);
}
PA_COLD uint32_t calDate()   /* yyyymmdd, 0 without a clock */
{
    uint32_t t = 0u, date = 0u;
    if (clock(t)) {   /* yyyymmdd */
        uint32_t y, m, d;
        Scpi::dateOf(t / 86400u, y, m, d);
        date = y * 10000u + m * 100u + d;
    }
    return date;
}
PA_COLD const char *calSave() { return CurCal::busy() ? "calibrating" : Cal::guideSave(calDate()); }
PA_COLD const char *calGuideSave() { return CalGuide::save(calDate()); }
PA_COLD const char *calAbort() { return CurCal::busy() ? "calibrating" : Cal::guideAbort(); }

PA_COLD bool clock(uint32_t &epoch)
{
    if (s_clockSet && msSince(s_clockMs) < CFG_CLOCK_SET_MS) {
        epoch = s_clock + msSince(s_clockMs) / 1000u;
        return true;
    }
    s_clockSet = false;
    return PanelLink::epochNow(epoch);
}
PA_COLD const char *setClock(uint32_t epoch)
{
    if (!PanelLink::up()) {
        return "panel not connected";   /* it keeps the time */
    }
    PanelLink::setEpoch(epoch);
    s_clock    = epoch;
    s_clockMs  = millis();
    s_clockSet = true;
    return nullptr;
}

PA_COLD const char *setPulse(uint32_t delayUs, uint32_t widthUs)
{
    s_trigDelay = delayUs;
    s_trigWidth = widthUs;
    return nullptr;
}
PA_COLD const char *trigger()
{
    if (!s_trigOut) {
        return nullptr;
    }
    if (s_trigWant != 0u || Logic::trigMode() == 2u) {
        return "pulse still running";
    }
    if (!Acq::owns()) {
        if (const char *no = acq(true)) {
            return no;
        }
    }
    s_trigWant = 2u;
    s_trigMs   = millis();
    return trigGo();
}
PA_COLD void pulse(uint32_t &delayUs, uint32_t &widthUs)
{
    delayUs = s_trigDelay;
    widthUs = s_trigWidth;
}

PA_COLD uint8_t pulsesIn(uint32_t &run, uint32_t &n, uint32_t (&at)[CFG_TRIG_KEEP])
{
    run = Logic::pulseRun();
    n   = Logic::pulses();
    const uint8_t k = Logic::pulsesKept();
    for (uint8_t i = 0u; i < k; i++) {
        at[i] = Logic::pulseAt(i);
    }
    return k;
}

PA_COLD void link(bool &up, bool &fast, bool &full) { Eth::linkInfo(up, fast, full); }

PA_COLD const char *logicPins(uint8_t &pins)
{
    if (!Logic::enabled()) {
        return "logic port off";
    }
    pins = Logic::read();
    return nullptr;
}

}  // namespace ScpiDev

/* POWER pressed on the panel: output off, save what waits, then the panel is told. During an update it hears nothing and
 * switches off after its own 3 s, as before. */
PA_COLD void ScpiBoard::powerDown()
{
    if (s_reboot || s_fact != Fact::Off || noRestart() != nullptr) {
        return;
    }
    s_down     = true;
    s_rebootMs = millis();
}
