#include "board/RailMon.h"
#include "system/Fmt.h"

#include "board/PanelLink.h"
#include "board/Protect.h"
#include "board/PumpMon.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Fault.h"

#include "fixmath.h"
#include "board_config.h"
#include "pa_age.h"
#include "board_faults.h"
#include "board_pins.h"
#include "pa_cold.h"

namespace {

enum class St : uint8_t { Off, Stab, RstCal, Cal, Idle, Conv, Down };

St          s_st = St::Off;
uint32_t    s_t0Us;
uint32_t    s_codeMs;
uint16_t    s_code;
uint32_t    s_mv;
bool        s_have;
uint32_t    s_convs;
uint32_t    s_timeouts;
uint32_t    s_badMs;
bool        s_bad;
bool        s_raised;

void start()
{
    ADC2->STATR  = ~(uint32_t)ADC_EOC;
    ADC2->CTLR2 |= ADC_SWSTART;
    s_t0Us       = micros();
    s_st         = St::Conv;
}

void crossCheck(uint32_t now)
{
    uint32_t tpc;
    if (!s_have || !Protect::vinMv(tpc, CFG_SUPPLY_MAX_AGE_MS) || tpc < CFG_RAILS_XCHECK_MIN_MV ||
        (uint32_t)(now - s_codeMs) > CFG_RAILS_MAX_AGE_MS) {
        s_bad = false;
        return;
    }
    const uint32_t d = tpc > s_mv ? tpc - s_mv : s_mv - tpc;
    if (d <= CFG_RAILS_XCHECK_MV) {
        s_bad = false;
        return;
    }
    if (!s_bad) {
        s_bad   = true;
        s_badMs = now;
    } else if (!s_raised && (uint32_t)(now - s_badMs) >= CFG_RAILS_XCHECK_MS) {
        s_raised = true;
        Fault::raise(FAULT_RAILS, 2u, faultRuntimeSeverity(FAULT_RAILS));
    }
}

PA_COLD void cmdRails(uint8_t, char **)
{
    char     a[12], b[12];
    uint32_t mv, tpc;
    if (RailMon::vinMv(mv, CFG_RAILS_MAX_AGE_MS)) {
        Debug::printf("  24 V in %s V", Debug::fixed(a, sizeof(a), (int32_t)mv, 3));
    } else {
        Debug::print("  24 V in no reading");
    }
    if (Protect::vinMv(tpc, CFG_SUPPLY_MAX_AGE_MS)) {
        Debug::printf(" (TPC %s V)", Debug::fixed(b, sizeof(b), (int32_t)tpc, 3));
    }
    Debug::printf("  PSU_OK %u  USB_DET %u  PD_OK %u%s\r\n", (unsigned)digitalRead(PIN_PSU_OK),
                  (unsigned)digitalRead(PIN_USB_DET), (unsigned)digitalRead(PIN_PD_OK), s_raised ? "  MISMATCH" : "");
    int32_t           mc;
    PanelLink::Status p;
    const bool        ntc = PanelLink::status(p) && p.ntcDc != (int16_t)CFG_PANEL_NTC_NONE;
    if (PumpMon::chipMilliC(mc)) {
        Debug::printf("  chip %s C", Debug::fixed(a, sizeof(a), mc, 3));
    }
    Debug::printf("  panel %s C\r\n", ntc ? Debug::fixed(b, sizeof(b), p.ntcDc, 1) : "-");
}

}  // namespace

PA_COLD Ladder::Status RailMon::begin()
{
    pinMode(PIN_PSU_VMON, INPUT_ANALOG);
    pinMode(PIN_PSU_OK, INPUT);
    pinMode(PIN_USB_DET, INPUT);
    pinMode(PIN_PD_OK, INPUT);
    RCC->CFGR0 = (RCC->CFGR0 & ~(RCC_ADCSRC | RCC_ADCPRE)) | CFG_PUMP_ADCPRE_BITS;   /* same ADCCLK as PumpMon */
    RCC_HB2PeriphClockCmd(RCC_HB2Periph_ADC2, ENABLE);
    ADC2->CTLR2   = 0u;
    ADC2->CTLR1   = 0u;
    ADC2->SAMPTR1 = CFG_ADC_SAMPTR1_CALSMP;
    ADC2->SAMPTR2 = (uint32_t)CFG_PUMP_ADC_SMP << CFG_RAILS_SMP_SHIFT;   /* 239.5 cycles: 9 k source */
    ADC2->RSQR1   = 0u;
    ADC2->RSQR3   = CFG_RAILS_ADC_CH;
    ADC2->CTLR2   = CFG_ADC_CTLR2_LP | CFG_ADC_CTLR2_CAL_AUTO | CFG_ADC_CTLR2_CAL_VOL | CFG_ADC_EXTSEL_SWSTART |
                  ADC_EXTTRIG | ADC_ADON;
    s_t0Us = micros();
    s_have = false;
    s_st   = St::Stab;
    return Ladder::WAIT;
}

