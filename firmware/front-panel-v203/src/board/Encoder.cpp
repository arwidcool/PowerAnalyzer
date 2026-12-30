#include "board/Encoder.h"
#include "board/Link.h"

#include "board_config.h"
#include "board_pins.h"
#include "enc_logic.h"
#include "pa_cold.h"
#include "system/Arduino_v203.h"
#include "system/Debug.h"
#include "system/Fmt.h"
#include "system/Hal.h"

static_assert(PIN_ENC_B == PA6 && PIN_ENC_A == PA7, "TIM3 CH1 = PA6, CH2 = PA7 (no remap)");

namespace {

/* RM, general-purpose timer: SMCFGR SMS = 011 encoder mode 3 (counts on TI1 and TI2 edges). CHCTLR1 CC1S / CC2S = 01
 * (ICx on TIx), ICxF at bits 4-7 / 12-15. */
constexpr uint16_t kSmsEncoder3 = 0x0003u;
constexpr uint16_t kCcInput     = 0x0001u;
constexpr uint16_t kChctlr1     = (uint16_t)(kCcInput | (CFG_ENC_FILTER << 4) | (kCcInput << 8) | (CFG_ENC_FILTER << 12));

/* The timer counts by itself; the main loop reads the count. No capture interrupt: in encoder mode it needs CC1E and CC2E
 * and then still sees rising edges only, and every second detent has none (12-27: count 8, interrupts 0). */
EncLogic s_logic;
uint16_t s_cnt;        /* the count at the last look */
int32_t  s_acc;        /* detents not yet sent */
int32_t  s_detents;    /* since boot, signed */
uint32_t s_changes;    /* looks that found another count */
uint32_t s_edgeMs;     /* ms of the last one */
bool     s_moved;      /* not looked at since it stopped */
uint32_t s_sentMs;

}  // namespace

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
    s_logic.begin(0u);
    s_moved        = true;            /* it may stand between two detents */
    TIM3->DMAINTENR = 0u;
    s_cnt          = 0u;
    TIM3->CTLR1    = TIM_CEN;
    return Ladder::OK;
}

/* Reads the timer back: encoder mode, both inputs, running. */
PA_COLD Ladder::Status Encoder::verify(char *detail, size_t n)
{
    const uint16_t sms = TIM3->SMCFGR & TIM_SMS;
    if (sms != kSmsEncoder3 || TIM3->CHCTLR1 != kChctlr1 || (TIM3->CTLR1 & TIM_CEN) == 0u) {
        Fmt::format(detail, n, "TIM3 SMS %u CHCTLR1 0x%04x CTLR1 0x%04x", (unsigned)sms, (unsigned)TIM3->CHCTLR1,
                    (unsigned)TIM3->CTLR1);
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "TIM3 encoder, %u counts a detent, A %u B %u", (unsigned)CFG_ENC_COUNTS_PER_DETENT,
                (unsigned)digitalRead(PIN_ENC_A), (unsigned)digitalRead(PIN_ENC_B));
    return Ladder::OK;
}

/* At most one report per CFG_ENC_SEND_MS (the link's ENC rule); until the link exists, the console. */
void Encoder::task()
{
    const uint16_t cnt = TIM3->CNT;
    if (cnt != s_cnt) {
        s_cnt    = cnt;
        s_edgeMs = millis();
        s_moved  = true;
        s_changes++;
        const int32_t det = s_logic.edge(cnt) * CFG_ENC_DIR;
        s_detents += det;
        s_acc     += det;
    } else if (s_moved && millis() - s_edgeMs >= CFG_ENC_STILL_MS) {
        s_moved = false;
        s_logic.still(cnt, digitalRead(PIN_ENC_A) != 0, digitalRead(PIN_ENC_B) != 0);
    }
    if (s_acc == 0 || millis() - s_sentMs < CFG_ENC_SEND_MS) {
        return;
    }
    s_sentMs        = millis();
    const int32_t d = s_acc;
    s_acc           = 0;
    if (Link::programming()) {
        return;
    }
    Link::enc(d);
    Debug::line("ENC  ", "%+ld  (count %u, detents %ld)", (long)d, (unsigned)TIM3->CNT, (long)s_detents);
}

PA_COLD static void cmdEnc(uint8_t, char **)
{
    Debug::printf("  count %u  changes %lu  detents %ld  A %d B %d  %u counts a detent, dir %d, set right %lu\r\n", (unsigned)TIM3->CNT,
                  (unsigned long)s_changes, (long)s_detents, digitalRead(PIN_ENC_A), digitalRead(PIN_ENC_B),
                  (unsigned)CFG_ENC_COUNTS_PER_DETENT, (int)CFG_ENC_DIR, (unsigned long)s_logic.slips);
}

PA_COLD_DATA const Console::Cmd Encoder::cmds[] = {
    {"enc", "encoder: raw count, changes, detents", cmdEnc},
};
const uint8_t Encoder::kCmdCount = sizeof(Encoder::cmds) / sizeof(Encoder::cmds[0]);
