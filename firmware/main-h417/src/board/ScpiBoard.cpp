/*
 * board/ScpiBoard.cpp - see ScpiBoard.h.
 */
#include "board/ScpiBoard.h"

#include "board/Acq.h"
#include "board/Cal.h"
#include "board/CapLogic.h"
#include "board/CapModel.h"
#include "board/ChargePump.h"
#include "board/OutCurrent.h"
#include "board/OutputSeq.h"
#include "board/PanelLink.h"
#include "board/Ovp.h"
#include "board/Protect.h"
#include "board/PumpMon.h"
#include "board/Relay.h"
#include "board/Sense.h"
#include "board/Setpoints.h"
#include "board/SourceEnable.h"
#include "board_config.h"
#include "pa_age.h"
#include "board_faults.h"
#include "board_pins.h"
#include "fixmath.h"
#include "net/Scpi.h"
#include "pa_cold.h"
#include "shared_mailbox.hpp"
#include "system/Arduino_h417.h"
#include "system/Fault.h"
#include "system/Fmt.h"
#include "system/Hal.h"

namespace {

enum class M : uint8_t { Idle, Wait, Run, Done };

static_assert(CFG_SCPI_APER_MAX_US / 10u * (CFG_ACQ_SPS / 100000u) / 2u <= 65536u, "code sums in 32 bits");

M             s_m = M::Idle;
bool          s_mine, s_ok, s_over;
uint32_t      s_measMs, s_lastMs, s_run, s_cur, s_end, s_frames;
Acq::Sum      s_sum[4];   /* IN0..IN3 */
CapModel::Mark s_cap;     /* at the start of the aperture */
ScpiDev::Meas s_res;

/* MEAS volts: the fast ADC's table, then its warm-up drift, learned from the slow ADC that sets the output. The mean of
 * the MEAS readings behind one slow mean against that mean, only while the output stood still. */
PA_COLD uint32_t fixVolts(uint32_t rawUv)
{
    static int32_t  ppm;
    static uint32_t n, means, epoch;
    static int32_t  sum;    /* readings minus the slow mean before them */
    const int32_t   v = (int32_t)rawUv + Cal::fastFixUv(rawUv);
    if (v < 0) {
        return 0u;
    }
    int32_t  slow;
    uint32_t m, e;
    if (!Sense::slowUv(slow, m, e) || e != epoch) {
        epoch = e;
        means = m;
        n     = 0u;
    } else if (m != means) {
        means = m;
        if (n >= 2u && slow > 0) {
            const int32_t d = -sum / (int32_t)n;   /* sum: against this same set voltage */
            const int32_t w = (d + (slow - (int32_t)(Setpoints::goalMv() * 1000u))) * 1000 / (slow / 1000);
            ppm = w > CFG_FAST_DRIFT_PPM ? CFG_FAST_DRIFT_PPM : (w < -CFG_FAST_DRIFT_PPM ? -CFG_FAST_DRIFT_PPM : w);
        }
        n = 0u;
    }
    if (n == 0u) {
        sum = 0;
    }
    const int32_t off = v - (int32_t)(Setpoints::goalMv() * 1000u);
    if (off < 100000 && off > -100000 && n < 1000u) {   /* 1000 x 0.1 V fits */
        sum += off;
        n++;
    }
    return (uint32_t)(v + v / 1000 * ppm / 1000);
}

PA_COLD void result()
{
    const uint32_t uv = fixVolts(CapModel::outUv(s_sum[CFG_ADC_CH_LDO_VOLT]));
    int32_t drop = 0;
    s_res.uv     = (int32_t)uv;
    if (Sense::remote() && Sense::dropMv(drop)) {
        s_res.uv -= drop * 1000;   /* at the sense leads */
    }
    bool          floor;
    /* the zero at OUT+ before the fast-reading table: the voltage the live zero is learned at [V] measpoll-1 */
    const int32_t na = CapModel::currentNa(s_sum, CapModel::outUv(s_sum[CFG_ADC_CH_LDO_VOLT]), floor);
    s_res.na   = CapModel::clean(s_cap, na, floor);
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
    Acq::View v;
    Acq::view(v);
    if (!v.on || !Acq::running()) {
        if (!Acq::owns() && Acq::start()) {
            s_mine = true;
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
    result();
    s_ok = true;
    s_m  = M::Done;
}

}  // namespace

namespace ScpiBoard {

void task()
{
    OutputSeq::task();
    if (s_m == M::Wait || s_m == M::Run) {
        measTask();
        s_lastMs = millis();
    } else if (s_mine && !Cal::zeroing() && msSince(s_lastMs) > CFG_MEAS_KEEP_MS) {
        s_mine = false;
        if (!SourceEnable::cosOn()) {
            Acq::stop();
        }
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

PA_COLD const char *setVolt(uint32_t uv) { return OutputSeq::setMv((uv + 500u) / 1000u); }
PA_COLD const char *setCurr(uint32_t ua) { return OutputSeq::setUa(ua); }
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
    ChargePump::range(kR[r & 3u]);
    return nullptr;
}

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
    s_mine = false;   /* told to: MEAS leaves it alone */
    if (!on) {
        Acq::stop();
        return nullptr;
    }
    return Acq::owns() || Acq::start() ? nullptr : "ADC down";
}

PA_COLD const char *output(bool on)
{
    if (on) {
        return OutputSeq::on();
    }
    OutputSeq::off();
    return nullptr;
}

PA_COLD void reset()
{
    OutputSeq::off();
    OutputSeq::forget();
    ChargePump::range(ChargePump::Range::Auto);
    (void)Sense::enable(false);
    (void)Ovp::setLimit(CFG_OVP_DEFAULT_MV);
    Relay::dischargeOff();
}

PA_COLD uint32_t volt() { return OutputSeq::mv() * 1000u; }
PA_COLD uint32_t curr() { return OutputSeq::ua(); }
PA_COLD uint32_t ovp() { return Ovp::limitMv() * 1000u; }
PA_COLD bool     sense() { return Sense::on(); }
PA_COLD bool     discharging() { return Relay::discharging(); }

PA_COLD uint8_t rangeSet()
{
    switch (ChargePump::rangeNow()) {
    case ChargePump::Range::Low:  return 1u;
    case ChargePump::Range::Mid:  return 2u;
    case ChargePump::Range::High: return 3u;
    default:                      return 0u;
    }
}

PA_COLD uint8_t rangeNow() { return (uint8_t)(OutCurrent::range() + 1u); }
PA_COLD bool    acqOn() { return Acq::owns(); }

PA_COLD Out out()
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
    if (s_m == M::Wait || s_m == M::Run) {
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
                          Sense::on(), Sense::remote(), Relay::autoDischarge(), Acq::running()};      /* bits 11 to 19 */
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

PA_COLD uint16_t questionable()
{
    const uint64_t live = Fault::live();
    const uint64_t v = 1ull << FAULT_OVP, c = 1ull << FAULT_ILIM_TRIP;
    return (uint16_t)((live & v ? 1u : 0u) | (live & c ? 2u : 0u) | (Protect::powerLimited() ? 8u : 0u) | (live & ~(v | c) ? 512u : 0u));
}

}  // namespace ScpiDev
