#include "board/Fan.h"

#include <stdlib.h>
#include <string.h>

#include "board/Backlight.h"
#include "board/Power.h"
#include "board/Sense.h"
#include "board_config.h"
#include "board_pins.h"
#include "pa_age.h"
#include "pa_cold.h"
#include "pa_irq.h"
#include "system/Arduino_v203.h"
#include "system/Debug.h"
#include "system/Fmt.h"

static_assert(PIN_FAN_PWM == PB7 && PIN_FAN_TACH == PB9, "TIM4_CH2 and EXTI9 on port B");

namespace {

/* T in 0.1 C at NTC/(NTC + 10 k) = i/64, i = 1..63, 10 k B3950 (python, B equation). */
const int16_t kNtc[63] = {
    1607, 1293, 1127, 1016, 933, 866, 811, 763, 722, 685, 652, 621, 593, 567, 543, 520, 498, 477, 458, 439, 421,
    403,  386,  370,  354,  338, 323, 308, 293, 278, 264, 250, 236, 222, 208, 194, 181, 167, 153, 139, 125, 111,
    97,   83,   68,   53,   37,  22,  5,   -11, -29, -47, -66, -87, -108, -132, -157, -186, -218, -256, -302, -364, -460,
};

constexpr uint16_t kOc2Pwm1 = 0x6000u, kOc2Pe = 0x0800u;
constexpr uint32_t kLine    = 1u << 9;

volatile uint32_t s_lastEdgeUs, s_edgeMs, s_edges;
volatile uint32_t s_per[4];
volatile uint8_t  s_perN;
int8_t            s_manual = -1;   /* -1 AUTO, else 0-100 */
uint8_t           s_pct, s_target;
uint32_t          s_kickAt, s_runAt;
bool              s_kicking, s_stalled;

uint16_t arr() { return TIM4->ATRLR; }

void drive(uint8_t pct)
{
    s_pct        = pct;
    TIM4->CH2CVR = (uint16_t)((arr() + 1u) * pct / 100u);
}

uint8_t autoPct()
{
    int16_t t;
    if (!Fan::tempC10(t)) {
        return 100u;   /* no sensor: full, fail-safe */
    }
    /* Once running it stays on, at the lowest duty, until CFG_NTC_HYST_C10 below the start: at one threshold it would
     * stop and kick again with every tenth of a degree. */
    if (t < CFG_NTC_OFF_C10) {
        return s_target != 0u && t >= CFG_NTC_OFF_C10 - CFG_NTC_HYST_C10 ? CFG_FAN_MIN_PCT : 0u;
    }
    if (t >= CFG_NTC_FULL_C10) {
        return 100u;
    }
    return (uint8_t)(CFG_FAN_MIN_PCT + (100u - CFG_FAN_MIN_PCT) * (uint32_t)(t - CFG_NTC_OFF_C10) /
                                           (CFG_NTC_FULL_C10 - CFG_NTC_OFF_C10));
}

}  // namespace

/* Tach edge: stamp it the moment it lands. */
extern "C" void EXTI9_5_IRQHandler(void) PA_IRQ;
extern "C" void EXTI9_5_IRQHandler(void)
{
    EXTI->INTFR       = kLine;
    const uint32_t us = micros();
    const uint32_t d  = us - s_lastEdgeUs;
    if (d < CFG_FAN_TACH_MIN_US) {
        return;   /* closer than 15000 rpm allows: noise */
    }
    s_lastEdgeUs        = us;
    s_edgeMs            = millis();
    s_per[s_perN & 3u]  = d;
    s_perN              = (uint8_t)(s_perN < 7u ? s_perN + 1u : 4u);   /* stays at 4 or more: a wrap to 0 gave 0 rpm for 4 edges of 256 */
    s_edges++;
}

PA_COLD Ladder::Status Fan::begin()
{
    Backlight::timerStart();
    TIM4->CH2CVR  = 0u;
    TIM4->CHCTLR1 = (uint16_t)((TIM4->CHCTLR1 & 0x00FFu) | kOc2Pwm1 | kOc2Pe);
    TIM4->CCER |= TIM_CC2E;
    pinAlternate(PIN_FAN_PWM, true);   /* compare 0: low, fan stopped */

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_AFIO, ENABLE);
    AFIO->EXTICR[2] = (AFIO->EXTICR[2] & ~(0xFu << 4)) | (1u << 4);   /* EXTI9 = port B */
    EXTI->RTENR |= kLine;
    EXTI->INTFR = kLine;
    EXTI->INTENR |= kLine;
    NVIC_EnableIRQ(EXTI9_5_IRQn);
    return Ladder::OK;
}

