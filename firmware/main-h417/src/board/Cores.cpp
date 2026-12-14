#include "board/Cores.h"

#include <stdio.h>

#include "shared_mailbox.hpp"
#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "board_config.h"

namespace {

void cmdCores(uint8_t, char **)
{
    char f[CFG_FIXED_WIDTH];
    Debug::fixed(f, sizeof(f), (int32_t)(g_mailbox.v5f_hclk_hz / 1000u), 3);
    Debug::printf("  V3F %lu MHz  V5F %s  %s MHz  beat %lu\r\n", (unsigned long)(SystemCoreClock / 1000000u),
                  g_mailbox.v5f_ready == CFG_MBOX_MAGIC ? "up" : "DOWN", f, (unsigned long)g_mailbox.v5f_beat);
}

}  // namespace

/* Wakes V5F and returns WAIT: the ladder polls verify() once per pass until V5F is up and beating, or the
 * rung's budget (CFG_V5F_UP_TIMEOUT_MS) runs out. */
Ladder::Status Cores::begin()
{
    g_mailbox.v5f_ready   = 0u;
    g_mailbox.v5f_hclk_hz = 0u;
    g_mailbox.v5f_beat    = 0u;
    g_mailbox.magic       = CFG_MBOX_MAGIC;
    g_mailbox.v3f_wake_ms = millis();

    /* V5F's tick: TIM7 update at CFG_V5F_TICK_HZ. V3F owns RCC, so it clocks and starts the timer; V5F only
     * enables the interrupt, which routes the line to V5F. TIM7 runs on the bus clock (= V3F HCLK) [I]. */
    RCC_HB1PeriphClockCmd(RCC_HB1Periph_TIM7, ENABLE);
    TIM_TimeBaseInitTypeDef tb = {};
    tb.TIM_Prescaler     = (uint16_t)(SystemCoreClock / 1000000u - 1u);       /* 1 MHz count */
    tb.TIM_Period        = (uint16_t)(1000000u / CFG_V5F_TICK_HZ - 1u);
    tb.TIM_ClockDivision = TIM_CKD_DIV1;
    tb.TIM_CounterMode   = TIM_CounterMode_Up;
    TIM_TimeBaseInit(TIM7, &tb);
    TIM7->INTFR = (uint16_t)~TIM_IT_Update;
    TIM_ITConfig(TIM7, TIM_IT_Update, ENABLE);
    TIM_Cmd(TIM7, ENABLE);

    NVIC_WakeUp_V5F(Core_V5F_StartAddr);
    return Ladder::WAIT;
}

/* Up = ready flag set and the beat moved since the last look. Never waits: a beat that has not moved
 * since the last call less than CFG_V5F_BEAT_MS ago is WAIT, older than that is stuck. */
Ladder::Status Cores::verify(char *detail, size_t n)
{
    static uint32_t s_beat, s_at;
    static bool     s_seen;

    if (g_mailbox.v5f_ready != CFG_MBOX_MAGIC) {
        snprintf(detail, n, "V5F silent - image flashed at 0x%05lX?", (unsigned long)Core_V5F_StartAddr);
        return Ladder::WAIT;
    }
    const uint32_t b   = g_mailbox.v5f_beat;
    const uint32_t now = millis();
    if (!s_seen || b == s_beat) {
        if (!s_seen || now - s_at < CFG_V5F_BEAT_MS) {
            if (!s_seen) {
                s_seen = true;
                s_beat = b;
                s_at   = now;
            }
            snprintf(detail, n, "V5F up but beat stuck at %lu", (unsigned long)b);
            return Ladder::WAIT;
        }
        snprintf(detail, n, "V5F up but beat stuck at %lu", (unsigned long)b);
        return Ladder::FAIL;
    }
    s_beat = b;
    s_at   = now;
    snprintf(detail, n, "V5F up at %lu MHz, beating", (unsigned long)(g_mailbox.v5f_hclk_hz / 1000000u));
    return Ladder::OK;
}

const Console::Cmd Cores::cmds[] = {
    {"cores", "both cores: clock, V5F state, heartbeat", cmdCores},
};
const uint8_t Cores::kCmdCount = (uint8_t)(sizeof(Cores::cmds) / sizeof(Cores::cmds[0]));
