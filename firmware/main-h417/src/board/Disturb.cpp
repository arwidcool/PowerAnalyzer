/*
 * board/Disturb.cpp - see Disturb.h.
 */
#include "board/Disturb.h"

#include "board/Acq.h"
#include "board/DisturbLogic.h"
#include "board/I2c4.h"
#include "board/PanelLink.h"
#include "board/Protect.h"
#include "board/SourceEnable.h"
#include "board_config.h"
#include "board_faults.h"
#include "pa_cold.h"
#include "net/FwUpdate.h"
#include "pa_age.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Hal.h"

namespace {

DisturbLogic::Logic s_l;

/* The supply at the start */
enum class Sup : uint8_t { First, Wait, Look, Done };
Sup      s_sup = Sup::First;
uint8_t  s_block;            /* good blocks */
uint8_t  s_again;            /* restarts before this start */
uint16_t s_looks, s_low;
uint32_t s_supMs;

volatile uint32_t *const kTries = reinterpret_cast<volatile uint32_t *>(CFG_SUP_TRIES_ADDR);

PA_COLD void tries(uint32_t n)
{
    kTries[0] = n;
    kTries[1] = ~n;
}

PA_COLD void supplyFirst()
{
    const uint32_t n = kTries[0];
    s_again = n == ~kTries[1] && n <= CFG_SUP_TRIES ? (uint8_t)n : 0u;
    tries(0u);
    PWR->CTLR = (PWR->CTLR & ~(uint32_t)PWR_CTLR_PLS) | CFG_SUP_PVD_LEVEL << 5 | PWR_CTLR_PVDE;
    s_supMs = millis();
    s_sup   = Sup::Wait;
}

/* The end of a block: bad = a restart, if nothing forbids it */
PA_COLD void supplyBlock()
{
    const bool bad = s_low * 10u > s_looks;
    s_supMs = millis();
    if (!bad) {
        s_low = s_looks = 0u;
        if (++s_block >= CFG_SUP_BLOCKS) {
            s_sup = Sup::Done;
            if (s_again != 0u) {
                Debug::printf("\r\n  READ  +3.3V right after %u restarts\r\n", (unsigned)s_again);
            }
        }
        return;
    }
    const FwUpdate::Stage st = FwUpdate::stage();
    if (PanelLink::updating() || FwUpdate::holds() != nullptr || (st != FwUpdate::Stage::Idle && st != FwUpdate::Stage::Done)) {
        s_low = s_looks = 0u;   /* a restart would count against the new firmware: looked at again until the update is over. Left at that,
                                 * the unit stayed disturbed after an update [V] 12-28 */
        return;
    }
    s_sup = Sup::Done;
    if (s_again >= CFG_SUP_TRIES || SourceEnable::cosOn()) {
        Debug::printf("\r\n  READ  +3.3V drops out, %u restarts done\r\n", (unsigned)s_again);   /* the fault follows */
        return;
    }
    if (I2c4::busy()) {   /* never in the middle of an answer: that chip would hold the bus */
        s_sup = Sup::Look;
        return;           /* looked at again after the next block */
    }
    tries(s_again + 1u);
    Hal::reboot();
}

/* Every pass until it is judged. One look a pass, no wait. */
void supply()
{
    if (s_sup == Sup::First) {
        supplyFirst();
        return;
    }
    uint32_t mv = 0u;
    if (!Protect::vinMv(mv, CFG_LIVE_MAX_AGE_MS) || mv < CFG_SUPPLY_LOW_MV) {   /* 5 V of a USB-C plug: +3.3V is short of volts then */
        s_supMs = millis();
        s_block = 0u;
        s_low = s_looks = 0u;
        s_sup = Sup::Wait;
        return;
    }
    if (s_sup == Sup::Wait) {
        if (msSince(s_supMs) >= CFG_SUP_FROM_MS) {
            s_supMs = millis();
            s_sup   = Sup::Look;
        }
        return;
    }
    s_looks++;
    s_low = (uint16_t)(s_low + (PWR->CSR & PWR_CSR_PVDO));
    if (msSince(s_supMs) >= CFG_SUP_BLOCK_MS && s_looks >= CFG_SUP_LOOKS_MIN) {
        supplyBlock();
    }
}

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
    Debug::printf("  +3.3V %s at the start, %u restarts for it, now %s 3 V\r\n", s_sup != Sup::Done ? "not judged" : s_block >= CFG_SUP_BLOCKS ? "good" : "drops out",
                  (unsigned)s_again, (PWR->CSR & PWR_CSR_PVDO) != 0u ? "under" : "over");
}

}  // namespace

namespace Disturb {

void task()
{
    if (s_sup != Sup::Done) {
        supply();
    }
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
