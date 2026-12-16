#include "board/OutCurrent.h"

#include "board/Acq.h"
#include "board/Adc51701.h"
#include "board/Cal.h"
#include "board/ChargePump.h"
#include "board/Ovp.h"
#include "board/RangeCmp.h"
#include "board/Protect.h"
#include "board/Setpoints.h"
#include "system/Arduino_h417.h"

#include "board_config.h"
#include "pa_age.h"

namespace {

bool     s_reqOpen;
uint32_t s_reqUs;
bool     s_have;
uint32_t s_ma;
uint32_t s_ms;
uint32_t s_ua, s_seq;   /* F20: the same reading in uA, stream only */
uint32_t s_avgQ4;   /* running mean over 16 readings, mA x 16 */

uint32_t calUa(Cal::Rng r, int32_t ua);   /* S14, below */

void onSample(bool ok, uint8_t, uint16_t code, void *)
{
    s_reqOpen = false;
    if (!ok) {
        return;   /* no update: the reading ages out, and the guard refuses */
    }
    const uint32_t uv = Adc51701::uvOf(code);
    s_ma   = uv > CFG_INA_REF_UV ? (uv - CFG_INA_REF_UV) / CFG_SHUNT_20MR_UV_PER_MA : 0u;
    s_ma   = (calUa(Cal::High, (int32_t)(s_ma * 1000u)) + 500u) / 1000u;   /* S14: the 20 mR channel is the High line */
    s_ms   = millis();
    s_have = true;
    s_avgQ4 += s_ma - s_avgQ4 / 16u;
    Protect::foldSample(micros(), s_ma);   /* F21: the guard uses this same reading */
}

/* S14: the range the stream is reading (the same choice as Acq::physRange), for the Cal line and zero-load table */
Cal::Rng rangeInForce()
{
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

/* uA of the range channel in force -> uA through the S14 line and zero-load table (identity until a cal is saved) */
uint32_t calUa(Cal::Rng r, int32_t ua)
{
    uint32_t mv = 0u;
    Ovp::outMv(mv, 500u);
    if (r == Cal::High) {
        const int32_t c = Cal::current(r, (int32_t)ua, mv);
        return c > 0 ? (uint32_t)c : 0u;
    }
    const int32_t c = Cal::current(r, (int32_t)ua * 1000, mv);   /* nA */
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
    ma = s_avgQ4 / 16u;
    return true;
}

void OutCurrent::task()
{
    if (Acq::running()) {
        /* S12: from the stream, every range. No sample since the last pass: no update, the reading ages out. */
        const uint32_t period = fastReads() ? CFG_ILIM_SAMPLE_US : CFG_IOUT_PERIOD_MS * 1000u;
        int32_t        ua;
        if ((uint32_t)(micros() - s_reqUs) < period || !Acq::takeCurrent(ua)) {
            return;
        }
        s_reqUs = micros();
        s_ua    = calUa(rangeInForce(), ua);   /* signed: an offset may take a small load under 0 */
        s_seq++;
        s_ma    = (s_ua + 500u) / 1000u;
        s_ms    = millis();
        s_have  = true;
        s_avgQ4 += s_ma - s_avgQ4 / 16u;
        Protect::foldSample(s_reqUs, s_ma);
        return;
    }
    if (s_reqOpen || !Adc51701::up() || Adc51701::busy() ||
        (uint32_t)(micros() - s_reqUs) < (fastReads() ? CFG_ILIM_SAMPLE_US : CFG_IOUT_PERIOD_MS * 1000u)) {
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
