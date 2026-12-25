#include "board/OutCurrent.h"

#include "board/Acq.h"
#include "board/Adc51701.h"
#include "board/Cal.h"
#include "board/CapLogic.h"
#include "board/CapModel.h"
#include "board/ChargePump.h"
#include "board/Ovp.h"
#include "board/RangeCmp.h"
#include "board/Protect.h"
#include "board/ProtectLogic.h"
#include "board/Setpoints.h"
#include "board/SourceEnable.h"
#include "system/Arduino_h417.h"

#include "board_config.h"
#include "pa_age.h"
#include "pa_cold.h"

namespace {

bool     s_reqOpen;
uint32_t s_reqUs;
bool     s_have;
uint32_t s_ma;
uint32_t s_ms;
uint32_t s_ua, s_seq;   /* F20: the same reading in uA, stream only */
ProtectLogic::Mean<CFG_IOUT_AVG_SHIFT>  s_avg;    /* no-load checks */
ProtectLogic::Mean<CFG_IOUT_SHOW_SHIFT> s_show;   /* display, uA */
ProtectLogic::Mean<CFG_IOUT_SHOW_SHIFT> s_showNa; /* display, nA, low and mid */
bool s_fine;   /* s_showNa is the one to show */
uint32_t s_lastUs;

ProtectLogic::LimitCount s_limits;

uint32_t calUa(Cal::Rng r, int32_t ua);   /* S14, below */

/* One reading, the moment it is there: kept, averaged, and checked by the short guard. */
void take(uint32_t ua)
{
    const uint32_t now = micros(), dt = now - s_lastUs;
    s_lastUs = now;
    s_ua     = ua;
    s_ma     = (ua + 500u) / 1000u;
    s_ms     = millis();
    s_have   = true;
    s_avg.add((int32_t)ua, dt);
    const uint32_t lim = Setpoints::limitMa();   /* the rule of Sense::limiting(), on every reading */
    s_limits.sample(s_ma != 0u && s_ma + lim / CFG_VTRIM_CC_DIV >= lim && SourceEnable::cosOn(), dt);
    const int32_t dut = CapModel::cleanNow(ua > 2100000u ? 2100000000 : (int32_t)ua * 1000);
    if (dut != CapModel::kNone) {   /* a setpoint move: no DUT current in it */
        s_show.add(dut / 1000 + (ua > 2100000u ? (int32_t)ua - 2100000 : 0), dt);
    }   /* the DUT alone, as s_showNa */
    Protect::foldSample(now, ua);
}

void onSample(bool ok, uint8_t, uint16_t code, void *)
{
    s_reqOpen = false;
    if (!ok) {
        return;   /* no update: the reading ages out, and the guard refuses */
    }
    const uint32_t uv = Adc51701::uvOf(code);
    const uint32_t ma = uv > CFG_INA_REF_UV ? (uv - CFG_INA_REF_UV) / CFG_SHUNT_20MR_UV_PER_MA : 0u;
    take(calUa(Cal::High, (int32_t)(ma * 1000u)));   /* S14: the 20 mR channel is the High line */
}

/* S14: the range the stream is reading, for the Cal line and zero-load table. No stream: what the pins ask for. */
Cal::Rng rangeInForce()
{
    uint8_t read;
    if (Acq::rangeRead(read)) {
        return (Cal::Rng)read;
    }
    if (!ChargePump::pumpOn()) {
        return Cal::Low;
    }
    switch (ChargePump::rangeNow()) {
    case ChargePump::Range::High: return Cal::High;
    case ChargePump::Range::Mid:  return Cal::Mid;
    case ChargePump::Range::Low:  return Cal::Low;
    default:                      break;
    }
    switch (ChargePump::holdNow()) {
    case ChargePump::Hold::Mid:
    case ChargePump::Hold::Fine:
    case ChargePump::Hold::Step: return Cal::Mid;
    case ChargePump::Hold::Top:
    case ChargePump::Hold::High: return Cal::High;
    case ChargePump::Hold::Low:  return Cal::Low;
    default:                     break;
    }
    const RangeCmp::Range r = RangeCmp::decided();
    return r == RangeCmp::Range::Low ? Cal::Low : (r == RangeCmp::Range::Mid ? Cal::Mid : Cal::High);
}

/* OUT+ for the zero, uV: the voltage it was learned at [V] ztog-1 */
uint32_t zeroUv()
{
    uint32_t uv = 0u;
    if (!CapModel::outUvNow(uv)) {
        uint32_t mv = 0u;
        Ovp::outMv(mv, 500u);
        uv = mv * 1000u;
    }
    return uv;
}

/* uA of the range channel in force -> uA through the S14 line and zero-load table (identity until a cal is saved) */
uint32_t calUa(Cal::Rng r, int32_t ua)
{
    const uint32_t uv = zeroUv();
    if (r == Cal::High) {
        const int32_t c = Cal::currentUv(r, (int32_t)ua, uv);
        return c > 0 ? (uint32_t)c : 0u;
    }
    const int32_t c = Cal::currentUv(r, (int32_t)ua * 1000, uv);   /* nA */
    return c > 0 ? ((uint32_t)c + 500u) / 1000u : 0u;
}

bool fastReads() { return Protect::foldArmed() || Setpoints::rising(); }

}  // namespace

