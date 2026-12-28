#include "board/PumpMon.h"
#include "board/Ovp.h"
#include "system/Fmt.h"


#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "fixmath.h"
#include "board_config.h"
#include "pa_age.h"
#include "board_pins.h"
#include "pa_cold.h"

namespace {

enum class St : uint8_t { Off, Stab, RstCal, Cal, Idle, Conv, Down };

static_assert(CFG_PUMP_ADCCLK_HZ >= CFG_ADCCLK_MIN_HZ && CFG_PUMP_ADCCLK_HZ <= CFG_ADCCLK_MAX_HZ, "ADCCLK outside 14..80 MHz");
static_assert((CFG_PUMP_ADCPRE_BITS & ~RCC_ADCPRE) == 0u, "ADCPRE field");

St          s_st = St::Off;
uint32_t    s_t0Us;              /* micros() at the start of the current step */
const char *s_why = "not started";
uint16_t    s_calCode;
uint16_t    s_code;
uint16_t    s_min = 0xFFFFu;   /* lowest since the last minMv() */
uint32_t    s_codeMs, s_convMs;  /* start of the conversion s_code is from, and of the one that runs */
uint32_t    s_codeOut, s_convOut;
bool        s_have;
uint32_t    s_convs;
uint32_t    s_timeouts;
uint8_t     s_turn;              /* conversion in the round of CFG_CHIP_T_EVERY; the last two: chip temperature */
uint16_t    s_tN;
uint32_t    s_tSum, s_tMean, s_tMs;   /* codes; the mean x 256 and when it was complete */

uint32_t mvOf(uint16_t code)
{
    const uint32_t uvPin = (uint32_t)(((uint64_t)code * CFG_VREF_UV) >> CFG_PUMP_ADC_BITS);   /* a shift, no division */
    return Fix::mulDiv<1000u, CFG_PUMP_VMON_DIV_PPM, CFG_VREF_UV>(uvPin);
}

void down(const char *why)
{
    s_why = why;
    s_st  = St::Down;
}

void start()
{
    s_turn       = (uint8_t)((s_turn + 1u) % CFG_CHIP_T_EVERY);
    ADC1->RSQR3  = s_turn < CFG_CHIP_T_EVERY - 2u ? CFG_PUMP_ADC_CH : CFG_CHIP_T_CH;
    ADC1->STATR  = ~(uint32_t)ADC_EOC;             /* RW0: writing 0 clears EOC only */
    ADC1->CTLR2 |= ADC_SWSTART;                    /* another bit changes: ADON rewrite starts nothing (RM 11.3.3) */
    s_t0Us       = micros();
    s_convMs     = millis();
    s_convOut    = 0u;
    (void)Ovp::outMv(s_convOut, CFG_PUMP_VMON_MAX_AGE_MS);
    s_st         = St::Conv;
}

void chipCode(uint16_t code)
{
    if (s_turn != CFG_CHIP_T_EVERY - 1u) {
        return;   /* the first of the two: the sampling capacitor still comes from the pump's voltage */
    }
    s_tSum += code;
    if (++s_tN >= CFG_CHIP_T_N) {
        s_tMean = s_tSum / (CFG_CHIP_T_N / 256u);
        s_tSum = s_tN = 0u;
        s_tMs  = millis();
    }
}

}  // namespace

PA_COLD bool PumpMon::chipMilliC(int32_t &mc)
{
    if (s_tMean == 0u || msSince(s_tMs) > CFG_LIVE_MAX_AGE_MS * 20u) {
        return false;
    }
    const uint32_t uv = (uint32_t)(((uint64_t)s_tMean * CFG_VREF_UV) >> (CFG_PUMP_ADC_BITS + 8u));
    mc = 25000 + ((int32_t)CFG_CHIP_T_V25_UV - (int32_t)uv) * 1000 / CFG_CHIP_T_UV_C;
    return true;
}

