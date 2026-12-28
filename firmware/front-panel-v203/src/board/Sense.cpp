#include "board/Sense.h"

#include "board/Matrix.h"
#include "board_config.h"
#include "board_pins.h"
#include "pa_cold.h"
#include "pa_irq.h"
#include "system/Arduino_v203.h"
#include "system/Debug.h"
#include "system/Fmt.h"

static_assert(PIN_IN_PSU_V == PA1 && PIN_OUT_PSU_V == PA4 && PIN_NTC == PB0, "ADC IN1, IN4, IN8");

namespace {

enum Ch : uint8_t { kIn = 0, kOut, kNtc, kRef, kCh };
constexpr uint8_t  kAdcCh[kCh] = {1u, 4u, 8u, 17u};
constexpr uint32_t kSmp239     = 7u;                        /* SMPx = 111: 239.5 cycles (43 k source, 100 nF) */
constexpr uint32_t kJextSoft   = ADC_JEXTSEL;             /* JEXTSEL 111: JSWSTART (RM ADC CTLR2) */

enum class Cal : uint8_t { Off, PowerUp, Reset, Run, Done };

volatile Cal      s_cal = Cal::Off;
uint32_t          s_calMs;
volatile uint32_t s_f[kCh];          /* raw << 8, filtered */
volatile uint32_t s_groups;
volatile bool     s_primed, s_take;   /* s_take: the running group is for this module, else it only times a key step */
volatile Sense::Input s_input = Sense::Input::None, s_cand = Sense::Input::None;
volatile uint32_t s_candAt;
volatile uint32_t s_refMax, s_refMaxMs;   /* highest single VREFINT reading = lowest VDDA, and when (`sense`) */

uint32_t vdda() { return s_f[kRef] ? CFG_VREFINT_MV * 4095u * 256u / s_f[kRef] : 0u; }
uint32_t pinMv(uint8_t c) { return (uint32_t)((uint64_t)s_f[c] * vdda() / (4095u * 256u)); }

Sense::Input classify(uint32_t mv)
{
    if (mv < CFG_IN_PRESENT_MV) return Sense::Input::None;
    if (mv >= CFG_IN_5V_MIN_MV && mv <= CFG_IN_5V_MAX_MV) return Sense::Input::Usb5V;
    if (mv >= CFG_IN_GOOD_MIN_MV && mv <= CFG_IN_GOOD_MAX_MV) return Sense::Input::Good;
    return Sense::Input::Bad;
}

}  // namespace

/* Starts n of the four conversions, 20 us each (250.5 ADC clocks at 12.5 MHz), the last n of the group (RM ADC_ISQR: from 4 - JL on). Matrix
 * calls it for every step of a look at the keys, once a millisecond with take: all four, read here. */
void Sense::group(uint8_t n, bool take)
{
    s_take     = take;
    ADC1->ISQR = (ADC1->ISQR & ~(3u << 20)) | ((uint32_t)(n - 1u) << 20);
    ADC1->CTLR2 |= ADC_JSWSTART;
}

bool Sense::ready() { return s_cal == Cal::Done; }

/* One injected group has landed: filter, then class the input (held CFG_SENSE_HOLD_MS before it counts). */
extern "C" void ADC1_2_IRQHandler(void) PA_IRQ;
extern "C" void ADC1_2_IRQHandler(void)
{
    const uint32_t r[kCh] = {ADC1->IDATAR1 & 0xFFFu, ADC1->IDATAR2 & 0xFFFu, ADC1->IDATAR3 & 0xFFFu,
                             ADC1->IDATAR4 & 0xFFFu};
    ADC1->STATR = ~(uint32_t)ADC_JEOC;
    const bool take = s_take;
    Matrix::groupDone();   /* starts the next one */
    if (!take) {
        return;
    }
    s_groups++;
    if (r[kRef] > s_refMax) {
        s_refMax   = r[kRef];
        s_refMaxMs = millis();
    }
    for (uint8_t c = 0u; c < kCh; c++) {
        if (!s_primed) {
            s_f[c] = r[c] << 8;
        } else {
            s_f[c] = s_f[c] + (int32_t)((r[c] << 8) - s_f[c]) / (int32_t)(1u << CFG_SENSE_FILTER_SHIFT);
        }
    }
    s_primed            = true;
    const uint32_t  ms  = millis();
    const Sense::Input k = classify(pinMv(kIn) * CFG_SENSE_DIV);
    if (k != s_cand) {
        s_cand   = k;
        s_candAt = ms;
    } else if (k != s_input && ms - s_candAt >= CFG_SENSE_HOLD_MS) {
        s_input = k;
    }
}

