#include "board/OutCurrent.h"

#include "board/Acq.h"
#include "board/Adc51701.h"
#include "board/Protect.h"
#include "system/Arduino_h417.h"

#include "board_config.h"

namespace {

bool     s_reqOpen;
uint32_t s_reqUs;
bool     s_have;
uint32_t s_ma;
uint32_t s_ms;

void onSample(bool ok, uint8_t, uint16_t code, void *)
{
    s_reqOpen = false;
    if (!ok) {
        return;   /* no update: the reading ages out, and the guard refuses */
    }
    const uint32_t uv = Adc51701::uvOf(code);
    s_ma   = uv > CFG_INA_REF_UV ? (uv - CFG_INA_REF_UV) / CFG_SHUNT_20MR_UV_PER_MA : 0u;
    s_ms   = millis();
    s_have = true;
    Protect::foldSample(micros(), s_ma);   /* F21: the guard uses this same reading */
}

}  // namespace

void OutCurrent::task()
{
    if (Acq::running()) {
        /* S12: from the stream, every range. No sample since the last pass: no update, the reading ages out. */
        const uint32_t period = Protect::foldArmed() ? CFG_ILIM_SAMPLE_US : CFG_IOUT_PERIOD_MS * 1000u;
        int32_t        ua;
        if ((uint32_t)(micros() - s_reqUs) < period || !Acq::takeCurrent(ua)) {
            return;
        }
        s_reqUs = micros();
        s_ma    = ua > 0 ? ((uint32_t)ua + 500u) / 1000u : 0u;
        s_ms    = millis();
        s_have  = true;
        Protect::foldSample(s_reqUs, s_ma);
        return;
    }
    if (s_reqOpen || !Adc51701::up() || Adc51701::busy() ||
        (uint32_t)(micros() - s_reqUs) < (Protect::foldArmed() ? CFG_ILIM_SAMPLE_US : CFG_IOUT_PERIOD_MS * 1000u)) {
        return;
    }
    if (Adc51701::read(CFG_ADC_CH_SHUNT_20MR, onSample, nullptr)) {
        s_reqOpen = true;
        s_reqUs   = micros();
    }
}

bool OutCurrent::ma(uint32_t &ma, uint32_t maxAgeMs)
{
    if (!s_have || (uint32_t)(millis() - s_ms) > maxAgeMs) {
        return false;
    }
    ma = s_ma;
    return true;
}