uint32_t OutCurrent::ua(uint32_t &seq)
{
    seq = s_seq;
    return s_ua;
}

uint8_t OutCurrent::range() { return (uint8_t)rangeInForce(); }
bool OutCurrent::inLow() { return rangeInForce() == Cal::Low; }

bool OutCurrent::avgMa(uint32_t &ma, uint32_t maxAgeMs)
{
    if (!s_have || msSince(s_ms) > maxAgeMs) {
        return false;
    }
    ma = (s_avg.ua() + 500u) / 1000u;
    return true;
}

bool OutCurrent::showUa(uint32_t &ua, uint16_t &nano, uint32_t maxAgeMs)
{
    if (!s_have || msSince(s_ms) > maxAgeMs) {
        return false;
    }
    const uint32_t na = s_showNa.ua();
    ua   = s_fine ? na / 1000u : s_show.ua();
    nano = s_fine ? (uint16_t)(na % 1000u) : 0u;
    return true;
}

PA_COLD void OutCurrent::limits(uint32_t &n, uint64_t &us)
{
    n  = s_limits.n();
    us = s_limits.us();
}

void OutCurrent::task()
{
    if (Acq::running()) {
        int32_t ua, na;   /* the stream, every range: the mean of all samples since the last pass */
        if (Acq::takeCurrent(ua, na)) {
            s_seq++;
            const Cal::Rng r = rangeInForce();
            if (r == Cal::High) {
                s_fine = false;
                take(calUa(r, ua));
                return;
            }
            /* low and mid: in nA all the way; signed: an offset may take a small load under 0 */
            const int32_t c = Cal::currentUv(r, na, zeroUv());
            if (!s_fine) {
                s_showNa.have = false;   /* from high: start at this reading */
            }
            s_fine = true;
            const int32_t dut = CapModel::cleanNow(c);
            if (dut != CapModel::kNone) {
                s_showNa.add(dut, micros() - s_lastUs);
            }
            take(c > 0 ? ((uint32_t)c + 500u) / 1000u : 0u);
        }
        return;
    }
    if (s_reqOpen || !Adc51701::up() || Adc51701::busy() ||
        usSince(s_reqUs) < (fastReads() ? CFG_ILIM_SAMPLE_US : CFG_IOUT_PERIOD_MS * 1000u)) {
        return;
    }
    if (Adc51701::read(CFG_ADC_CH_SHUNT_20MR, onSample, nullptr)) {
        s_reqOpen = true;
        s_reqUs   = micros();
    }
}

bool OutCurrent::ma(uint32_t &ma, uint32_t maxAgeMs)
{
    if (!s_have || msSince(s_ms) > maxAgeMs) {
        return false;
    }
    ma = s_ma;
    return true;
}