bool Fan::tempC10(int16_t &t)
{
    if (!Sense::running()) {
        return false;
    }
    const uint32_t q = Sense::ntcQ16();   /* 0..65535 = 0..1 of the rail */
    const uint32_t i = q >> 10;           /* table step = 1/64 */
    if (i < 1u || i >= 63u) {
        return false;                      /* short or open */
    }
    const int32_t a = kNtc[i - 1u], b = kNtc[i];
    t               = (int16_t)(a + (b - a) * (int32_t)(q & 1023u) / 1024);
    return true;
}

uint32_t Fan::rpm()
{
    if (s_perN < 4u || msSince(s_edgeMs) >= CFG_FAN_TACH_TIMEOUT_MS) {
        return 0u;
    }
    uint32_t p[4];
    for (uint8_t k = 0u; k < 4u; k++) {
        p[k] = s_per[k];
    }
    for (uint8_t a = 0u; a < 3u; a++) {   /* sort 4 */
        for (uint8_t b = (uint8_t)(a + 1u); b < 4u; b++) {
            if (p[b] < p[a]) {
                const uint32_t x = p[a];
                p[a]             = p[b];
                p[b]             = x;
            }
        }
    }
    const uint32_t med = (p[1] + p[2]) / 2u;
    return med ? 60000000u / (med * CFG_FAN_TACH_PER_REV) : 0u;
}

bool Fan::stalled() { return s_stalled; }

void Fan::task()
{
    const uint8_t want = !Power::on() ? 0u : s_manual >= 0 ? (uint8_t)s_manual : autoPct();
    if (want != s_target) {
        if (s_target == 0u && want > 0u) {
            s_kicking = true;
            s_kickAt  = millis();
            s_runAt   = s_kickAt;   /* stall time runs from the start, not from each duty change */
            drive(100u);
        }
        s_target = want;
        if (want == 0u) {
            s_kicking = false;
            s_stalled = false;
            drive(0u);
        } else if (!s_kicking) {
            drive(want);
        }
    }
    if (s_kicking && msSince(s_kickAt) >= CFG_FAN_KICK_MS) {
        s_kicking = false;
        drive(s_target);
    }
    s_stalled = s_target > 0u && msSince(s_runAt) >= CFG_FAN_STALL_MS && msSince(s_edgeMs) >= CFG_FAN_STALL_MS;
}

PA_COLD Ladder::Status Fan::verify(char *detail, size_t n)
{
    if ((TIM4->CTLR1 & TIM_CEN) == 0u || (TIM4->CCER & TIM_CC2E) == 0u || (EXTI->INTENR & kLine) == 0u) {
        Fmt::format(detail, n, "TIM4 CTLR1 0x%04x CCER 0x%04x EXTI 0x%05lx", (unsigned)TIM4->CTLR1, (unsigned)TIM4->CCER,
                    (unsigned long)EXTI->INTENR);
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "TIM4 CH2 PWM, tach EXTI9, 10 k B3950 NTC, %s", s_manual < 0 ? "AUTO" : "fixed");
    return Ladder::OK;
}

/* fan: state. fan <0-100>: fixed duty (runs only while the instrument is on). fan auto. */
uint8_t Fan::duty() { return s_pct; }

void Fan::retune() { drive(s_pct); }

void Fan::mode(uint8_t m) { s_manual = m == CFG_FAN_AUTO ? (int8_t)-1 : (int8_t)(m > 100u ? 100u : m); }

PA_COLD static void cmdFan(uint8_t argc, char **argv)
{
    if (argc >= 2u) {
        char      *end;
        const long v = strtol(argv[1], &end, 10);
        if (strcmp(argv[1], "auto") == 0) {
            s_manual = -1;
        } else if (end != argv[1] && *end == '\0' && v >= 0 && v <= 100) {
            s_manual = (int8_t)v;
        } else {
            Debug::printf("  fan <0-100> or fan auto\r\n");
        }
        return;
    }
    int16_t    t;
    const bool ok = Fan::tempC10(t);
    Debug::printf("  %s  target %u %%  duty %u %%%s  rpm %lu  edges %lu  %s  NTC %s%d.%u C (Q16 %lu)  instrument %s\r\n",
                  s_manual < 0 ? "auto" : "fixed", (unsigned)s_target, (unsigned)s_pct, s_kicking ? " (kick)" : "",
                  (unsigned long)Fan::rpm(), (unsigned long)s_edges, s_stalled ? "STALLED" : "ok",
                  !ok ? "FAULT " : t < 0 ? "-" : "", ok ? abs(t) / 10 : 0, ok ? (unsigned)abs(t % 10) : 0u, (unsigned long)Sense::ntcQ16(),
                  Power::on() ? "on" : "off");
}

PA_COLD_DATA const Console::Cmd Fan::cmds[] = {
    {"fan", "fan + NTC: state; fan <0-100> or fan auto", cmdFan},
};
const uint8_t Fan::kCmdCount = sizeof(Fan::cmds) / sizeof(Fan::cmds[0]);
