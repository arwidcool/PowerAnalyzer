/*
 * board/Disturb.cpp - see Disturb.h.
 */
#include "board/Disturb.h"

#include "board/Acq.h"
#include "board/DisturbLogic.h"
#include "board_config.h"
#include "board_faults.h"
#include "pa_cold.h"
#include "system/Debug.h"

namespace {

DisturbLogic::Logic s_l;

PA_COLD void tell(DisturbLogic::Event e)
{
    if (e == DisturbLogic::Event::Gone) {
        Fault::clear(FAULT_DISTURBED);
        Debug::line("READ ", "reading normal again");
        return;
    }
    Fault::raise(FAULT_DISTURBED, (uint16_t)DisturbLogic::rmsUv(s_l.lastSp, s_l.lastN), faultRuntimeSeverity(FAULT_DISTURBED));
    Debug::line("READ ", faultRuntimeName(FAULT_DISTURBED));
}

PA_COLD void cmdDisturb(uint8_t, char **)
{
    Debug::printf("  %s, OUT+ pin %lu uV rms in the last %lu samples, limit %u\r\n", s_l.on ? "DISTURBED" : "normal",
                  (unsigned long)DisturbLogic::rmsUv(s_l.lastSp, s_l.lastN), (unsigned long)s_l.lastN, (unsigned)CFG_DISTURB_OUT_UV);
}

}  // namespace

namespace Disturb {

void task()
{
    DisturbLogic::Totals o, v, m1, m2;
    Acq::totals(CFG_ADC_CH_LDO_VOLT, o.n, o.sum, o.sum2);
    Acq::totals(CFG_ADC_CH_PSU, v.n, v.sum, v.sum2);
    Acq::totals(CFG_ADC_CH_INA_MID, m1.n, m1.sum, m1.sum2);
    Acq::totals(CFG_ADC_CH_INA_HIGH, m2.n, m2.sum, m2.sum2);
    const DisturbLogic::Event e = s_l.step(o, v, m1, m2);
    if (e != DisturbLogic::Event::None || (s_l.on && !Fault::isLive(FAULT_DISTURBED))) {
        tell(e);
    }
}

PA_COLD_DATA const Console::Cmd cmds[] = {
    {"disturb", "disturbed state: 6.8 kHz on every ADC pin", cmdDisturb},
};
const uint8_t kCmdCount = sizeof(cmds) / sizeof(cmds[0]);

}  // namespace Disturb