PA_COLD Ladder::Status PumpMon::begin()
{
    pinMode(PIN_CHR_PMP_VMON, INPUT_ANALOG);
    if ((RCC->CFGR0 & CFG_RCC_PPRE2_DIV_BIT) != 0u) {
        down("PPRE2 divides HCLK: ADCCLK wrong");
        return Ladder::FAIL;
    }
    RCC->CFGR0 = (RCC->CFGR0 & ~(RCC_ADCSRC | RCC_ADCPRE)) | CFG_PUMP_ADCPRE_BITS;   /* HCLK, / CFG_PUMP_ADCPRE_DIV (RM 3.4.2) */
    RCC_HB2PeriphClockCmd(RCC_HB2Periph_ADC1, ENABLE);

    ADC1->CTLR2   = 0u;                                          /* ADON 0: powered down while configured */
    ADC1->CTLR1   = 0u;                                          /* independent, x1 gain, no buffer, no scan */
    ADC1->SAMPTR1 = ((uint32_t)CFG_PUMP_ADC_SMP << CFG_PUMP_ADC_SMP_SHIFT) | ((uint32_t)CFG_PUMP_ADC_SMP << CFG_CHIP_T_SMP_SHIFT) |
                    CFG_ADC_SAMPTR1_CALSMP;
    ADC1->AUX     = 0u;                                          /* ADC_SMP_SEL15 0: 111 = 239.5 cycles */
    ADC1->RSQR1   = 0u;                                          /* L = 0: one conversion */
    ADC1->RSQR3   = CFG_PUMP_ADC_CH;                             /* SQ1 = IN15 */
    ADC1->CTLR2   = CFG_ADC_CTLR2_LP | CFG_ADC_CTLR2_CAL_AUTO | CFG_ADC_CTLR2_CAL_VOL | CFG_ADC_EXTSEL_SWSTART |
                  ADC_EXTTRIG | ADC_TSVREFE | ADC_ADON;          /* power on; tSTAB before calibration */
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
            ADC1->CTLR2 |= ADC_RSTCAL;
            s_t0Us = micros();
            s_st   = St::RstCal;
        }
        break;
    case St::RstCal:
        if ((ADC1->CTLR2 & ADC_RSTCAL) == 0u) {
            ADC1->CTLR2 |= ADC_CAL;
            s_t0Us = micros();
            s_st   = St::Cal;
        } else if (dt > CFG_PUMP_ADC_CAL_TIMEOUT_US) {
            down("RSTCAL never cleared");
        }
        break;
    case St::Cal:
        if ((ADC1->CTLR2 & ADC_CAL) == 0u) {
            s_calCode = (uint16_t)ADC1->RDATAR;                  /* calibration code (RM 11.2.2); clears EOC */
            start();
        } else if (dt > CFG_PUMP_ADC_CAL_TIMEOUT_US) {
            down("CAL never cleared");
        }
        break;
    default:
        break;
    }
}

void PumpMon::task()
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
        if ((ADC1->STATR & ADC_EOC) != 0u && s_turn >= CFG_CHIP_T_EVERY - 2u) {
            chipCode((uint16_t)(ADC1->RDATAR & CFG_PUMP_ADC_MAX_CODE));
            start();
        } else if ((ADC1->STATR & ADC_EOC) != 0u) {
            s_code   = (uint16_t)(ADC1->RDATAR & CFG_PUMP_ADC_MAX_CODE);   /* right aligned */
            s_codeMs = s_convMs;
            s_codeOut = s_convOut;
            s_have   = true;
            s_convs++;
            s_min    = s_code < s_min ? s_code : s_min;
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

PA_COLD uint32_t PumpMon::minMv()
{
    const uint16_t c = s_min;
    s_min            = 0xFFFFu;
    return c == 0xFFFFu ? 0u : mvOf(c);
}

uint32_t PumpMon::atMs() { return s_codeMs; }
uint32_t PumpMon::outThen() { return s_codeOut; }

bool PumpMon::mv(uint32_t &mv, bool &sat, uint32_t maxAgeMs)
{
    if (!s_have || msSince(s_codeMs) > maxAgeMs) {
        return false;
    }
    mv  = mvOf(s_code);
    sat = s_code >= CFG_PUMP_ADC_MAX_CODE;
    return true;
}

PA_COLD Ladder::Status PumpMon::verify(char *detail, size_t n)
{
    task();
    if (s_st == St::Down || s_st == St::Off) {
        Fmt::format(detail, n, "ADC1 %s", s_why);
        return Ladder::FAIL;
    }
    if (!s_have) {
        Fmt::format(detail, n, s_st == St::Stab || s_st == St::RstCal || s_st == St::Cal ? "ADC1 calibrating"
                                                                                       : "first reading");
        return Ladder::WAIT;
    }
    const bool clk = (RCC->HB2PCENR & RCC_HB2Periph_ADC1) != 0u;
    const bool on  = (ADC1->CTLR2 & ADC_ADON) != 0u;
    if (!clk || !on || pinModeRead(PIN_CHR_PMP_VMON) != INPUT_ANALOG) {
        Fmt::format(detail, n, "ADC1 clk %u on %u, CHR_PMP_VMON analog %u", clk, on,
                 pinModeRead(PIN_CHR_PMP_VMON) == INPUT_ANALOG);
        return Ladder::FAIL;
    }
    char b[CFG_FIXED_WIDTH];
    Fmt::format(detail, n, "CHR_PMP_VCC %s V, cal %u, %lu reads %lu timeouts",
             Debug::fixed(b, sizeof(b), (int32_t)mvOf(s_code), 3), (unsigned)s_calCode, (unsigned long)s_convs,
             (unsigned long)s_timeouts);
    return s_timeouts ? Ladder::WARN : Ladder::OK;
}