PA_COLD Ladder::Status Sense::begin()
{
    RCC->CFGR0 = (RCC->CFGR0 & ~RCC_ADCPRE) | RCC_ADCPRE_DIV8;   /* PCLK2 100 MHz / 8 = 12.5 MHz, under 14 */
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_ADC1, ENABLE);
    ADC1->CTLR1   = ADC_SCAN;
    ADC1->CTLR2   = ADC_TSVREFE;
    ADC1->SAMPTR2 = (kSmp239 << (3u * kAdcCh[kIn])) | (kSmp239 << (3u * kAdcCh[kOut])) | (kSmp239 << (3u * kAdcCh[kNtc]));
    ADC1->SAMPTR1 = kSmp239 << (3u * (kAdcCh[kRef] - 10u));
    /* JL = 3 (four conversions): JSQ1..JSQ4 in bits 0-19 */
    ADC1->ISQR = (3u << 20) | ((uint32_t)kAdcCh[kRef] << 15) | ((uint32_t)kAdcCh[kNtc] << 10) |
                 ((uint32_t)kAdcCh[kOut] << 5) | kAdcCh[kIn];
    ADC1->CTLR2 |= ADC_ADON;   /* power up; calibration in task() */
    s_cal   = Cal::PowerUp;
    s_calMs = millis();
    return Ladder::OK;
}

/* Calibration (RM: ADON for 2 ADC clocks, RSTCAL, CAL), one check per pass; then the timer trigger and interrupt. */
void Sense::task()
{
    switch (s_cal) {
        case Cal::PowerUp:
            if (millis() - s_calMs >= 1u) {
                ADC1->CTLR2 |= ADC_RSTCAL;
                s_cal = Cal::Reset;
            }
            break;
        case Cal::Reset:
            if ((ADC1->CTLR2 & ADC_RSTCAL) == 0u) {
                ADC1->CTLR2 |= ADC_CAL;
                s_cal = Cal::Run;
            }
            break;
        case Cal::Run:
            if ((ADC1->CTLR2 & ADC_CAL) == 0u) {
                ADC1->STATR = 0u;
                ADC1->CTLR1 |= ADC_JEOCIE;
                ADC1->CTLR2 = ADC1->CTLR2 | kJextSoft | ADC_JEXTTRIG;
                NVIC_EnableIRQ(ADC1_2_IRQn);
                s_cal = Cal::Done;
            }
            break;
        default: break;
    }
}

PA_COLD Ladder::Status Sense::verify(char *detail, size_t n)
{
    if ((ADC1->CTLR2 & ADC_ADON) == 0u || (ADC1->CTLR1 & ADC_SCAN) == 0u) {
        Fmt::format(detail, n, "ADC1 CTLR1 0x%08lx CTLR2 0x%08lx ISQR 0x%08lx", (unsigned long)ADC1->CTLR1,
                    (unsigned long)ADC1->CTLR2, (unsigned long)ADC1->ISQR);
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "ADC1 injected IN1 IN4 IN8 VREF, one group a ms, calibrating");
    return Ladder::OK;
}

bool           Sense::running() { return s_cal == Cal::Done && s_primed; }
uint32_t       Sense::inMv() { return pinMv(kIn) * CFG_SENSE_DIV; }
uint32_t       Sense::outMv() { return pinMv(kOut) * CFG_SENSE_DIV; }
uint32_t       Sense::vddaMv() { return vdda(); }
uint32_t       Sense::ntcQ16() { return s_f[kNtc] * 256u / 4095u; }   /* s_f = raw << 8 */
Sense::Input   Sense::input() { return s_input; }

/* sense          readings, and the lowest VDDA of any single reading
 * sense clear    start that again */
PA_COLD static void cmdSense(uint8_t argc, char **argv)
{
    if (argc >= 2u && argv[1][0] == 'c') {
        s_refMax = 0u;
        return;
    }
    static const char *const kClass[] = {"none", "5 V", "good", "bad"};
    Debug::printf("  %s  groups %lu  in %lu mV (%s)  out %lu mV  VDDA %lu mV  NTC %lu/65536  raw %lu %lu %lu %lu\r\n",
                  s_cal == Cal::Done ? "running" : "calibrating", (unsigned long)s_groups,
                  (unsigned long)Sense::inMv(), kClass[(uint8_t)s_input], (unsigned long)Sense::outMv(),
                  (unsigned long)vdda(), (unsigned long)Sense::ntcQ16(), (unsigned long)(s_f[kIn] >> 8),
                  (unsigned long)(s_f[kOut] >> 8), (unsigned long)(s_f[kNtc] >> 8), (unsigned long)(s_f[kRef] >> 8));
    const uint32_t top = s_refMax;
    Debug::printf("  lowest VDDA %lu mV at %lu ms, now %lu ms\r\n",
                  (unsigned long)(top ? CFG_VREFINT_MV * 4095u / top : 0u), (unsigned long)s_refMaxMs, (unsigned long)millis());
    Debug::printf("  ADC1 STATR 0x%02lx CTLR1 0x%08lx CTLR2 0x%08lx ISQR 0x%08lx\r\n",
                  (unsigned long)ADC1->STATR, (unsigned long)ADC1->CTLR1, (unsigned long)ADC1->CTLR2,
                  (unsigned long)ADC1->ISQR);
}

PA_COLD_DATA const Console::Cmd Sense::cmds[] = {
    {"sense", "input, output, VDDA, NTC (ADC); sense clear restarts the lowest VDDA", cmdSense},
};
const uint8_t Sense::kCmdCount = sizeof(Sense::cmds) / sizeof(Sense::cmds[0]);
