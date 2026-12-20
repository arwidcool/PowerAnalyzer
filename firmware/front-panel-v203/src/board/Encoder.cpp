#include "board/Encoder.h"
#include "board/Link.h"

#include "board_config.h"
#include "board_pins.h"
#include "pa_cold.h"
#include "pa_irq.h"
#include "system/Arduino_v203.h"
#include "system/Debug.h"
#include "system/Fmt.h"

static_assert(PIN_ENC_B == PA6 && PIN_ENC_A == PA7, "TIM3 CH1 = PA6, CH2 = PA7 (no remap)");

namespace {

/* RM, general-purpose timer: SMCFGR SMS = 011 encoder mode 3 (counts on TI1 and TI2 edges). CHCTLR1 CC1S / CC2S = 01
 * (ICx on TIx), ICxF at bits 4-7 / 12-15. */
constexpr uint16_t kSmsEncoder3 = 0x0003u;
constexpr uint16_t kCcInput     = 0x0001u;
constexpr uint16_t kChctlr1     = (uint16_t)(kCcInput | (CFG_ENC_FILTER << 4) | (kCcInput << 8) | (CFG_ENC_FILTER << 12));
constexpr uint16_t kCaptureIrqs = TIM_CC1IE | TIM_CC2IE;

volatile uint16_t s_lastCnt;     /* counter at the last whole detent */
volatile int32_t  s_acc;         /* detents after acceleration, not yet taken */
volatile int32_t  s_detents;     /* raw detents since boot, signed */
volatile uint32_t s_lastMs;      /* ms of the last detent */
volatile uint32_t s_edges;
uint32_t          s_sentMs;

}  // namespace

/* Every edge on A or B: whole detents in the counter become steps, faster turns count more. */
extern "C" void TIM3_IRQHandler(void) PA_IRQ;
extern "C" void TIM3_IRQHandler(void)
{
    TIM3->INTFR = (uint16_t)~(TIM_CC1IF | TIM_CC2IF | TIM_CC1OF | TIM_CC2OF);
    s_edges++;
    const uint16_t cnt  = TIM3->CNT;
    const int16_t  diff = (int16_t)(cnt - s_lastCnt);
    const int32_t  det  = diff / (int32_t)CFG_ENC_COUNTS_PER_DETENT;
    if (det == 0) {
        return;
    }
    s_lastCnt = (uint16_t)(s_lastCnt + det * (int32_t)CFG_ENC_COUNTS_PER_DETENT);
    const uint32_t now  = millis();
    const uint32_t gap  = now - s_lastMs;
    s_lastMs            = now;
    const int32_t  mult = gap < CFG_ENC_ACC_X4_MS ? 4 : gap < CFG_ENC_ACC_X2_MS ? 2 : 1;
    s_detents          += det * CFG_ENC_DIR;
    s_acc              += det * CFG_ENC_DIR * mult;
}

PA_COLD Ladder::Status Encoder::begin()
{
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3, ENABLE);
    pinAlternate(PIN_ENC_A, false);   /* floating inputs: 10 k pull-ups and 10 nF on the board */
    pinAlternate(PIN_ENC_B, false);
    TIM3->CTLR1    = 0u;
    TIM3->SMCFGR   = kSmsEncoder3;
    TIM3->CHCTLR1  = kChctlr1;
    TIM3->CCER     = 0u;              /* both rising-edge polarity, no outputs */
    TIM3->PSC      = 0u;
    TIM3->ATRLR    = 0xFFFFu;
    TIM3->CNT      = 0u;
    s_lastCnt      = 0u;
    TIM3->INTFR    = 0u;
    TIM3->DMAINTENR = kCaptureIrqs;
    NVIC_EnableIRQ(TIM3_IRQn);
    TIM3->CTLR1    = TIM_CEN;
    return Ladder::OK;
}

/* Reads the timer back: encoder mode, both inputs, running, interrupts on. */
PA_COLD Ladder::Status Encoder::verify(char *detail, size_t n)
{
    const uint16_t sms = TIM3->SMCFGR & TIM_SMS;
    if (sms != kSmsEncoder3 || TIM3->CHCTLR1 != kChctlr1 || (TIM3->CTLR1 & TIM_CEN) == 0u ||
        (TIM3->DMAINTENR & kCaptureIrqs) != kCaptureIrqs) {
        Fmt::format(detail, n, "TIM3 SMS %u CHCTLR1 0x%04x CTLR1 0x%04x", (unsigned)sms, (unsigned)TIM3->CHCTLR1,
                    (unsigned)TIM3->CTLR1);
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "TIM3 encoder, %u counts a detent, A %u B %u", (unsigned)CFG_ENC_COUNTS_PER_DETENT,
                (unsigned)digitalRead(PIN_ENC_A), (unsigned)digitalRead(PIN_ENC_B));
    return Ladder::OK;
}

int32_t Encoder::take()
{
    const uint32_t g = [] {
        uint32_t v;
        __asm volatile("csrr %0, 0x800" : "=r"(v));
        __disable_irq();
        return v;
    }();
    const int32_t a = s_acc;
    s_acc           = 0;
    __asm volatile("csrw 0x800, %0" : : "r"(g));
    return a;
}

/* At most one report per CFG_ENC_SEND_MS (the link's ENC rule); until the link exists, the console. */
void Encoder::task()
{
    if (s_acc == 0 || millis() - s_sentMs < CFG_ENC_SEND_MS) {
        return;
    }
    s_sentMs        = millis();
    const int32_t d = take();
    Link::enc(d);
    Debug::line("ENC  ", "%+ld  (count %u, detents %ld)", (long)d, (unsigned)TIM3->CNT, (long)s_detents);
}

PA_COLD static void cmdEnc(uint8_t, char **)
{
    Debug::printf("  count %u  edges %lu  detents %ld  A %d B %d  %u counts a detent, dir %d\r\n", (unsigned)TIM3->CNT,
                  (unsigned long)s_edges, (long)s_detents, digitalRead(PIN_ENC_A), digitalRead(PIN_ENC_B),
                  (unsigned)CFG_ENC_COUNTS_PER_DETENT, (int)CFG_ENC_DIR);
}

PA_COLD_DATA const Console::Cmd Encoder::cmds[] = {
    {"enc", "encoder: raw count, edges, detents", cmdEnc},
};
const uint8_t Encoder::kCmdCount = sizeof(Encoder::cmds) / sizeof(Encoder::cmds[0]);