/* At the start only */
PA_COLD static void calStep(uint32_t dt)
{
    switch (s_st) {
    case St::Stab:
        if (dt >= CFG_PUMP_ADC_STAB_US) {
            ADC2->CTLR2 |= ADC_RSTCAL;
            s_t0Us = micros();
            s_st   = St::RstCal;
        }
        break;
    case St::RstCal:
        if ((ADC2->CTLR2 & ADC_RSTCAL) == 0u) {
            ADC2->CTLR2 |= ADC_CAL;
            s_t0Us = micros();
            s_st   = St::Cal;
        } else if (dt > CFG_PUMP_ADC_CAL_TIMEOUT_US) {
            s_st = St::Down;
        }
        break;
    case St::Cal:
        if ((ADC2->CTLR2 & ADC_CAL) == 0u) {
            (void)ADC2->RDATAR;
            start();
        } else if (dt > CFG_PUMP_ADC_CAL_TIMEOUT_US) {
            s_st = St::Down;
        }
        break;
    default:
        break;
    }
}

void RailMon::task()
{
    const uint32_t dt = micros() - s_t0Us;
    switch (s_st) {
    case St::Stab:
    case St::RstCal:
    case St::Cal:
        calStep(dt);
        break;
    case St::Idle:
        start();
        break;
    case St::Conv:
        if ((ADC2->STATR & ADC_EOC) != 0u) {
            s_code   = (uint16_t)(ADC2->RDATAR & CFG_PUMP_ADC_MAX_CODE);
            s_mv     = Fix::mulDiv<1000u, CFG_RAILS_DIV_PPM, CFG_VREF_UV>(
                (uint32_t)(((uint64_t)s_code * CFG_VREF_UV) >> CFG_PUMP_ADC_BITS));
            s_codeMs = millis();
            s_have   = true;
            s_convs++;
            crossCheck(s_codeMs);
            start();   /* the next one at once */
        } else if (dt > CFG_PUMP_ADC_CONV_TIMEOUT_US) {
            s_timeouts++;
            s_st = St::Idle;
        }
        break;
    default:
        break;
    }
}

bool RailMon::vinMv(uint32_t &mv, uint32_t maxAgeMs)
{
    if (!s_have || msSince(s_codeMs) > maxAgeMs) {
        return false;
    }
    mv = s_mv;
    return true;
}

PA_COLD Ladder::Status RailMon::verify(char *detail, size_t n)
{
    task();
    if (s_st == St::Down || s_st == St::Off) {
        Fmt::format(detail, n, "ADC2 calibration failed");
        Fault::raise(FAULT_RAILS, 1u, faultRuntimeSeverity(FAULT_RAILS));
        return Ladder::FAIL;
    }
    if (!s_have) {
        return Ladder::WAIT;
    }
    char b[CFG_FIXED_WIDTH];
    Fmt::format(detail, n, "24 V in %s V, %lu reads %lu timeouts", Debug::fixed(b, sizeof(b), (int32_t)s_mv, 3),
                (unsigned long)s_convs, (unsigned long)s_timeouts);
    return s_timeouts ? Ladder::WARN : Ladder::OK;
}

PA_COLD_DATA const Console::Cmd RailMon::cmds[] = {
    {"rails", "rails: 24 V in, PSU_OK, USB_DET, PD_OK, temperatures", cmdRails},
};
const uint8_t RailMon::kCmdCount = (uint8_t)(sizeof(RailMon::cmds) / sizeof(RailMon::cmds[0]));
